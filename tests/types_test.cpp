#include <cstdint>
#include <limits>
#include <vector>

#include "hsmatch/events.hpp"
#include "hsmatch/instrument.hpp"
#include "hsmatch/types.hpp"
#include "hsmatch_test.hpp"

using namespace hsmatch;

namespace {

InstrumentConfig good() { return InstrumentConfig{1, 1000, 1, 1000, 1024, 256}; }

struct Rec {
  std::vector<Event> ev;
  void operator()(const ExecutionReport& e) { ev.push_back(e); }
  void operator()(const Trade& e) { ev.push_back(e); }
  void operator()(const BookDelta& e) { ev.push_back(e); }
};
struct OnlyTrade {
  void operator()(const Trade&) {}
};
static_assert(EventSink<Rec>);
static_assert(!EventSink<OnlyTrade>);

}  // namespace

HSMATCH_TEST(config_valid_accepts_good_config) { HSMATCH_CHECK(good().valid()); }

HSMATCH_TEST(config_valid_rejects_each_bad_field) {
  InstrumentConfig c = good();
  c.min_price = 0;
  HSMATCH_CHECK(!c.valid());
  c = good();
  c.min_price = 2000;  // min > max
  HSMATCH_CHECK(!c.valid());
  c = good();
  c.lot_size = 0;
  HSMATCH_CHECK(!c.valid());
  c = good();
  c.max_qty = 0;  // < lot_size
  HSMATCH_CHECK(!c.valid());
  c = good();
  c.max_orders = 0;
  HSMATCH_CHECK(!c.valid());
  c = good();
  c.max_levels = 0;
  HSMATCH_CHECK(!c.valid());
}

HSMATCH_TEST(config_valid_rejects_overflowing_qty_bound) {
  InstrumentConfig c = good();
  c.max_qty = std::numeric_limits<std::int64_t>::max() / 2;
  c.max_orders = 4;  // max_qty * max_orders > INT64_MAX / 2
  HSMATCH_CHECK(!c.valid());
  c.max_orders = 1;  // exactly at the bound
  HSMATCH_CHECK(c.valid());
}

HSMATCH_TEST(events_compare_by_every_field) {
  ExecutionReport a{};
  ExecutionReport b{};
  HSMATCH_CHECK(a == b);
  b.last_qty = 1;
  HSMATCH_CHECK(!(a == b));
  Trade t1{}, t2{};
  HSMATCH_CHECK(t1 == t2);
  t2.maker_order_id = 9;
  HSMATCH_CHECK(!(t1 == t2));
  BookDelta d1{}, d2{};
  HSMATCH_CHECK(d1 == d2);
  d2.order_count = 3;
  HSMATCH_CHECK(!(d1 == d2));
  HSMATCH_CHECK(Event{a} != Event{b});
}

HSMATCH_TEST(recording_sink_receives_all_event_kinds) {
  Rec r;
  r(ExecutionReport{});
  r(Trade{});
  r(BookDelta{});
  HSMATCH_CHECK_EQ(r.ev.size(), 3u);
  HSMATCH_CHECK_EQ(r.ev[1].index(), 1u);
}

HSMATCH_TEST_MAIN()
