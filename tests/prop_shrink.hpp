#pragma once

#include <algorithm>
#include <functional>
#include <vector>

#include "prop_gen.hpp"

namespace hsmatch_test {

// Delta debugging: given a failing input sequence, repeatedly drops chunks (halves,
// quarters, ... single inputs) while `fails` stays true, until no single input
// can be removed. Ids are NOT renumbered.
inline std::vector<Input> shrink(std::vector<Input> in,
                                 const std::function<bool(const std::vector<Input>&)>& fails) {
  std::size_t chunk = in.size() > 1 ? in.size() / 2 : 1;
  for (;;) {
    bool removed = false;
    for (std::size_t start = 0; start < in.size();) {
      const std::size_t end = std::min(in.size(), start + chunk);
      std::vector<Input> cand;
      cand.reserve(in.size());
      cand.insert(cand.end(), in.begin(), in.begin() + static_cast<std::ptrdiff_t>(start));
      cand.insert(cand.end(), in.begin() + static_cast<std::ptrdiff_t>(end), in.end());
      if (!cand.empty() && fails(cand)) {
        in = std::move(cand);  // keep `start`: the next chunk slid into this position
        removed = true;
      } else {
        start += chunk;
      }
    }
    if (chunk == 1) {
      if (!removed) break;  // fixpoint: no single input can be dropped
    } else {
      chunk /= 2;
    }
  }
  return in;
}

}  // namespace hsmatch_test
