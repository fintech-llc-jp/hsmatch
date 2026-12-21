#pragma once

#include <cstdint>
#include <variant>
#include <vector>

#include "hsmatch/types.hpp"
#include "prng.hpp"

namespace hsmatch_test {

using hsmatch::CancelOrder;
using hsmatch::NewOrder;
using hsmatch::ReplaceOrder;
using Input = std::variant<NewOrder, CancelOrder, ReplaceOrder>;

struct GenConfig {
  hsmatch::Price band_lo = 95;   // dense crossing: a narrow band
  hsmatch::Price band_hi = 105;
  std::uint32_t participants = 3;
  std::uint64_t id_space = 24;   // small so ids collide, repeat and go stale
  hsmatch::Qty max_qty = 20;
};

// The instrument the generator targets: min/max just outside the band so
// out-of-band prices occur, small lot_size 1, small pools so exhaustion occurs.
inline hsmatch::InstrumentConfig gen_instrument() {
  return hsmatch::InstrumentConfig{90, 110, 1, 50, 8, 6};
}

inline std::vector<Input> generate(std::uint64_t seed, std::size_t n, const GenConfig& g = {}) {
  using namespace hsmatch;
  Prng r(seed);
  std::vector<Input> v;
  v.reserve(n);
  auto part = [&] { return static_cast<std::uint32_t>(r.below(g.participants)); };
  auto id = [&] { return r.below(g.id_space) + 1; };
  auto price = [&] {
    if (r.below(40) == 0) return static_cast<Price>(r.below(30)) + 80;  // sometimes out of the instrument band
    return g.band_lo + static_cast<Price>(r.below(static_cast<std::uint64_t>(g.band_hi - g.band_lo + 1)));
  };
  auto qty = [&] {
    if (r.below(60) == 0) return static_cast<Qty>(r.below(3)) - 1 + (r.below(2) ? 51 : 0);  // 0, -1, 1, 51, 50, 52
    return static_cast<Qty>(r.below(static_cast<std::uint64_t>(g.max_qty))) + 1;
  };
  for (std::size_t i = 0; i < n; ++i) {
    const std::uint64_t ts = i + 1;
    const std::uint64_t k = r.below(100);
    if (k < 55) {
      NewOrder o;
      o.participant = part();
      o.cl_ord_id = id();
      o.side = r.below(2) ? Side::Buy : Side::Sell;
      const std::uint64_t t = r.below(10);
      o.type = t < 2 ? OrdType::Market : OrdType::Limit;
      o.tif = t < 2 ? static_cast<Tif>(1 + r.below(3)) : (t < 5 ? Tif::Ioc : (t < 7 ? Tif::Fok : Tif::Gtc));
      o.price = o.type == OrdType::Market ? (r.below(30) == 0 ? 100 : 0) : price();
      o.qty = qty();
      o.ts_ns = ts;
      v.push_back(o);
    } else if (k < 75) {
      v.push_back(CancelOrder{part(), id(), ts});
    } else {
      ReplaceOrder o;
      o.participant = part();
      o.orig_cl_ord_id = id();
      o.new_cl_ord_id = r.below(4) == 0 ? o.orig_cl_ord_id : id();
      o.price = price();
      o.qty = qty();
      o.ts_ns = ts;
      v.push_back(o);
    }
  }
  return v;
}

}  // namespace hsmatch_test
