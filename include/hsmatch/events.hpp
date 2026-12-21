#pragma once

#include <concepts>
#include <cstdint>
#include <variant>
#include <vector>

#include "hsmatch/types.hpp"

namespace hsmatch {

struct ExecutionReport {
  std::uint64_t event_seq = 0;
  std::uint32_t participant = 0;
  std::uint64_t cl_ord_id = 0;
  std::uint64_t order_id = 0;
  ExecType exec_type = ExecType::New;
  RejectReason reject = RejectReason::None;
  Side side = Side::Buy;
  Price price = 0;
  Qty leaves_qty = 0;
  Qty last_qty = 0;
  Price last_price = 0;
  Qty cum_qty = 0;
  std::uint64_t ts_ns = 0;
  friend bool operator==(const ExecutionReport&, const ExecutionReport&) = default;
};

struct Trade {
  std::uint64_t event_seq = 0;
  Price price = 0;
  Qty qty = 0;
  std::uint64_t maker_order_id = 0;
  std::uint64_t taker_order_id = 0;
  Side taker_side = Side::Buy;
  std::uint64_t ts_ns = 0;
  friend bool operator==(const Trade&, const Trade&) = default;
};

// qty / order_count are the level's totals AFTER the change; qty == 0 means the
// level was removed.
struct BookDelta {
  std::uint64_t event_seq = 0;
  Side side = Side::Buy;
  Price price = 0;
  Qty qty = 0;
  std::uint32_t order_count = 0;
  std::uint64_t ts_ns = 0;
  friend bool operator==(const BookDelta&, const BookDelta&) = default;
};

using Event = std::variant<ExecutionReport, Trade, BookDelta>;

struct BookLevel {
  Price price = 0;
  Qty qty = 0;
  std::uint32_t orders = 0;
  friend bool operator==(const BookLevel&, const BookLevel&) = default;
};

// bids: best (highest) first; asks: best (lowest) first.
struct BookSnapshot {
  std::uint64_t event_seq = 0;
  std::vector<BookLevel> bids;
  std::vector<BookLevel> asks;
  friend bool operator==(const BookSnapshot&, const BookSnapshot&) = default;
};

template <class S>
concept EventSink = requires(S& s, const ExecutionReport& e, const Trade& t, const BookDelta& d) {
  s(e);
  s(t);
  s(d);
};

}  // namespace hsmatch
