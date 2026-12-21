#pragma once

// Deliberately naive reference matching engine (std::map / std::list). It shares
// only the domain types with the real engine and must never include its code.
// Semantics: docs/superpowers/specs/2026-12-21-hsmatch-m1-design.md.

#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <utility>
#include <variant>
#include <vector>

#include "hsmatch/events.hpp"
#include "hsmatch/instrument.hpp"
#include "hsmatch/types.hpp"

namespace hsmatch::ref {

class Engine {
 public:
  explicit Engine(const InstrumentConfig& cfg) : cfg_(cfg) {}

  template <EventSink S>
  void on_new_order(const NewOrder& in, S& sink) {
    begin(in.ts_ns);
    do_new(in);
    flush(sink);
  }
  template <EventSink S>
  void on_cancel(const CancelOrder& in, S& sink) {
    begin(in.ts_ns);
    do_cancel(in);
    flush(sink);
  }
  template <EventSink S>
  void on_replace(const ReplaceOrder& in, S& sink) {
    begin(in.ts_ns);
    do_replace(in);
    flush(sink);
  }

  BookSnapshot snapshot(std::size_t depth) const {
    BookSnapshot s;
    s.event_seq = seq_ - 1;
    for (const auto& [p, q] : bids_) {
      if (s.bids.size() >= depth) break;
      s.bids.push_back(level_of(p, q));
    }
    for (const auto& [p, q] : asks_) {
      if (s.asks.size() >= depth) break;
      s.asks.push_back(level_of(p, q));
    }
    return s;
  }
  std::uint64_t next_event_seq() const { return seq_; }

 private:
  struct Ord {
    std::uint64_t order_id;
    std::uint32_t participant;
    std::uint64_t cl_ord_id;
    Side side;
    Price price;
    Qty leaves;
    Qty cum;
  };
  using Q = std::list<Ord>;
  using Key = std::pair<std::uint32_t, std::uint64_t>;
  struct Loc {
    Side side;
    Price price;
    Q::iterator it;
  };
  struct Tot {
    Qty qty;
    std::uint32_t n;
  };

  static BookLevel level_of(Price p, const Q& q) {
    Qty t = 0;
    for (const Ord& o : q) t += o.leaves;
    return BookLevel{p, t, static_cast<std::uint32_t>(q.size())};
  }

  void begin(std::uint64_t ts) {
    ts_ = ts;
    out_.clear();
    touched_.clear();
  }
  template <class S>
  void flush(S& sink) {
    for (const Event& e : out_) std::visit([&](const auto& x) { sink(x); }, e);
    out_.clear();
  }

  // ---- bookkeeping --------------------------------------------------------
  Tot total(Side s, Price p) const {
    const Q* q = find_level(s, p);
    if (!q) return {0, 0};
    const BookLevel l = level_of(p, *q);
    return {l.qty, l.orders};
  }
  const Q* find_level(Side s, Price p) const {
    if (s == Side::Buy) {
      auto it = bids_.find(p);
      return it == bids_.end() ? nullptr : &it->second;
    }
    auto it = asks_.find(p);
    return it == asks_.end() ? nullptr : &it->second;
  }
  void touch(Side s, Price p) {
    touched_.emplace(std::make_pair(p, static_cast<std::uint8_t>(s)), total(s, p));
  }
  void emit_deltas() {
    for (const auto& [key, before] : touched_) {
      const Side s = static_cast<Side>(key.second);
      const Tot now = total(s, key.first);
      if (now.qty == before.qty && now.n == before.n) continue;
      out_.push_back(BookDelta{seq_++, s, key.first, now.qty, now.n, ts_});
    }
  }
  template <class T>
  void push(T e) {
    e.event_seq = seq_++;
    e.ts_ns = ts_;
    out_.push_back(e);
  }

  void er(const Ord& o, ExecType t, Qty last_qty = 0, Price last_price = 0,
          RejectReason r = RejectReason::None) {
    ExecutionReport e{};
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
    push(e);
  }
  void reject(std::uint32_t p, std::uint64_t cl, Side s, Price px, RejectReason r,
              std::uint64_t order_id = 0) {
    Ord o{order_id, p, cl, s, px, 0, 0};
    er(o, ExecType::Rejected, 0, 0, r);
  }

