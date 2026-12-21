#pragma once

// Behavioural scenarios shared by the reference engine and the core engine.
// Each scenario is a function template over the engine type; use
// HSMATCH_SCENARIO_TESTS(EngineType, prefix) to register them as tests.

#include <cstdint>
#include <string>
#include <vector>

#include "hsmatch/events.hpp"
#include "hsmatch/instrument.hpp"
#include "hsmatch_test.hpp"
#include "recording_sink.hpp"

namespace hsmatch::scen {

inline InstrumentConfig default_cfg() { return InstrumentConfig{1, 1000, 1, 1000000, 16, 16}; }

template <class E>
struct H {
  E e;
  RecordingSink sink;
  std::uint64_t ts = 0;
  std::uint64_t next_seq = 1;

  explicit H(InstrumentConfig c = default_cfg()) : e(c) {}

  std::vector<Event> finish() {
    for (const Event& ev : sink.events) {
      const std::uint64_t seq = std::visit([](const auto& x) { return x.event_seq; }, ev);
      HSMATCH_CHECK_EQ(seq, next_seq);
      ++next_seq;
    }
    HSMATCH_CHECK_EQ(e.next_event_seq(), next_seq);
    return sink.events;
  }
  std::vector<Event> add(std::uint32_t p, std::uint64_t id, Side s, Price px, Qty q,
                         Tif t = Tif::Gtc, OrdType ty = OrdType::Limit) {
    sink.events.clear();
    ++ts;
    e.on_new_order(NewOrder{p, id, s, ty, t, px, q, ts}, sink);
    return finish();
  }
  std::vector<Event> market(std::uint32_t p, std::uint64_t id, Side s, Qty q) {
    return add(p, id, s, 0, q, Tif::Ioc, OrdType::Market);
  }
  std::vector<Event> cancel(std::uint32_t p, std::uint64_t id) {
    sink.events.clear();
    ++ts;
    e.on_cancel(CancelOrder{p, id, ts}, sink);
    return finish();
  }
  std::vector<Event> replace(std::uint32_t p, std::uint64_t orig, std::uint64_t nw, Price px, Qty q) {
    sink.events.clear();
    ++ts;
    e.on_replace(ReplaceOrder{p, orig, nw, px, q, ts}, sink);
    return finish();
  }

