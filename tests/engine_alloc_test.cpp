// The engine must not allocate after construction. This executable replaces the
// global allocation functions (no_alloc.hpp), so it must stay a single TU.
#include <cstdint>

#include "hsmatch/engine.hpp"
#include "hsmatch_test.hpp"
#include "no_alloc.hpp"

using namespace hsmatch;

namespace {
struct CountSink {
  std::uint64_t n = 0;
  void operator()(const ExecutionReport&) { ++n; }
  void operator()(const Trade&) { ++n; }
  void operator()(const BookDelta&) { ++n; }
};
}  // namespace

HSMATCH_TEST(no_allocation_over_ten_thousand_mixed_inputs) {
  if (!hsmatch_test::AllocCounter::available()) return;  // TSan build: operator new cannot be counted
  Engine e(InstrumentConfig{90, 110, 1, 50, 64, 8});
  CountSink sink;
  std::uint64_t rng = 99;
  auto next = [&] { return rng = rng * 6364136223846793005ull + 1442695040888963407ull; };
  const std::uint64_t before = hsmatch_test::AllocCounter::count();
  for (std::uint64_t i = 0; i < 10000; ++i) {
    const std::uint64_t r = next() >> 33;
    const std::uint32_t part = static_cast<std::uint32_t>(r % 3);
    const std::uint64_t id = (r >> 4) % 60;
    if (r % 10 >= 8) {
      e.on_replace(ReplaceOrder{part, id, (r >> 25) % 60, static_cast<Price>(95 + (r >> 13) % 11),
                                static_cast<Qty>(1 + (r >> 17) % 20), i}, sink);
    } else if (r % 10 < 6) {
      NewOrder o{part, id, (r >> 9) % 2 ? Side::Buy : Side::Sell, OrdType::Limit,
                 static_cast<Tif>(1 + (r >> 11) % 3), static_cast<Price>(95 + (r >> 13) % 11),
                 static_cast<Qty>(1 + (r >> 17) % 20), i};
      if ((r >> 21) % 7 == 0) { o.type = OrdType::Market; o.price = 0; }
      e.on_new_order(o, sink);
    } else {
      e.on_cancel(CancelOrder{part, id, i}, sink);
    }
  }
  HSMATCH_CHECK_EQ(hsmatch_test::AllocCounter::count(), before);
  HSMATCH_CHECK(sink.n > 10000);  // the run really produced events
}

HSMATCH_TEST_MAIN()
