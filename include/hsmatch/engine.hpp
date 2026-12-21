#pragma once

// Deterministic single-threaded price-time matching engine for ONE instrument.
// No clock, no randomness, no I/O; no heap allocation after construction.
// Semantics: docs/superpowers/specs/2026-12-21-hsmatch-m1-design.md.
//
// Rulings made while implementing (see the ledger): inputs are validated in the
// order price, qty, duplicate id, pool; PoolExhausted is decided before any
// matching, from pre-match counts, and only if the order would rest; BookDeltas
// of one input are ordered by price ascending, Buy before Sell on equal price.

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

#include "hsmatch/detail/id_index.hpp"
#include "hsmatch/detail/level_book.hpp"
#include "hsmatch/detail/order_pool.hpp"
#include "hsmatch/events.hpp"
#include "hsmatch/instrument.hpp"
#include "hsmatch/types.hpp"

namespace hsmatch {

class Engine {
 public:
  explicit Engine(const InstrumentConfig& cfg)
      : cfg_(cfg),
        pool_(cfg.max_orders),
        bids_(Side::Buy, cfg.max_levels),
        asks_(Side::Sell, cfg.max_levels),
        idx_(cfg.max_orders) {
    assert(cfg.valid());
    touched_.reserve(2ull * cfg.max_levels + 4);
  }

  template <EventSink S>
  void on_new_order(const NewOrder& in, S& sink) {
    begin(in.ts_ns);
    const bool is_limit = in.type == OrdType::Limit;
    if (is_limit ? !price_ok(in.price) : in.price != 0)
      return reject(sink, in.participant, in.cl_ord_id, in.side, in.price, RejectReason::InvalidPrice);
    if (!qty_ok(in.qty))
      return reject(sink, in.participant, in.cl_ord_id, in.side, in.price, RejectReason::InvalidQty);
    if (idx_.find(in.participant, in.cl_ord_id))
      return reject(sink, in.participant, in.cl_ord_id, in.side, in.price, RejectReason::DuplicateClOrdId);
    const Qty avail = crossable(in.side, is_limit, in.price);
    const bool would_rest = is_limit && in.tif == Tif::Gtc && avail < in.qty;
    if (would_rest && !pool_ok(in.side, in.price, false, false))
      return reject(sink, in.participant, in.cl_ord_id, in.side, in.price, RejectReason::PoolExhausted);

    detail::Order o;
    o.order_id = next_order_id_++;
    o.cl_ord_id = in.cl_ord_id;
    o.participant = in.participant;
    o.side = in.side;
    o.price = in.price;
    o.leaves = in.qty;
    report(sink, o, ExecType::New);
    if (in.tif == Tif::Fok && avail < in.qty) {
      o.leaves = 0;
      report(sink, o, ExecType::Cancelled);
      return;
    }
    match(sink, o, is_limit, in.price);
    if (o.leaves > 0) {
      if (is_limit && in.tif == Tif::Gtc)
        rest(o);
      else
        report(sink, o, ExecType::Cancelled);
    }
    emit_deltas(sink);
  }

  template <EventSink S>
  void on_cancel(const CancelOrder& in, S& sink) {
    begin(in.ts_ns);
    detail::Order* o = idx_.find(in.participant, in.cl_ord_id);
    if (!o) return reject(sink, in.participant, in.cl_ord_id, Side::Buy, 0, RejectReason::UnknownOrder);
    touch(o->side, o->price);
    detail::Order copy = *o;
    book(o->side).unlink(o);
    idx_.erase(in.participant, in.cl_ord_id);
    pool_.free(o);
    copy.leaves = 0;
    report(sink, copy, ExecType::Cancelled);
    emit_deltas(sink);
  }