  // Expected-event builders: seq is the absolute event_seq; ts is the last input's.
  ExecutionReport ER(std::uint64_t seq, std::uint32_t p, std::uint64_t cl, std::uint64_t oid,
                     ExecType t, Side s, Price px, Qty leaves, Qty lq = 0, Price lp = 0,
                     Qty cum = 0, RejectReason r = RejectReason::None) const {
    return ExecutionReport{seq, p, cl, oid, t, r, s, px, leaves, lq, lp, cum, ts};
  }
  Trade TR(std::uint64_t seq, Price px, Qty q, std::uint64_t maker, std::uint64_t taker,
           Side taker_side) const {
    return Trade{seq, px, q, maker, taker, taker_side, ts};
  }
  BookDelta BD(std::uint64_t seq, Side s, Price px, Qty q, std::uint32_t n) const {
    return BookDelta{seq, s, px, q, n, ts};
  }
};

// "E"=ExecutionReport, "T"=Trade, "D"=BookDelta, e.g. "ETEED".
inline std::string kinds(const std::vector<Event>& ev) {
  std::string s;
  for (const Event& e : ev) s += "ETD"[e.index()];
  return s;
}
inline const ExecutionReport& er(const std::vector<Event>& ev, std::size_t i) {
  return std::get<ExecutionReport>(ev.at(i));
}
inline const Trade& tr(const std::vector<Event>& ev, std::size_t i) { return std::get<Trade>(ev.at(i)); }
inline const BookDelta& bd(const std::vector<Event>& ev, std::size_t i) { return std::get<BookDelta>(ev.at(i)); }
inline std::vector<Trade> trades(const std::vector<Event>& ev) {
  std::vector<Trade> t;
  for (const Event& e : ev)
    if (const auto* x = std::get_if<Trade>(&e)) t.push_back(*x);
  return t;
}

using Lv = std::vector<BookLevel>;
inline bool levels_eq(const Lv& a, const Lv& b) { return a == b; }

// 1. Limit buy on an empty book rests.
template <class E>
void s01_rest_on_empty() {
  H<E> h;
  auto ev = h.add(1, 1, Side::Buy, 100, 10);
  HSMATCH_CHECK_EQ(ev.size(), 2u);
  HSMATCH_CHECK(ev.size() == 2 && ev[0] == Event{h.ER(1, 1, 1, 1, ExecType::New, Side::Buy, 100, 10)});
  HSMATCH_CHECK(ev.size() == 2 && ev[1] == Event{h.BD(2, Side::Buy, 100, 10, 1)});
}

// 2. Crossing limit trades at the resting price; exact event order.
template <class E>
void s02_cross_and_rest() {
  H<E> h;
  h.add(2, 1, Side::Sell, 100, 5);           // oid 1, seq 1-2
  auto ev = h.add(1, 1, Side::Buy, 101, 8);  // oid 2
  HSMATCH_CHECK_EQ(ev.size(), 6u);
  if (ev.size() != 6) return;
  HSMATCH_CHECK(ev[0] == Event{h.ER(3, 1, 1, 2, ExecType::New, Side::Buy, 101, 8)});
  HSMATCH_CHECK(ev[1] == Event{h.TR(4, 100, 5, 1, 2, Side::Buy)});
  HSMATCH_CHECK(ev[2] == Event{h.ER(5, 2, 1, 1, ExecType::Trade, Side::Sell, 100, 0, 5, 100, 5)});
  HSMATCH_CHECK(ev[3] == Event{h.ER(6, 1, 1, 2, ExecType::Trade, Side::Buy, 101, 3, 5, 100, 5)});
  // Level deltas ascending by price: the emptied ask 100, then the new bid 101.
  HSMATCH_CHECK(ev[4] == Event{h.BD(7, Side::Sell, 100, 0, 0)});
  HSMATCH_CHECK(ev[5] == Event{h.BD(8, Side::Buy, 101, 3, 1)});
}

// 3. Time priority within a price.
template <class E>
void s03_time_priority() {
  H<E> h;
  h.add(2, 1, Side::Sell, 100, 5);  // oid 1 (A)
  h.add(3, 1, Side::Sell, 100, 5);  // oid 2 (B)
  auto t = trades(h.add(1, 1, Side::Buy, 100, 7));
  HSMATCH_CHECK_EQ(t.size(), 2u);
  if (t.size() != 2) return;
  HSMATCH_CHECK_EQ(t[0].maker_order_id, 1u);
  HSMATCH_CHECK_EQ(t[0].qty, 5);
  HSMATCH_CHECK_EQ(t[1].maker_order_id, 2u);
  HSMATCH_CHECK_EQ(t[1].qty, 2);
  auto snap = h.e.snapshot(5);
  HSMATCH_CHECK(snap.asks == (Lv{{100, 3, 1}}));
}

// 4. Price priority: the better price trades first.
template <class E>
void s04_price_priority() {
  H<E> h;
  h.add(2, 1, Side::Sell, 101, 5);  // oid 1
  h.add(2, 2, Side::Sell, 100, 5);  // oid 2
  auto t = trades(h.add(1, 1, Side::Buy, 101, 5));
  HSMATCH_CHECK_EQ(t.size(), 1u);
  if (t.size() != 1) return;
  HSMATCH_CHECK_EQ(t[0].price, 100);
  HSMATCH_CHECK_EQ(t[0].maker_order_id, 2u);
  HSMATCH_CHECK(h.e.snapshot(5).asks == (Lv{{101, 5, 1}}));
}

// 5. Market order sweeps levels; the remainder is cancelled and never rests.
template <class E>
void s05_market_sweep() {
  H<E> h;
  h.add(2, 1, Side::Sell, 100, 4);
  h.add(2, 2, Side::Sell, 102, 3);
  auto ev = h.market(1, 1, Side::Buy, 10);
  HSMATCH_CHECK_EQ(kinds(ev), std::string("ETEETEEEDD"));
  if (ev.size() != 10) return;
  HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::New);
  HSMATCH_CHECK_EQ(er(ev, 0).price, 0);
  HSMATCH_CHECK_EQ(tr(ev, 1).price, 100);
  HSMATCH_CHECK_EQ(tr(ev, 4).price, 102);
  HSMATCH_CHECK_EQ(er(ev, 3).leaves_qty, 6);
  HSMATCH_CHECK_EQ(er(ev, 6).leaves_qty, 3);
  HSMATCH_CHECK_EQ(er(ev, 7).exec_type, ExecType::Cancelled);
  HSMATCH_CHECK_EQ(er(ev, 7).leaves_qty, 0);
  HSMATCH_CHECK_EQ(er(ev, 7).cum_qty, 7);
  HSMATCH_CHECK(h.e.snapshot(5).bids.empty());
  HSMATCH_CHECK(h.e.snapshot(5).asks.empty());
}

