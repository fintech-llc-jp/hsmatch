#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "hsmatch/engine.hpp"
#include "hsmatch_test.hpp"
#include "invariants.hpp"
#include "prop_gen.hpp"
#include "prop_shrink.hpp"
#include "recording_sink.hpp"
#include "ref_engine.hpp"

using namespace hsmatch;
using namespace hsmatch_test;

namespace {

std::string str(const Event& e) {
  std::ostringstream o;
  std::visit(
      [&](const auto& x) {
        using T = std::decay_t<decltype(x)>;
        if constexpr (std::is_same_v<T, ExecutionReport>)
          o << "ER{seq=" << x.event_seq << " p=" << x.participant << " cl=" << x.cl_ord_id << " oid=" << x.order_id
            << " type=" << int(x.exec_type) << " rej=" << int(x.reject) << " side=" << int(x.side) << " px=" << x.price
            << " leaves=" << x.leaves_qty << " last=" << x.last_qty << "@" << x.last_price << " cum=" << x.cum_qty << "}";
        else if constexpr (std::is_same_v<T, Trade>)
          o << "TR{seq=" << x.event_seq << " px=" << x.price << " qty=" << x.qty << " maker=" << x.maker_order_id
            << " taker=" << x.taker_order_id << "}";
        else
          o << "BD{seq=" << x.event_seq << " side=" << int(x.side) << " px=" << x.price << " qty=" << x.qty
            << " n=" << x.order_count << "}";
      },
      e);
  return o.str();
}
std::string str(const Input& in) {
  std::ostringstream o;
  std::visit(
      [&](const auto& x) {
        using T = std::decay_t<decltype(x)>;
        if constexpr (std::is_same_v<T, NewOrder>)
          o << "New{p=" << x.participant << " cl=" << x.cl_ord_id << " side=" << int(x.side) << " type=" << int(x.type)
            << " tif=" << int(x.tif) << " px=" << x.price << " qty=" << x.qty << "}";
        else if constexpr (std::is_same_v<T, CancelOrder>)
          o << "Cancel{p=" << x.participant << " cl=" << x.cl_ord_id << "}";
        else
          o << "Replace{p=" << x.participant << " orig=" << x.orig_cl_ord_id << " new=" << x.new_cl_ord_id
            << " px=" << x.price << " qty=" << x.qty << "}";
      },
      in);
  return o.str();
}

template <class E>
void feed(E& e, const Input& in, RecordingSink& s) {
  s.events.clear();
  std::visit(
      [&](const auto& x) {
        using T = std::decay_t<decltype(x)>;
        if constexpr (std::is_same_v<T, NewOrder>) e.on_new_order(x, s);
        else if constexpr (std::is_same_v<T, CancelOrder>) e.on_cancel(x, s);
        else e.on_replace(x, s);
      },
      in);
}

struct Mismatch {
  std::size_t index;
  std::string why;
  std::vector<Event> a, b;
};

// Runs both engines over `inputs`; returns the first disagreement (events of one
// input, or final snapshot) or, if `check_invariants` is set, a violation of the
// invariants on the B engine.
template <class A, class B>
std::optional<Mismatch> first_mismatch(const std::vector<Input>& inputs, bool check_invariants = true) {
  A a(gen_instrument());
  B b(gen_instrument());
  RecordingSink sa, sb;
  InvariantChecker chk;
  for (std::size_t i = 0; i < inputs.size(); ++i) {
    feed(a, inputs[i], sa);
    feed(b, inputs[i], sb);
    if (sa.events != sb.events) return Mismatch{i, "event streams differ", sa.events, sb.events};
    std::string why;
    if (check_invariants && !chk.check(b, sb.events, why)) return Mismatch{i, "invariant: " + why, sa.events, sb.events};
  }
  if (!(a.snapshot(20) == b.snapshot(20))) return Mismatch{inputs.size(), "final snapshots differ", {}, {}};
  return std::nullopt;
}

std::uint64_t seed_count() {
  const char* s = std::getenv("HSMATCH_SEEDS");
  return s ? std::strtoull(s, nullptr, 10) : 200;
}

void report(std::uint64_t seed, const std::vector<Input>& inputs, const Mismatch& m) {
  std::fprintf(stderr, "seed %llu: %s at input %zu (%s)\n", static_cast<unsigned long long>(seed), m.why.c_str(), m.index,
               m.index < inputs.size() ? str(inputs[m.index]).c_str() : "-");
  for (const Event& e : m.a) std::fprintf(stderr, "  ref : %s\n", str(e).c_str());
  for (const Event& e : m.b) std::fprintf(stderr, "  core: %s\n", str(e).c_str());
}

// Engine that drops the maker execution report of its 3rd Trade (a planted bug).
class FaultyEngine {
 public:
  FaultyEngine(const InstrumentConfig& c) : e_(c) {}
  template <class S> void on_new_order(const NewOrder& i, S& s) { F f{this, &s}; e_.on_new_order(i, f); }
  template <class S> void on_cancel(const CancelOrder& i, S& s) { F f{this, &s}; e_.on_cancel(i, f); }
  template <class S> void on_replace(const ReplaceOrder& i, S& s) { F f{this, &s}; e_.on_replace(i, f); }
  BookSnapshot snapshot(std::size_t d) const { return e_.snapshot(d); }
  std::uint64_t next_event_seq() const { return e_.next_event_seq(); }