  template <EventSink S>
  void on_replace(const ReplaceOrder& in, S& sink) {
    begin(in.ts_ns);
    detail::Order* cur = idx_.find(in.participant, in.orig_cl_ord_id);
    if (!cur)
      return reject(sink, in.participant, in.orig_cl_ord_id, Side::Buy, in.price, RejectReason::UnknownOrder);
    const Side side = cur->side;
    auto rej = [&](RejectReason r) {
      reject(sink, in.participant, in.orig_cl_ord_id, side, in.price, r, cur->order_id);
    };
    if (!price_ok(in.price)) return rej(RejectReason::InvalidPrice);
    if (!qty_ok(in.qty)) return rej(RejectReason::InvalidQty);
    if (in.new_cl_ord_id != in.orig_cl_ord_id && idx_.find(in.participant, in.new_cl_ord_id))
      return rej(RejectReason::DuplicateClOrdId);
    if (in.price == cur->price && in.qty == cur->leaves) return rej(RejectReason::NoChange);

    if (in.price == cur->price && in.qty < cur->leaves) {  // keep priority
      touch(side, cur->price);
      book(side).shrink(cur, in.qty);
      idx_.erase(in.participant, in.orig_cl_ord_id);
      cur->cl_ord_id = in.new_cl_ord_id;
      idx_.insert(in.participant, in.new_cl_ord_id, cur);
      report(sink, *cur, ExecType::Replaced);
      emit_deltas(sink);
      return;
    }
    // Loses priority: re-enter as a fresh GTC limit under the same order_id.
    const Qty avail = crossable(side, true, in.price);
    if (avail < in.qty) {  // would rest
      const detail::Level* old = book(side).find(cur->price);
      const bool empties = old && old->count == 1 && in.price != cur->price;
      if (!pool_ok(side, in.price, true, empties)) return rej(RejectReason::PoolExhausted);
    }
    touch(side, cur->price);
    detail::Order o = *cur;
    book(side).unlink(cur);
    idx_.erase(in.participant, in.orig_cl_ord_id);
    pool_.free(cur);
    o.prev = o.next = nullptr;
    o.cl_ord_id = in.new_cl_ord_id;
    o.price = in.price;
    o.leaves = in.qty;
    report(sink, o, ExecType::Replaced);
    match(sink, o, true, in.price);
    if (o.leaves > 0) rest(o);
    emit_deltas(sink);
  }

  BookSnapshot snapshot(std::size_t depth) const {
    BookSnapshot s;
    s.event_seq = seq_ - 1;
    auto fill = [&](const detail::LevelBook& b, std::vector<BookLevel>& out) {
      for (std::uint32_t i = 0; i < b.size() && i < depth; ++i) {
        const detail::Level& l = b.rank(i);
        out.push_back(BookLevel{l.price, l.qty, l.count});
      }
    };
    fill(bids_, s.bids);
    fill(asks_, s.asks);
    return s;
  }
  std::uint64_t next_event_seq() const noexcept { return seq_; }

 private:
  struct Touch {
    Price price;
    std::uint8_t side;
    Qty qty;
    std::uint32_t n;
  };

  void begin(std::uint64_t ts) noexcept {
    ts_ = ts;
    touched_.clear();
  }
  detail::LevelBook& book(Side s) noexcept { return s == Side::Buy ? bids_ : asks_; }
  const detail::LevelBook& book(Side s) const noexcept { return s == Side::Buy ? bids_ : asks_; }
  bool price_ok(Price p) const noexcept { return p >= cfg_.min_price && p <= cfg_.max_price; }
  bool qty_ok(Qty q) const noexcept { return q > 0 && q <= cfg_.max_qty && q % cfg_.lot_size == 0; }

  // Liquidity on the opposite side at prices crossing `limit` (market: all).
  Qty crossable(Side taker, bool is_limit, Price limit) const noexcept {
    const detail::LevelBook& opp = book(taker == Side::Buy ? Side::Sell : Side::Buy);
    Qty t = 0;
    for (std::uint32_t i = 0; i < opp.size(); ++i) {
      const detail::Level& l = opp.rank(i);
      if (is_limit && (taker == Side::Buy ? l.price > limit : l.price < limit)) break;
      t += l.qty;
    }
    return t;
  }

  bool pool_ok(Side side, Price price, bool from_own_slot, bool old_level_empties) const noexcept {
    if (!from_own_slot && pool_.in_use() >= cfg_.max_orders) return false;
    const detail::LevelBook& b = book(side);
    if (b.find(price)) return true;
    return b.size() - (old_level_empties ? 1u : 0u) < cfg_.max_levels;
  }