// 6. Market order on an empty book: New then Cancelled, nothing else.
template <class E>
void s06_market_empty_book() {
  H<E> h;
  auto ev = h.market(1, 1, Side::Sell, 5);
  HSMATCH_CHECK_EQ(kinds(ev), std::string("EE"));
  if (ev.size() != 2) return;
  HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::New);
  HSMATCH_CHECK_EQ(er(ev, 1).exec_type, ExecType::Cancelled);
  HSMATCH_CHECK_EQ(er(ev, 1).leaves_qty, 0);
  HSMATCH_CHECK(h.e.snapshot(5).bids.empty());
}

// 7. IOC: trades what it can, cancels the rest.
template <class E>
void s07_ioc() {
  H<E> h;
  h.add(2, 1, Side::Sell, 100, 4);
  auto ev = h.add(1, 1, Side::Buy, 100, 10, Tif::Ioc);
  HSMATCH_CHECK_EQ(kinds(ev), std::string("ETEEED"));
  if (ev.size() != 6) return;
  HSMATCH_CHECK_EQ(er(ev, 4).exec_type, ExecType::Cancelled);
  HSMATCH_CHECK_EQ(er(ev, 4).cum_qty, 4);
  HSMATCH_CHECK_EQ(er(ev, 4).leaves_qty, 0);
  HSMATCH_CHECK(h.e.snapshot(5).bids.empty());
}

// 8. FOK: all or nothing.
template <class E>
void s08_fok() {
  {  // exactly enough liquidity across two levels: fills
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 6);
    h.add(2, 2, Side::Sell, 101, 4);
    auto ev = h.add(1, 1, Side::Buy, 101, 10, Tif::Fok);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ETEETEEDD"));
    HSMATCH_CHECK(h.e.snapshot(5).asks.empty());
    HSMATCH_CHECK(h.e.snapshot(5).bids.empty());
  }
  {  // one lot short: nothing trades, book unchanged
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 6);
    h.add(2, 2, Side::Sell, 101, 3);
    auto ev = h.add(1, 1, Side::Buy, 101, 10, Tif::Fok);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("EE"));
    if (ev.size() == 2) {
      HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::New);
      HSMATCH_CHECK_EQ(er(ev, 1).exec_type, ExecType::Cancelled);
      HSMATCH_CHECK_EQ(er(ev, 1).cum_qty, 0);
    }
    HSMATCH_CHECK(h.e.snapshot(5).asks == (Lv{{100, 6, 1}, {101, 3, 1}}));
  }
  {  // the limit price excludes the second level
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 6);
    h.add(2, 2, Side::Sell, 101, 4);
    auto ev = h.add(1, 1, Side::Buy, 100, 10, Tif::Fok);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("EE"));
    HSMATCH_CHECK(h.e.snapshot(5).asks == (Lv{{100, 6, 1}, {101, 4, 1}}));
  }
  {  // market FOK: fill entirely or cancel
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 6);
    auto ev = h.add(1, 1, Side::Buy, 0, 7, Tif::Fok, OrdType::Market);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("EE"));
    HSMATCH_CHECK(h.e.snapshot(5).asks == (Lv{{100, 6, 1}}));
  }
}