  bool price_ok(Price p) const { return p >= cfg_.min_price && p <= cfg_.max_price; }
  bool qty_ok(Qty q) const { return q > 0 && q <= cfg_.max_qty && q % cfg_.lot_size == 0; }

  // Liquidity on the opposite side at prices crossing `limit` (market: all).
  Qty crossable(Side taker, bool is_limit, Price limit) const {
    Qty t = 0;
    if (taker == Side::Buy) {
      for (const auto& [p, q] : asks_) {
        if (is_limit && p > limit) break;
        t += level_of(p, q).qty;
      }
    } else {
      for (const auto& [p, q] : bids_) {
        if (is_limit && p < limit) break;
        t += level_of(p, q).qty;
      }
    }
    return t;
  }

  // Slots needed to rest an order of `side` at `price`; `freed_level` is true when
  // the caller is about to remove the last order of that same level first.
  bool pool_ok(Side side, Price price, bool replacing_from_own_slot,
               bool old_level_empties_same_side) const {
    if (!replacing_from_own_slot && resting_ >= cfg_.max_orders) return false;
    if (find_level(side, price)) return true;
    const std::size_t levels = side == Side::Buy ? bids_.size() : asks_.size();
    const std::size_t after = levels - (old_level_empties_same_side ? 1 : 0);
    return after < cfg_.max_levels;
  }

  // ---- matching -----------------------------------------------------------
  template <class Book>
  void match_against(Book& book, Ord& taker, bool is_limit, Price limit) {
    while (taker.leaves > 0 && !book.empty()) {
      auto lvl = book.begin();
      const Price p = lvl->first;
      if (is_limit && (taker.side == Side::Buy ? p > limit : p < limit)) break;
      const Side maker_side = taker.side == Side::Buy ? Side::Sell : Side::Buy;
      touch(maker_side, p);
      Q& q = lvl->second;
      while (taker.leaves > 0 && !q.empty()) {
        Ord& m = q.front();
        const Qty fill = std::min(taker.leaves, m.leaves);
        m.leaves -= fill;
        m.cum += fill;
        taker.leaves -= fill;
        taker.cum += fill;
        push(Trade{0, p, fill, m.order_id, taker.order_id, taker.side, 0});
        er(m, ExecType::Trade, fill, p);
        er(taker, ExecType::Trade, fill, p);
        if (m.leaves == 0) {
          index_.erase({m.participant, m.cl_ord_id});
          --resting_;
          q.pop_front();
        }
      }
      if (q.empty()) book.erase(lvl);
    }
  }
  void match(Ord& taker, bool is_limit, Price limit) {
    if (taker.side == Side::Buy)
      match_against(asks_, taker, is_limit, limit);
    else
      match_against(bids_, taker, is_limit, limit);
  }
  void rest(const Ord& o) {
    touch(o.side, o.price);
    Q& q = o.side == Side::Buy ? bids_[o.price] : asks_[o.price];
    q.push_back(o);
    index_[{o.participant, o.cl_ord_id}] = Loc{o.side, o.price, std::prev(q.end())};
    ++resting_;
  }

  // ---- inputs -------------------------------------------------------------
  void do_new(const NewOrder& in) {
    const bool is_limit = in.type == OrdType::Limit;
    if (is_limit ? !price_ok(in.price) : in.price != 0)
      return reject(in.participant, in.cl_ord_id, in.side, in.price, RejectReason::InvalidPrice);
    if (!qty_ok(in.qty))
      return reject(in.participant, in.cl_ord_id, in.side, in.price, RejectReason::InvalidQty);
    if (index_.count({in.participant, in.cl_ord_id}))
      return reject(in.participant, in.cl_ord_id, in.side, in.price, RejectReason::DuplicateClOrdId);
    const Qty avail = crossable(in.side, is_limit, in.price);
    const bool would_rest = is_limit && in.tif == Tif::Gtc && avail < in.qty;
    if (would_rest && !pool_ok(in.side, in.price, false, false))
      return reject(in.participant, in.cl_ord_id, in.side, in.price, RejectReason::PoolExhausted);

    Ord o{next_order_id_++, in.participant, in.cl_ord_id, in.side, in.price, in.qty, 0};
    er(o, ExecType::New);
    if (in.tif == Tif::Fok && avail < in.qty) {
      o.leaves = 0;
      er(o, ExecType::Cancelled);
      return;
    }
    match(o, is_limit, in.price);
    if (o.leaves > 0) {
      if (is_limit && in.tif == Tif::Gtc) {
        rest(o);
      } else {
        er(o, ExecType::Cancelled);
      }
    }
    emit_deltas();
  }

