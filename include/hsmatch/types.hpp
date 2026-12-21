#pragma once

// Domain types shared by the engine, the reference engine, the codec and the
// adapter. Prices are int64 ticks, quantities int64 lots; nothing here is
// floating point.

#include <cstdint>

namespace hsmatch {

using Price = std::int64_t;
using Qty = std::int64_t;

enum class Side : std::uint8_t { Buy = 1, Sell = 2 };
enum class OrdType : std::uint8_t { Limit = 1, Market = 2 };
enum class Tif : std::uint8_t { Gtc = 1, Ioc = 2, Fok = 3 };
enum class ExecType : std::uint8_t { New = 1, Trade = 2, Cancelled = 3, Replaced = 4, Rejected = 5 };
enum class RejectReason : std::uint8_t {
  None = 0,
  InvalidPrice = 1,
  InvalidQty = 2,
  DuplicateClOrdId = 3,
  UnknownOrder = 4,
  NoChange = 5,
  PoolExhausted = 6,
};

// ---- inputs ---------------------------------------------------------------

struct NewOrder {
  std::uint32_t participant = 0;
  std::uint64_t cl_ord_id = 0;
  Side side = Side::Buy;
  OrdType type = OrdType::Limit;
  Tif tif = Tif::Gtc;
  Price price = 0;  // Limit only; must be 0 for Market
  Qty qty = 0;
  std::uint64_t ts_ns = 0;
  friend bool operator==(const NewOrder&, const NewOrder&) = default;
};

struct CancelOrder {
  std::uint32_t participant = 0;
  std::uint64_t cl_ord_id = 0;
  std::uint64_t ts_ns = 0;
  friend bool operator==(const CancelOrder&, const CancelOrder&) = default;
};

// qty = the new REMAINING (leaves) quantity.
struct ReplaceOrder {
  std::uint32_t participant = 0;
  std::uint64_t orig_cl_ord_id = 0;
  std::uint64_t new_cl_ord_id = 0;
  Price price = 0;
  Qty qty = 0;
  std::uint64_t ts_ns = 0;
  friend bool operator==(const ReplaceOrder&, const ReplaceOrder&) = default;
};

}  // namespace hsmatch