// 9. Cancel.
template <class E>
void s09_cancel() {
  H<E> h;
  h.add(1, 1, Side::Buy, 100, 10);  // oid 1
  h.add(2, 1, Side::Sell, 100, 4);  // fills 4 of oid 1
  auto ev = h.cancel(1, 1);
  HSMATCH_CHECK_EQ(kinds(ev), std::string("ED"));
  if (ev.size() == 2) {
    HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::Cancelled);
    HSMATCH_CHECK_EQ(er(ev, 0).order_id, 1u);
    HSMATCH_CHECK_EQ(er(ev, 0).leaves_qty, 0);
    HSMATCH_CHECK_EQ(er(ev, 0).cum_qty, 4);
    HSMATCH_CHECK(ev[1] == Event{h.BD(h.next_seq - 1, Side::Buy, 100, 0, 0)});
  }
  ev = h.cancel(1, 1);  // already gone
  HSMATCH_CHECK_EQ(kinds(ev), std::string("E"));
  if (ev.size() == 1) {
    HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::Rejected);
    HSMATCH_CHECK_EQ(er(ev, 0).reject, RejectReason::UnknownOrder);
  }
  h.add(1, 5, Side::Buy, 90, 1);
  ev = h.cancel(2, 5);  // another participant's id space
  HSMATCH_CHECK_EQ(kinds(ev), std::string("E"));
  if (ev.size() == 1) HSMATCH_CHECK_EQ(er(ev, 0).reject, RejectReason::UnknownOrder);
  ev = h.cancel(1, 99);  // never existed
  HSMATCH_CHECK_EQ(er(ev, 0).reject, RejectReason::UnknownOrder);
  HSMATCH_CHECK(h.e.snapshot(5).bids == (Lv{{90, 1, 1}}));
}