  void do_cancel(const CancelOrder& in) {
    auto it = index_.find({in.participant, in.cl_ord_id});
    if (it == index_.end())
      return reject(in.participant, in.cl_ord_id, Side::Buy, 0, RejectReason::UnknownOrder);
    const Loc loc = it->second;
    touch(loc.side, loc.price);
    Ord o = *loc.it;
    remove(loc);
    index_.erase(it);
    o.leaves = 0;
    er(o, ExecType::Cancelled);
    emit_deltas();
  }

  void remove(const Loc& loc) {
    if (loc.side == Side::Buy) {
      auto lv = bids_.find(loc.price);
      lv->second.erase(loc.it);
      if (lv->second.empty()) bids_.erase(lv);
    } else {
      auto lv = asks_.find(loc.price);
      lv->second.erase(loc.it);
      if (lv->second.empty()) asks_.erase(lv);
    }
    --resting_;
  }

  void do_replace(const ReplaceOrder& in) {
    auto it = index_.find({in.participant, in.orig_cl_ord_id});
    if (it == index_.end())
      return reject(in.participant, in.orig_cl_ord_id, Side::Buy, in.price, RejectReason::UnknownOrder);
    const Loc loc = it->second;
    const Ord cur = *loc.it;
    auto rej = [&](RejectReason r) {
      reject(in.participant, in.orig_cl_ord_id, cur.side, in.price, r, cur.order_id);
    };
    if (!price_ok(in.price)) return rej(RejectReason::InvalidPrice);
    if (!qty_ok(in.qty)) return rej(RejectReason::InvalidQty);
    if (in.new_cl_ord_id != in.orig_cl_ord_id && index_.count({in.participant, in.new_cl_ord_id}))
      return rej(RejectReason::DuplicateClOrdId);
    if (in.price == cur.price && in.qty == cur.leaves) return rej(RejectReason::NoChange);

    if (in.price == cur.price && in.qty < cur.leaves) {  // keep priority
      touch(loc.side, loc.price);
      loc.it->leaves = in.qty;
      loc.it->cl_ord_id = in.new_cl_ord_id;
      Ord o = *loc.it;
      index_.erase(it);
      index_[{o.participant, o.cl_ord_id}] = loc;
      er(o, ExecType::Replaced);
      emit_deltas();
      return;
    }
    // loses priority: re-enter as a fresh GTC limit under the same order_id
    const bool is_buy = cur.side == Side::Buy;
    const Qty avail = crossable(cur.side, true, in.price);
    const bool would_rest = avail < in.qty;
    if (would_rest) {
      const Q* old = find_level(loc.side, loc.price);
      const bool empties = old && old->size() == 1 && in.price != loc.price;
      if (!pool_ok(cur.side, in.price, true, empties)) return rej(RejectReason::PoolExhausted);
    }
    touch(loc.side, loc.price);
    Ord o = cur;
    index_.erase(it);
    remove(loc);
    o.cl_ord_id = in.new_cl_ord_id;
    o.price = in.price;
    o.leaves = in.qty;
    er(o, ExecType::Replaced);
    match(o, true, in.price);
    if (o.leaves > 0) rest(o);
    (void)is_buy;
    emit_deltas();
  }

  InstrumentConfig cfg_;
  std::map<Price, Q, std::greater<Price>> bids_;
  std::map<Price, Q> asks_;
  std::map<Key, Loc> index_;
  std::size_t resting_ = 0;
  std::uint64_t next_order_id_ = 1;
  std::uint64_t seq_ = 1;
  std::uint64_t ts_ = 0;
  std::vector<Event> out_;
  std::map<std::pair<Price, std::uint8_t>, Tot> touched_;
};

}  // namespace hsmatch::ref
