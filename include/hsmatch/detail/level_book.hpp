#pragma once

// One side of the book: price levels in a contiguous array sorted WORST -> BEST
// (best at the back), found by binary search, bounded by max_levels. Storage is
// allocated at construction; nothing allocates afterwards. Orders form an
// intrusive FIFO per level. Level pointers are invalidated by push_back/unlink.

#include <cstdint>
#include <memory>

#include "hsmatch/detail/order_pool.hpp"

namespace hsmatch::detail {

struct Level {
  Price price = 0;
  Qty qty = 0;
  std::uint32_t count = 0;
  Order* head = nullptr;
  Order* tail = nullptr;
};

class LevelBook {
 public:
  LevelBook(Side side, std::uint32_t max_levels)
      : side_(side), max_(max_levels), levels_(new Level[max_levels]) {}

  bool empty() const noexcept { return n_ == 0; }
  std::uint32_t size() const noexcept { return n_; }
  const Level* best() const noexcept { return n_ == 0 ? nullptr : &levels_[n_ - 1]; }
  // rank 0 = best.
  const Level& rank(std::uint32_t i) const noexcept { return levels_[n_ - 1 - i]; }
  const Level* find(Price p) const noexcept {
    const std::uint32_t i = lower(p);
    return (i < n_ && levels_[i].price == p) ? &levels_[i] : nullptr;
  }

  // Appends to the FIFO of o->price, creating the level if needed. Returns false
  // (and changes nothing) if a new level is needed and none is free.
  bool push_back(Order* o) {
    std::uint32_t i = lower(o->price);
    if (i >= n_ || levels_[i].price != o->price) {
      if (n_ >= max_) return false;
      for (std::uint32_t j = n_; j > i; --j) levels_[j] = levels_[j - 1];
      levels_[i] = Level{o->price, 0, 0, nullptr, nullptr};
      ++n_;
    }
    Level& l = levels_[i];
    o->prev = l.tail;
    o->next = nullptr;
    if (l.tail) l.tail->next = o; else l.head = o;
    l.tail = o;
    l.qty += o->leaves;
    ++l.count;
    return true;
  }

  // Removes o from its level (erasing the level if it becomes empty).
  void unlink(Order* o) {
    const std::uint32_t i = lower(o->price);
    Level& l = levels_[i];
    if (o->prev) o->prev->next = o->next; else l.head = o->next;
    if (o->next) o->next->prev = o->prev; else l.tail = o->prev;
    l.qty -= o->leaves;
    --l.count;
    o->prev = o->next = nullptr;
    if (l.count == 0) {
      const std::uint32_t last = n_ - 1;
      for (std::uint32_t j = i; j < last; ++j) levels_[j] = levels_[j + 1];
      n_ = last;
    }
  }

  void fill(Order* o, Qty by) {
    levels_[lower(o->price)].qty -= by;
    o->leaves -= by;
    o->cum += by;
  }
  void shrink(Order* o, Qty new_leaves) {
    levels_[lower(o->price)].qty -= o->leaves - new_leaves;
    o->leaves = new_leaves;
  }

 private:
  // Index of the first level that is not "worse" than p (levels are sorted worst -> best).
  std::uint32_t lower(Price p) const noexcept {
    std::uint32_t lo = 0, hi = n_;
    while (lo < hi) {
      const std::uint32_t mid = lo + (hi - lo) / 2;
      const bool worse = side_ == Side::Buy ? levels_[mid].price < p : levels_[mid].price > p;
      if (worse) lo = mid + 1; else hi = mid;
    }
    return lo;
  }

  Side side_;
  std::uint32_t max_;
  std::uint32_t n_ = 0;
  std::unique_ptr<Level[]> levels_;
};

}  // namespace hsmatch::detail