  void touch(Side s, Price p) {
    const auto side = static_cast<std::uint8_t>(s);
    auto it = touched_.begin();
    for (; it != touched_.end(); ++it) {
      if (it->price == p && it->side == side) return;
      if (it->price > p || (it->price == p && it->side > side)) break;
    }
    const detail::Level* l = book(s).find(p);
    touched_.insert(it, Touch{p, side, l ? l->qty : 0, l ? l->count : 0});  // capacity reserved
  }

  template <class S>
  void emit_deltas(S& sink) {
    for (const Touch& t : touched_) {
      const Side s = static_cast<Side>(t.side);
      const detail::Level* l = book(s).find(t.price);
      const Qty q = l ? l->qty : 0;
      const std::uint32_t n = l ? l->count : 0;
      if (q == t.qty && n == t.n) continue;
      sink(BookDelta{seq_++, s, t.price, q, n, ts_});
    }
  }

  template <class S>
  void report(S& sink, const detail::Order& o, ExecType t, Qty last_qty = 0, Price last_price = 0,
              RejectReason r = RejectReason::None) {
    ExecutionReport e{};
    e.event_seq = seq_++;
    e.participant = o.participant;
    e.cl_ord_id = o.cl_ord_id;
    e.order_id = o.order_id;
    e.exec_type = t;
    e.reject = r;
    e.side = o.side;
    e.price = o.price;
    e.leaves_qty = (t == ExecType::Cancelled || t == ExecType::Rejected) ? 0 : o.leaves;
    e.last_qty = last_qty;
    e.last_price = last_price;
    e.cum_qty = o.cum;
    e.ts_ns = ts_;
    sink(e);
  }

  template <class S>
  void reject(S& sink, std::uint32_t p, std::uint64_t cl, Side s, Price px, RejectReason r,
              std::uint64_t order_id = 0) {
    detail::Order o;
    o.order_id = order_id;
    o.participant = p;
    o.cl_ord_id = cl;
    o.side = s;
    o.price = px;
    report(sink, o, ExecType::Rejected, 0, 0, r);
  }

  template <class S>
  void match(S& sink, detail::Order& taker, bool is_limit, Price limit) {
    const Side maker_side = taker.side == Side::Buy ? Side::Sell : Side::Buy;
    detail::LevelBook& opp = book(maker_side);
    while (taker.leaves > 0 && !opp.empty()) {
      const detail::Level* lvl = opp.best();
      const Price p = lvl->price;
      if (is_limit && (taker.side == Side::Buy ? p > limit : p < limit)) break;
      touch(maker_side, p);
      detail::Order* m = opp.best()->head;
      const Qty fill = std::min(taker.leaves, m->leaves);
      opp.fill(m, fill);
      taker.leaves -= fill;
      taker.cum += fill;
      sink(Trade{seq_++, p, fill, m->order_id, taker.order_id, taker.side, ts_});
      report(sink, *m, ExecType::Trade, fill, p);
      report(sink, taker, ExecType::Trade, fill, p);
      if (m->leaves == 0) {
        idx_.erase(m->participant, m->cl_ord_id);
        opp.unlink(m);
        pool_.free(m);
      }
    }
  }

  void rest(const detail::Order& o) {
    touch(o.side, o.price);
    detail::Order* n = pool_.alloc();
    assert(n);
    *n = o;
    n->prev = n->next = nullptr;
    [[maybe_unused]] const bool a = book(o.side).push_back(n);
    [[maybe_unused]] const bool b = idx_.insert(o.participant, o.cl_ord_id, n);
    assert(a && b);
  }

  InstrumentConfig cfg_;
  detail::OrderPool pool_;
  detail::LevelBook bids_;
  detail::LevelBook asks_;
  detail::IdIndex idx_;
  std::vector<Touch> touched_;
  std::uint64_t next_order_id_ = 1;
  std::uint64_t seq_ = 1;
  std::uint64_t ts_ = 0;
};

}  // namespace hsmatch
