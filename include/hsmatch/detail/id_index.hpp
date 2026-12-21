#pragma once

// Open-addressing hash table (linear probing, backward-shift deletion, no
// tombstones) mapping (participant, cl_ord_id) -> Order*. Sized at construction
// to at least 2x max_orders slots. Iteration order is not exposed.

#include <cstdint>
#include <vector>

#include "hsmatch/detail/order_pool.hpp"

namespace hsmatch::detail {

struct DefaultKeyHash {
  std::uint64_t operator()(std::uint32_t participant, std::uint64_t cl_ord_id) const noexcept {
    std::uint64_t x = cl_ord_id ^ (static_cast<std::uint64_t>(participant) * 0x9E3779B97F4A7C15ull);
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return x;
  }
};

template <class Hash = DefaultKeyHash>
class IdIndexT {
 public:
  explicit IdIndexT(std::uint32_t max_orders) {
    std::uint64_t n = 8;
    while (n < 2ull * max_orders) n <<= 1;
    slots_.assign(n, Slot{});
    mask_ = n - 1;
  }

  // False if the key is already present or the table has no free slot.
  bool insert(std::uint32_t participant, std::uint64_t cl, Order* o) noexcept {
    if (used_ >= slots_.size() - 1) return false;  // keep one empty slot so probes terminate
    std::uint64_t i = Hash{}(participant, cl) & mask_;
    while (slots_[i].order) {
      if (slots_[i].participant == participant && slots_[i].cl == cl) return false;
      i = (i + 1) & mask_;
    }
    slots_[i] = Slot{cl, participant, o};
    ++used_;
    return true;
  }

  Order* find(std::uint32_t participant, std::uint64_t cl) const noexcept {
    std::uint64_t i = Hash{}(participant, cl) & mask_;
    while (slots_[i].order) {
      if (slots_[i].participant == participant && slots_[i].cl == cl) return slots_[i].order;
      i = (i + 1) & mask_;
    }
    return nullptr;
  }

  bool erase(std::uint32_t participant, std::uint64_t cl) noexcept {
    std::uint64_t i = Hash{}(participant, cl) & mask_;
    while (slots_[i].order) {
      if (slots_[i].participant == participant && slots_[i].cl == cl) break;
      i = (i + 1) & mask_;
    }
    if (!slots_[i].order) return false;
    // backward-shift deletion
    std::uint64_t hole = i;
    std::uint64_t j = i;
    for (;;) {
      j = (j + 1) & mask_;
      if (!slots_[j].order) break;
      const std::uint64_t home = Hash{}(slots_[j].participant, slots_[j].cl) & mask_;
      // can slot j move into the hole? only if its home is not cyclically in (hole, j]
      const bool in_range = hole <= j ? (home > hole && home <= j) : (home > hole || home <= j);
      if (!in_range) {
        slots_[hole] = slots_[j];
        hole = j;
      }
    }
    slots_[hole] = Slot{};
    --used_;
    return true;
  }

 private:
  struct Slot {
    std::uint64_t cl = 0;
    std::uint32_t participant = 0;
    Order* order = nullptr;  // nullptr = empty
  };
  std::vector<Slot> slots_;
  std::uint64_t mask_ = 0;
  std::uint64_t used_ = 0;
};

using IdIndex = IdIndexT<>;

}  // namespace hsmatch::detail
