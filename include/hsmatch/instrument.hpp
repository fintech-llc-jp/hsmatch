#pragma once

#include <cstdint>
#include <limits>

#include "hsmatch/types.hpp"

namespace hsmatch {

// Per-instrument limits. Prices and quantities cross the engine boundary as
// integers in ticks and lots (no scaling inside the engine).
struct InstrumentConfig {
  Price min_price = 1;
  Price max_price = 1;
  Qty lot_size = 1;
  Qty max_qty = 1;  // per order; bounds level/side sums so int64 cannot overflow
  std::uint32_t max_orders = 1;
  std::uint32_t max_levels = 1;

  constexpr bool valid() const noexcept {
    if (min_price < 1 || min_price > max_price) return false;
    if (lot_size < 1 || max_qty < lot_size) return false;
    if (max_orders < 1 || max_levels < 1) return false;
    // max_qty * max_orders must stay <= INT64_MAX / 2
    return max_qty <= (std::numeric_limits<std::int64_t>::max() / 2) / static_cast<Qty>(max_orders);
  }
};

}  // namespace hsmatch