// 10. Replace.
template <class E>
void s10_replace() {
  {  // qty down keeps priority
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 5);  // A oid 1
    h.add(3, 1, Side::Sell, 100, 5);  // B oid 2
    auto ev = h.replace(2, 1, 11, 100, 2);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ED"));
    if (ev.size() == 2) {
      HSMATCH_CHECK(ev[0] == Event{h.ER(h.next_seq - 2, 2, 11, 1, ExecType::Replaced, Side::Sell, 100, 2)});
      HSMATCH_CHECK(ev[1] == Event{h.BD(h.next_seq - 1, Side::Sell, 100, 7, 2)});
    }
    auto t = trades(h.add(1, 1, Side::Buy, 100, 3));
    HSMATCH_CHECK_EQ(t.size(), 2u);
    if (t.size() == 2) {
      HSMATCH_CHECK_EQ(t[0].maker_order_id, 1u);
      HSMATCH_CHECK_EQ(t[0].qty, 2);
      HSMATCH_CHECK_EQ(t[1].maker_order_id, 2u);
      HSMATCH_CHECK_EQ(t[1].qty, 1);
    }
    // the replaced order is now addressed by its new id
    HSMATCH_CHECK_EQ(er(h.cancel(2, 1), 0).reject, RejectReason::UnknownOrder);
  }
  {  // qty up loses priority
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 5);
    h.add(3, 1, Side::Sell, 100, 5);
    auto ev = h.replace(2, 1, 11, 100, 9);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ED"));
    if (ev.size() == 2) HSMATCH_CHECK(ev[1] == Event{h.BD(h.next_seq - 1, Side::Sell, 100, 14, 2)});
    auto t = trades(h.add(1, 1, Side::Buy, 100, 3));
    HSMATCH_CHECK_EQ(t.size(), 1u);
    if (t.size() == 1) HSMATCH_CHECK_EQ(t[0].maker_order_id, 2u);
  }
  {  // price change loses priority and moves levels
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 5);
    h.add(3, 1, Side::Sell, 100, 5);
    auto ev = h.replace(2, 1, 11, 101, 5);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("EDD"));
    if (ev.size() == 3) {
      HSMATCH_CHECK(ev[1] == Event{h.BD(h.next_seq - 2, Side::Sell, 100, 5, 1)});
      HSMATCH_CHECK(ev[2] == Event{h.BD(h.next_seq - 1, Side::Sell, 101, 5, 1)});
    }
  }
  {  // replace into a crossing price matches immediately
    H<E> h;
    h.add(1, 1, Side::Buy, 100, 5);   // oid 1
    h.add(2, 1, Side::Sell, 101, 5);  // oid 2
    auto ev = h.replace(2, 1, 11, 99, 5);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ETEEDD"));
    if (ev.size() == 6) {
      HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::Replaced);
      HSMATCH_CHECK_EQ(er(ev, 0).price, 99);
      HSMATCH_CHECK_EQ(tr(ev, 1).price, 100);
      HSMATCH_CHECK_EQ(tr(ev, 1).taker_order_id, 2u);
      HSMATCH_CHECK_EQ(er(ev, 3).cl_ord_id, 11u);
      HSMATCH_CHECK_EQ(er(ev, 3).leaves_qty, 0);
      HSMATCH_CHECK(ev[4] == Event{h.BD(h.next_seq - 2, Side::Buy, 100, 0, 0)});
      HSMATCH_CHECK(ev[5] == Event{h.BD(h.next_seq - 1, Side::Sell, 101, 0, 0)});
    }
    HSMATCH_CHECK(h.e.snapshot(5).bids.empty());
    HSMATCH_CHECK(h.e.snapshot(5).asks.empty());
  }
  {  // rejects
    H<E> h(InstrumentConfig{1, 1000, 10, 1000, 16, 16});
    h.add(1, 1, Side::Buy, 100, 50);
    h.add(1, 2, Side::Buy, 99, 50);
    auto rej = [&](std::vector<Event> ev, RejectReason r) {
      HSMATCH_CHECK_EQ(kinds(ev), std::string("E"));
      if (ev.size() == 1) {
        HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::Rejected);
        HSMATCH_CHECK_EQ(er(ev, 0).reject, r);
      }
    };
    rej(h.replace(1, 1, 11, 100, 50), RejectReason::NoChange);
    rej(h.replace(1, 1, 11, 100, 0), RejectReason::InvalidQty);
    rej(h.replace(1, 1, 11, 100, 25), RejectReason::InvalidQty);  // not a lot multiple
    rej(h.replace(1, 1, 11, 100, 1001), RejectReason::InvalidQty);  // > max_qty and not a multiple
    rej(h.replace(1, 1, 11, 1001, 20), RejectReason::InvalidPrice);
    rej(h.replace(1, 77, 11, 100, 20), RejectReason::UnknownOrder);
    rej(h.replace(1, 1, 2, 100, 20), RejectReason::DuplicateClOrdId);  // id 2 is live
    // keeping the same id is fine
    auto ev = h.replace(1, 1, 1, 100, 20);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ED"));
  }
  {  // replace of a partially filled order; reduces leaves, cum_qty carried
    H<E> h;
    h.add(1, 1, Side::Buy, 100, 10);  // oid 1
    h.add(2, 1, Side::Sell, 100, 4);  // fills 4, leaves 6
    h.add(3, 1, Side::Buy, 100, 5);   // oid 3 behind it
    auto ev = h.replace(1, 1, 11, 100, 4);
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ED"));
    if (ev.size() == 2) {
      HSMATCH_CHECK_EQ(er(ev, 0).leaves_qty, 4);
      HSMATCH_CHECK_EQ(er(ev, 0).cum_qty, 4);
    }
    auto t = trades(h.add(2, 2, Side::Sell, 100, 5));
    HSMATCH_CHECK_EQ(t.size(), 2u);
    if (t.size() == 2) {
      HSMATCH_CHECK_EQ(t[0].maker_order_id, 1u);  // kept priority over oid 3
      HSMATCH_CHECK_EQ(t[0].qty, 4);
    }
  }
  {  // replace that crosses and partially fills rests the remainder, same order_id
    H<E> h;
    h.add(2, 1, Side::Sell, 100, 3);  // oid 1
    h.add(1, 5, Side::Buy, 99, 10);   // oid 2
    auto ev = h.replace(1, 5, 6, 100, 10);
    // deltas by price: Buy 99 (emptied), then at price 100 the new Buy level before the emptied Sell level
    HSMATCH_CHECK_EQ(kinds(ev), std::string("ETEEDDD"));
    HSMATCH_CHECK_EQ(er(h.cancel(1, 5), 0).reject, RejectReason::UnknownOrder);  // old id is gone
    HSMATCH_CHECK(h.e.snapshot(5).bids == (Lv{{100, 7, 1}}));
    HSMATCH_CHECK_EQ(er(h.cancel(1, 6), 0).order_id, 2u);
  }
}