 private:
  template <class S>
  struct F {
    FaultyEngine* self;
    S* out;
    bool drop_next = false;
    void operator()(const ExecutionReport& e) {
      if (drop_next) { drop_next = false; return; }
      (*out)(e);
    }
    void operator()(const Trade& t) {
      if (++self->trades_ == 3) drop_next = true;
      (*out)(t);
    }
    void operator()(const BookDelta& d) { (*out)(d); }
  };
  Engine e_;
  int trades_ = 0;
};

}  // namespace

HSMATCH_TEST(core_matches_reference_on_random_input) {
  const std::uint64_t n = seed_count();
  for (std::uint64_t seed = 1; seed <= n; ++seed) {
    const auto inputs = generate(seed, 2000);
    if (auto m = first_mismatch<ref::Engine, Engine>(inputs)) {
      auto fails = [](const std::vector<Input>& in) { return first_mismatch<ref::Engine, Engine>(in).has_value(); };
      const auto small = shrink(inputs, fails);
      std::fprintf(stderr, "FAILURE seed=%llu; shrunk to %zu inputs:\n", static_cast<unsigned long long>(seed), small.size());
      for (const Input& i : small) std::fprintf(stderr, "  %s\n", str(i).c_str());
      report(seed, small, *first_mismatch<ref::Engine, Engine>(small));
      HSMATCH_CHECK(false);
      return;
    }
  }
}

HSMATCH_TEST(differential_detects_planted_bug_and_shrinks_it) {
  bool found = false;
  for (std::uint64_t seed = 1; seed <= 20 && !found; ++seed) {
    const auto inputs = generate(seed, 2000);
    // The faulty engine's counter persists across inputs, so every run builds a fresh one.
    auto fails = [](const std::vector<Input>& in) { return first_mismatch<ref::Engine, FaultyEngine>(in, false).has_value(); };
    if (!fails(inputs)) continue;
    found = true;
    const auto small = shrink(inputs, fails);
    HSMATCH_CHECK(fails(small));
    HSMATCH_CHECK(small.size() <= 8);
    // 1-minimal: removing any single input makes the failure disappear
    for (std::size_t i = 0; i < small.size(); ++i) {
      std::vector<Input> c = small;
      c.erase(c.begin() + static_cast<std::ptrdiff_t>(i));
      HSMATCH_CHECK(!fails(c));
    }
  }
  HSMATCH_CHECK(found);
}

