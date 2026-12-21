#pragma once

#include <cstdint>
#include <vector>

#include "hsmatch/types.hpp"

namespace hsmatch::detail {

struct Order {
  std::uint64_t order_id = 0;
  std::uint64_t cl_ord_id = 0;
  std::uint32_t participant = 0;
  Side side = Side::Buy;
  Price price = 0;
  Qty leaves = 0;
  Qty cum = 0;
  Order* prev = nullptr;  // intrusive FIFO within a price level
  Order* next = nullptr;
};

// Fixed-capacity pool; all storage is allocated in the constructor.
class OrderPool {
 public:
  explicit OrderPool(std::uint32_t capacity) : slots_(capacity), free_(capacity) {
    for (std::uint32_t i = 0; i < capacity; ++i) free_[i] = capacity - 1 - i;  // pop from back: slot 0 first
    free_count_ = capacity;
  }

  Order* alloc() noexcept {
    if (free_count_ == 0) return nullptr;
    Order* o = &slots_[free_[--free_count_]];
    *o = Order{};
    return o;
  }
  void free(Order* o) noexcept { free_[free_count_++] = static_cast<std::uint32_t>(o - slots_.data()); }

  std::uint32_t capacity() const noexcept { return static_cast<std::uint32_t>(slots_.size()); }
  std::uint32_t in_use() const noexcept { return capacity() - free_count_; }

 private:
  std::vector<Order> slots_;
  std::vector<std::uint32_t> free_;
  std::uint32_t free_count_ = 0;
};

}  // namespace hsmatch::detail