// 11. Rejects at acceptance.
template <class E>
void s11_rejects() {
  auto rej = [](std::vector<Event> ev, RejectReason r) {
    HSMATCH_CHECK_EQ(kinds(ev), std::string("E"));
    if (ev.size() == 1) {
      HSMATCH_CHECK_EQ(er(ev, 0).exec_type, ExecType::Rejected);
      HSMATCH_CHECK_EQ(er(ev, 0).reject, r);
      HSMATCH_CHECK_EQ(er(ev, 0).order_id, 0u);
      HSMATCH_CHECK_EQ(er(ev, 0).leaves_qty, 0);
    }
  };
  H<E> h;
  rej(h.add(1, 1, Side::Buy, 0, 5), RejectReason::InvalidPrice);
  rej(h.add(1, 2, Side::Buy, 1001, 5), RejectReason::InvalidPrice);
  rej(h.add(1, 3, Side::Buy, -3, 5), RejectReason::InvalidPrice);
  rej(h.add(1, 4, Side::Buy, 100, 5, Tif::Ioc, OrdType::Market), RejectReason::InvalidPrice);
  rej(h.add(1, 5, Side::Buy, 100, 0), RejectReason::InvalidQty);
  rej(h.add(1, 6, Side::Buy, 100, -4), RejectReason::InvalidQty);
  rej(h.add(1, 7, Side::Buy, 100, 1000001), RejectReason::InvalidQty);
  // bounds are inclusive
  HSMATCH_CHECK_EQ(kinds(h.add(1, 8, Side::Buy, 1, 5)), std::string("ED"));
  HSMATCH_CHECK_EQ(kinds(h.add(1, 9, Side::Sell, 1000, 1000000)), std::string("ED"));
  // duplicate live id; a different participant may reuse the id
  rej(h.add(1, 8, Side::Buy, 50, 5), RejectReason::DuplicateClOrdId);
  HSMATCH_CHECK_EQ(kinds(h.add(2, 8, Side::Buy, 50, 5)), std::string("ED"));
  // a rejected input changes nothing: book has exactly the three accepted orders
  HSMATCH_CHECK(h.e.snapshot(5).bids == (Lv{{50, 5, 1}, {1, 5, 1}}));
  // lot size
  H<E> g(InstrumentConfig{1, 1000, 10, 1000, 16, 16});
  rej(g.add(1, 1, Side::Buy, 100, 15), RejectReason::InvalidQty);
  HSMATCH_CHECK_EQ(kinds(g.add(1, 2, Side::Buy, 100, 20)), std::string("ED"));
}

// 12. Pool exhaustion.
template <class E>
void s12_pools() {
  auto rej = [](std::vector<Event> ev) {
    HSMATCH_CHECK_EQ(kinds(ev), std::string("E"));
    if (ev.size() == 1) HSMATCH_CHECK_EQ(er(ev, 0).reject, RejectReason::PoolExhausted);
  };
  {  // order slots
    H<E> h(InstrumentConfig{1, 1000, 1, 1000, 2, 16});
    h.add(1, 1, Side::Buy, 100, 1);
    h.add(1, 2, Side::Buy, 99, 1);
    rej(h.add(1, 3, Side::Buy, 98, 1));
    HSMATCH_CHECK(h.e.snapshot(5).bids == (Lv{{100, 1, 1}, {99, 1, 1}}));
    // an order that does not rest is still accepted while the pool is full
    HSMATCH_CHECK_EQ(kinds(h.add(2, 1, Side::Sell, 100, 1)), std::string("ETEED"));
    // freeing a slot (by that match) makes room again
    HSMATCH_CHECK_EQ(kinds(h.add(1, 3, Side::Buy, 98, 1)), std::string("ED"));
    // and cancel frees one too
    rej(h.add(1, 4, Side::Buy, 97, 1));
    h.cancel(1, 2);
    HSMATCH_CHECK_EQ(kinds(h.add(1, 4, Side::Buy, 97, 1)), std::string("ED"));
  }
  {  // level slots (per side)
    H<E> h(InstrumentConfig{1, 1000, 1, 1000, 16, 1});
    h.add(1, 1, Side::Buy, 100, 1);
    rej(h.add(1, 2, Side::Buy, 99, 1));
    HSMATCH_CHECK_EQ(kinds(h.add(1, 3, Side::Buy, 100, 1)), std::string("ED"));  // same level
    HSMATCH_CHECK_EQ(kinds(h.add(2, 1, Side::Sell, 110, 1)), std::string("ED"));  // other side has its own
  }
}