HSMATCH_TEST(generator_is_deterministic_and_pinned) {
  const auto a = generate(7, 500);
  const auto b = generate(7, 500);
  HSMATCH_CHECK(a == b);
  HSMATCH_CHECK(generate(8, 500) != a);
  Prng r(1);
  // Pinned outputs of the PRNG: a change here silently changes every seed's inputs.
  // (values cross-checked against an independent Python implementation of the same algorithm)
  HSMATCH_CHECK_EQ(r.next(), 12966619160104079557ull);
  HSMATCH_CHECK_EQ(r.next(), 9600361134598540522ull);
  HSMATCH_CHECK_EQ(r.next(), 10590380919521690900ull);
}

HSMATCH_TEST(generator_exercises_the_interesting_branches) {
  std::uint64_t fok_filled = 0, fok_cancelled = 0, replace_qty_down = 0, replace_matched = 0;
  std::uint64_t pool_orders = 0, pool_levels = 0, dup = 0, nochange = 0, unknown = 0, bad_price = 0, bad_qty = 0, market_cancel = 0;
  for (std::uint64_t seed = 1; seed <= seed_count(); ++seed) {
    const auto inputs = generate(seed, 2000);
    ref::Engine e(gen_instrument());
    RecordingSink s;
    for (const Input& in : inputs) {
      feed(e, in, s);
      const std::string k = [&] { std::string r; for (const Event& x : s.events) r += "ETD"[x.index()]; return r; }();
      if (const auto* n = std::get_if<NewOrder>(&in)) {
        if (n->tif == Tif::Fok && n->type == OrdType::Limit) {
          if (k.find('T') != std::string::npos) ++fok_filled;
          else if (k == "EE") ++fok_cancelled;
        }
        if (n->type == OrdType::Market && k == "EE") ++market_cancel;
      }
      if (std::holds_alternative<ReplaceOrder>(in) && !s.events.empty()) {
        const auto* r0 = std::get_if<ExecutionReport>(&s.events[0]);
        if (r0 && r0->exec_type == ExecType::Replaced) {
          if (k.find('T') != std::string::npos) ++replace_matched;
          else if (k == "ED") ++replace_qty_down;
        }
      }
      for (const Event& x : s.events)
        if (const auto* r = std::get_if<ExecutionReport>(&x); r && r->exec_type == ExecType::Rejected) {
          if (r->reject == RejectReason::PoolExhausted) {
            // which pool ran out? total resting orders == max_orders means order slots.
            std::uint32_t resting = 0;
            const BookSnapshot sn = e.snapshot(1000);
            for (const BookLevel& l : sn.bids) resting += l.orders;
            for (const BookLevel& l : sn.asks) resting += l.orders;
            (resting >= gen_instrument().max_orders ? pool_orders : pool_levels) += 1;
          }
          dup += r->reject == RejectReason::DuplicateClOrdId;
          nochange += r->reject == RejectReason::NoChange;
          unknown += r->reject == RejectReason::UnknownOrder;
          bad_price += r->reject == RejectReason::InvalidPrice;
          bad_qty += r->reject == RejectReason::InvalidQty;
        }
    }
  }
  HSMATCH_CHECK(fok_filled > 0);
  HSMATCH_CHECK(fok_cancelled > 0);
  HSMATCH_CHECK(replace_qty_down > 0);
  HSMATCH_CHECK(replace_matched > 0);
  HSMATCH_CHECK(pool_orders > 0);
  HSMATCH_CHECK(pool_levels > 0);
  HSMATCH_CHECK(dup > 0);
  HSMATCH_CHECK(nochange > 0);
  HSMATCH_CHECK(unknown > 0);
  HSMATCH_CHECK(bad_price > 0);
  HSMATCH_CHECK(bad_qty > 0);
  HSMATCH_CHECK(market_cancel > 0);
}

HSMATCH_TEST_MAIN()
