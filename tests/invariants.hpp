#pragma once

// Replays the event stream of an engine into shadow state and checks it against
// the engine's own snapshot after every input.

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "hsmatch/events.hpp"

namespace hsmatch_test {

using namespace hsmatch;

class InvariantChecker {
 public:
  // Call once per input with the events it produced. Returns false and sets
  // `why` on the first violation.
  template <class E>
  bool check(const E& engine, const std::vector<Event>& evs, std::string& why) {
    for (const Event& ev : evs) {
      const std::uint64_t seq = std::visit([](const auto& x) { return x.event_seq; }, ev);
      if (seq != next_seq_) return fail(why, "event_seq not contiguous");
      ++next_seq_;
      if (const auto* e = std::get_if<ExecutionReport>(&ev)) {
        if (e->leaves_qty < 0 || e->cum_qty < 0 || e->last_qty < 0) return fail(why, "negative qty in report");
        apply(*e);
      } else if (const auto* d = std::get_if<BookDelta>(&ev)) {
        if (d->qty < 0) return fail(why, "negative delta qty");
        const auto key = std::make_pair(d->side, d->price);
        if (d->qty == 0) deltas_.erase(key); else deltas_[key] = {d->qty, d->order_count};
      }
    }
    if (engine.next_event_seq() != next_seq_) return fail(why, "next_event_seq mismatch");

    const BookSnapshot snap = engine.snapshot(100000);
    if (snap.event_seq != next_seq_ - 1) return fail(why, "snapshot event_seq mismatch");
    std::map<std::pair<Side, Price>, std::pair<Qty, std::uint32_t>> from_snap;
    for (const BookLevel& l : snap.bids) from_snap[{Side::Buy, l.price}] = {l.qty, l.orders};
    for (const BookLevel& l : snap.asks) from_snap[{Side::Sell, l.price}] = {l.qty, l.orders};
    for (const auto& [k, v] : from_snap)
      if (v.first <= 0 || v.second == 0) return fail(why, "empty or negative level in snapshot");
    if (!snap.bids.empty() && !snap.asks.empty() && snap.bids.front().price >= snap.asks.front().price)
      return fail(why, "book is crossed");

    std::map<std::pair<Side, Price>, std::pair<Qty, std::uint32_t>> from_orders;
    for (const auto& [id, o] : orders_) {
      auto& t = from_orders[{o.side, o.price}];
      t.first += o.leaves;
      ++t.second;
    }
    if (from_orders != from_snap) return fail(why, "snapshot differs from the book implied by execution reports");
    if (deltas_ != from_snap) return fail(why, "snapshot differs from the book implied by book deltas");
    return true;
  }

 private:
  struct Rest {
    Side side;
    Price price;
    Qty leaves;
  };
  static bool fail(std::string& why, const char* m) {
    why = m;
    return false;
  }
  void apply(const ExecutionReport& e) {
    switch (e.exec_type) {
      case ExecType::New:
        orders_[e.order_id] = {e.side, e.price, e.leaves_qty};
        break;
      case ExecType::Trade:
        if (e.leaves_qty == 0) orders_.erase(e.order_id); else orders_[e.order_id].leaves = e.leaves_qty;
        break;
      case ExecType::Cancelled:
        orders_.erase(e.order_id);
        break;
      case ExecType::Replaced:
        orders_[e.order_id] = {e.side, e.price, e.leaves_qty};
        break;
      case ExecType::Rejected:
        break;
    }
  }

  std::uint64_t next_seq_ = 1;
  std::map<std::uint64_t, Rest> orders_;
  std::map<std::pair<Side, Price>, std::pair<Qty, std::uint32_t>> deltas_;
};

}  // namespace hsmatch_test