// 13. BookDelta: one per changed level per input, ascending price; seq contiguous.
template <class E>
void s13_book_delta_rules() {
  H<E> h;
  h.add(2, 1, Side::Sell, 100, 3);
  h.add(2, 2, Side::Sell, 101, 3);
  auto ev = h.add(1, 1, Side::Buy, 102, 10);
  HSMATCH_CHECK_EQ(kinds(ev), std::string("ETEETEEDDD"));
  if (ev.size() == 10) {
    HSMATCH_CHECK(ev[7] == Event{h.BD(h.next_seq - 3, Side::Sell, 100, 0, 0)});
    HSMATCH_CHECK(ev[8] == Event{h.BD(h.next_seq - 2, Side::Sell, 101, 0, 0)});
    HSMATCH_CHECK(ev[9] == Event{h.BD(h.next_seq - 1, Side::Buy, 102, 4, 1)});
  }
  {  // a buy that trades and then rests at the same price as the level it traded against
    H<E> g;
    g.add(2, 1, Side::Sell, 100, 3);
    auto e2 = g.add(1, 1, Side::Buy, 100, 5);
    HSMATCH_CHECK_EQ(kinds(e2), std::string("ETEEDD"));
    if (e2.size() == 6) {
      // equal prices: Buy level before Sell level
      HSMATCH_CHECK_EQ(bd(e2, 4).side, Side::Buy);
      HSMATCH_CHECK_EQ(bd(e2, 5).side, Side::Sell);
    }
  }
}

// 14. Snapshot.
template <class E>
void s14_snapshot() {
  H<E> h;
  h.add(1, 1, Side::Buy, 100, 1);
  h.add(1, 2, Side::Buy, 100, 2);
  h.add(1, 3, Side::Buy, 99, 5);
  h.add(1, 4, Side::Buy, 98, 1);
  h.add(2, 1, Side::Sell, 101, 1);
  h.add(2, 2, Side::Sell, 102, 2);
  h.add(2, 3, Side::Sell, 103, 3);
  auto s2 = h.e.snapshot(2);
  HSMATCH_CHECK(s2.bids == (Lv{{100, 3, 2}, {99, 5, 1}}));
  HSMATCH_CHECK(s2.asks == (Lv{{101, 1, 1}, {102, 2, 1}}));
  auto s9 = h.e.snapshot(9);
  HSMATCH_CHECK_EQ(s9.bids.size(), 3u);
  HSMATCH_CHECK_EQ(s9.asks.size(), 3u);
  HSMATCH_CHECK_EQ(s9.event_seq, h.e.next_event_seq() - 1);
  HSMATCH_CHECK(h.e.snapshot(0).bids.empty());
}

}  // namespace hsmatch::scen

// Registers every scenario as a test named <prefix>_<scenario>.
#define HSMATCH_SCENARIO_ONE(EngineT, prefix, name) \
  HSMATCH_TEST(prefix##_##name) { ::hsmatch::scen::name<EngineT>(); }

#define HSMATCH_SCENARIO_TESTS(EngineT, prefix)           \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s01_rest_on_empty) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s02_cross_and_rest) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s03_time_priority) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s04_price_priority) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s05_market_sweep) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s06_market_empty_book) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s07_ioc) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s08_fok) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s09_cancel) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s11_rejects) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s12_pools) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s13_book_delta_rules) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s14_snapshot)

// Replace scenarios are registered separately (the core gains replace later).
#define HSMATCH_REPLACE_SCENARIO_TESTS(EngineT, prefix) \
  HSMATCH_SCENARIO_ONE(EngineT, prefix, s10_replace)
