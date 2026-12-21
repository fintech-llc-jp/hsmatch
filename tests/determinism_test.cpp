#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <variant>

#include "canonical.hpp"
#include "hsmatch/engine.hpp"
#include "hsmatch_test.hpp"
#include "prop_gen.hpp"
#include "recording_sink.hpp"
#include "ref_engine.hpp"

using namespace hsmatch;
using namespace hsmatch_test;

namespace {

template <class E>
Bytes run_all(const std::vector<Input>& inputs) {
  E e(gen_instrument());
  RecordingSink s;
  Bytes out;
  for (const Input& in : inputs) {
    s.events.clear();
    std::visit(
        [&](const auto& x) {
          using T = std::decay_t<decltype(x)>;
          if constexpr (std::is_same_v<T, NewOrder>) e.on_new_order(x, s);
          else if constexpr (std::is_same_v<T, CancelOrder>) e.on_cancel(x, s);
          else e.on_replace(x, s);
        },
        in);
    for (const Event& ev : s.events) append_le(out, ev);
  }
  return out;
}

std::uint64_t golden() {
  std::ifstream f(std::string(HSMATCH_GOLDEN_DIR) + "/events_seed1.hash");
  std::string hex;
  f >> hex;
  return hex.empty() ? 0 : std::stoull(hex, nullptr, 16);
}

}  // namespace

HSMATCH_TEST(same_input_gives_byte_identical_output_twice) {
  const auto inputs = generate(1, 20000);
  const Bytes a = run_all<Engine>(inputs);
  const Bytes b = run_all<Engine>(inputs);
  HSMATCH_CHECK(a.size() > 100000);  // the run really produced a lot of output
  HSMATCH_CHECK(a == b);
}

HSMATCH_TEST(output_hash_matches_committed_golden_value) {
  const Bytes a = run_all<Engine>(generate(1, 20000));
  const std::uint64_t h = fnv1a64(a);
  std::printf("seed 1 hash: %016llx (%zu bytes)\n", static_cast<unsigned long long>(h), a.size());
  HSMATCH_CHECK(golden() != 0);
  HSMATCH_CHECK_EQ(h, golden());
}

HSMATCH_TEST(reference_engine_produces_the_same_hash) {
  const Bytes a = run_all<ref::Engine>(generate(1, 20000));
  HSMATCH_CHECK_EQ(fnv1a64(a), golden());
}

HSMATCH_TEST_MAIN()
