#pragma once

// One side of the book: price levels in a contiguous array sorted WORST -> BEST
// (best at the back), found by binary search, bounded by max_levels. Storage is
// reserved at construction; nothing allocates afterwards. Orders form an
// intrusive FIFO per level. Level pointers are invalidated by push_back/unlink.

#include <algorithm>
#include <cstdint>
#include <vector>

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
  LevelBook(Side side, std::uint32_t max_levels) : side_(side), max_(max_levels) {
    levels_.reserve(max_levels);
  }

  bool empty() const noexcept { return levels_.empty(); }
  std::uint32_t size() const noexcept { return static_cast<std::uint32_t>(levels_.size()); }
  const Level* best() const noexcept { return levels_.empty() ? nullptr : &levels_.back(); }
  // rank 0 = best.
  const Level& rank(std::uint32_t i) const noexcept { return levels_[levels_.size() - 1 - i]; }
  const Level* find(Price p) const noexcept {
    auto it = lower(p);
    return (it != levels_.end() && it->price == p) ? &*it : nullptr;
  }

  // Appends to the FIFO of o->price, creating the level if needed. Returns false
  // (and changes nothing) if a new level is needed and none is free.
  bool push_back(Order* o) {
    auto it = lower(o->price);
    if (it == levels_.end() || it->price != o->price) {
      if (levels_.size() >= max_) return false;
      it = levels_.insert(it, Level{o->price, 0, 0, nullptr, nullptr});  // capacity reserved: no allocation
    }
    o->prev = it->tail;
    o->next = nullptr;
    if (it->tail) it->tail->next = o; else it->head = o;
    it->tail = o;
    it->qty += o->leaves;
    ++it->count;
    return true;
  }

  // Removes o from its level (erasing the level if it becomes empty).
  void unlink(Order* o) {
    auto it = lower(o->price);
    if (o->prev) o->prev->next = o->next; else it->head = o->next;
    if (o->next) o->next->prev = o->prev; else it->tail = o->prev;
    it->qty -= o->leaves;
    --it->count;
    o->prev = o->next = nullptr;
    if (it->count == 0) levels_.erase(it);
  }

  void fill(Order* o, Qty by) {
    level_of(o).qty -= by;
    o->leaves -= by;
    o->cum += by;
  }
  void shrink(Order* o, Qty new_leaves) {
    level_of(o).qty -= o->leaves - new_leaves;
    o->leaves = new_leaves;
  }

 private:
  // Position of the first level that is not "worse" than p.
  std::vector<Level>::const_iterator lower(Price p) const noexcept {
    return std::lower_bound(levels_.begin(), levels_.end(), p, [this](const Level& l, Price v) {
      return side_ == Side::Buy ? l.price < v : l.price > v;
    });
  }
  std::vector<Level>::iterator lower(Price p) noexcept {
    return std::lower_bound(levels_.begin(), levels_.end(), p, [this](const Level& l, Price v) {
      return side_ == Side::Buy ? l.price < v : l.price > v;
    });
  }
  Level& level_of(const Order* o) noexcept { return *lower(o->price); }

  Side side_;
  std::uint32_t max_;
  std::vector<Level> levels_;
};

}  // namespace hsmatch::detail
