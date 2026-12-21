#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "hsmatch/detail/id_index.hpp"
#include "hsmatch/detail/level_book.hpp"
#include "hsmatch/detail/order_pool.hpp"
#include "hsmatch_test.hpp"
#include "no_alloc.hpp"

using namespace hsmatch;
using namespace hsmatch::detail;
using hsmatch_test::AllocCounter;

namespace {
Order* mk(OrderPool& pool, Side s, Price p, Qty q, std::uint64_t id = 0) {
  Order* o = pool.alloc();
  if (!o) return nullptr;
  o->order_id = id;
  o->side = s;
  o->price = p;
  o->leaves = q;
  return o;
}
struct ConstHash {
  std::uint64_t operator()(std::uint32_t, std::uint64_t) const { return 7; }
};
}  // namespace

HSMATCH_TEST(pool_alloc_until_exhausted_then_reuse) {
  OrderPool pool(3);
  Order* a = pool.alloc();
  Order* b = pool.alloc();
  Order* c = pool.alloc();
  HSMATCH_CHECK(a && b && c);
  HSMATCH_CHECK(a != b && b != c && a != c);
  HSMATCH_CHECK(pool.alloc() == nullptr);
  HSMATCH_CHECK_EQ(pool.in_use(), 3u);
  pool.free(b);
  HSMATCH_CHECK_EQ(pool.in_use(), 2u);
  Order* d = pool.alloc();
  HSMATCH_CHECK(d != nullptr);
  HSMATCH_CHECK(pool.alloc() == nullptr);
  // a freshly allocated order is reset
  d->leaves = 5;
  pool.free(d);
  Order* e = pool.alloc();
  HSMATCH_CHECK(e != nullptr);
  HSMATCH_CHECK_EQ(e->leaves, 0);
  HSMATCH_CHECK(e->prev == nullptr && e->next == nullptr);
}

HSMATCH_TEST(level_fifo_within_price_and_unlink_positions) {
  OrderPool pool(16);
  LevelBook bids(Side::Buy, 8);
  Order* a = mk(pool, Side::Buy, 100, 1);
  Order* b = mk(pool, Side::Buy, 100, 2);
  Order* c = mk(pool, Side::Buy, 100, 4);
  Order* d = mk(pool, Side::Buy, 100, 8);
  for (Order* o : {a, b, c, d}) HSMATCH_CHECK(bids.push_back(o));
  const Level* l = bids.best();
  HSMATCH_CHECK(l && l->price == 100 && l->qty == 15 && l->count == 4);
  HSMATCH_CHECK(l->head == a && l->tail == d);
  HSMATCH_CHECK(a->next == b && b->next == c && c->next == d && d->prev == c);
  bids.unlink(b);  // middle
  l = bids.best();
  HSMATCH_CHECK(l->qty == 13 && l->count == 3 && a->next == c && c->prev == a);
  bids.unlink(a);  // head
  l = bids.best();
  HSMATCH_CHECK(l->head == c && c->prev == nullptr && l->qty == 12);
  bids.unlink(d);  // tail
  l = bids.best();
  HSMATCH_CHECK(l->head == c && l->tail == c && l->qty == 4 && l->count == 1);
  bids.unlink(c);  // last: the level disappears
  HSMATCH_CHECK(bids.empty() && bids.best() == nullptr);
}

HSMATCH_TEST(level_fill_and_shrink_update_totals) {
  OrderPool pool(4);
  LevelBook asks(Side::Sell, 4);
  Order* a = mk(pool, Side::Sell, 50, 10);
  asks.push_back(a);
  asks.fill(a, 3);
  HSMATCH_CHECK_EQ(a->leaves, 7);
  HSMATCH_CHECK_EQ(a->cum, 3);
  HSMATCH_CHECK_EQ(asks.best()->qty, 7);
  asks.shrink(a, 2);
  HSMATCH_CHECK_EQ(a->leaves, 2);
  HSMATCH_CHECK_EQ(asks.best()->qty, 2);
  asks.unlink(a);
  HSMATCH_CHECK(asks.empty());
}

HSMATCH_TEST(level_best_and_rank_order_both_sides_incl_far_prices) {
  OrderPool pool(16);
  LevelBook bids(Side::Buy, 8), asks(Side::Sell, 8);
  for (Price p : {500, 1, 1000, 499, 501}) {
    HSMATCH_CHECK(bids.push_back(mk(pool, Side::Buy, p, 1)));
    HSMATCH_CHECK(asks.push_back(mk(pool, Side::Sell, p, 1)));
  }
  HSMATCH_CHECK_EQ(bids.size(), 5u);
  const Price want_bids[] = {1000, 501, 500, 499, 1};
  const Price want_asks[] = {1, 499, 500, 501, 1000};
  for (std::uint32_t i = 0; i < 5; ++i) {
    HSMATCH_CHECK_EQ(bids.rank(i).price, want_bids[i]);
    HSMATCH_CHECK_EQ(asks.rank(i).price, want_asks[i]);
  }
  HSMATCH_CHECK_EQ(bids.best()->price, 1000);
  HSMATCH_CHECK_EQ(asks.best()->price, 1);
  HSMATCH_CHECK(bids.find(499) != nullptr && bids.find(498) == nullptr);
  HSMATCH_CHECK(asks.find(1000) != nullptr && asks.find(999) == nullptr);
}

HSMATCH_TEST(level_slot_exhaustion_is_reported_and_changes_nothing) {
  OrderPool pool(8);
  LevelBook b(Side::Buy, 2);
  HSMATCH_CHECK(b.push_back(mk(pool, Side::Buy, 10, 1)));
  HSMATCH_CHECK(b.push_back(mk(pool, Side::Buy, 11, 1)));
  Order* x = mk(pool, Side::Buy, 12, 1);
  HSMATCH_CHECK(!b.push_back(x));
  HSMATCH_CHECK_EQ(b.size(), 2u);
  HSMATCH_CHECK(b.find(12) == nullptr);
  HSMATCH_CHECK(b.push_back(mk(pool, Side::Buy, 11, 5)));  // existing level needs no slot
  HSMATCH_CHECK_EQ(b.find(11)->qty, 6);
}

HSMATCH_TEST(id_index_matches_map_oracle_with_forced_collisions) {
  constexpr std::uint32_t N = 512;
  OrderPool pool(N);
  IdIndexT<ConstHash> idx(N);  // every key collides
  std::map<std::pair<std::uint32_t, std::uint64_t>, Order*> oracle;
  std::uint64_t rng = 12345;
  auto next = [&] { return rng = rng * 6364136223846793005ull + 1442695040888963407ull; };
  for (int step = 0; step < 20000; ++step) {
    const std::uint32_t p = static_cast<std::uint32_t>(next() >> 60) % 3;
    const std::uint64_t id = (next() >> 50) % 40;
    const auto key = std::make_pair(p, id);
    const bool present = oracle.count(key) != 0;
    switch ((next() >> 40) % 3) {
      case 0: {  // insert
        Order* o = oracle.size() < N ? pool.alloc() : nullptr;
        if (!o) break;
        const bool ok = idx.insert(p, id, o);
        HSMATCH_CHECK_EQ(ok, !present);
        if (ok) oracle[key] = o; else pool.free(o);
        break;
      }
      case 1: {  // erase
        const bool ok = idx.erase(p, id);
        HSMATCH_CHECK_EQ(ok, present);
        if (present) { pool.free(oracle[key]); oracle.erase(key); }
        break;
      }
      default:
        HSMATCH_CHECK(idx.find(p, id) == (present ? oracle[key] : nullptr));
    }
  }
  for (const auto& [k, o] : oracle) HSMATCH_CHECK(idx.find(k.first, k.second) == o);
}

HSMATCH_TEST(id_index_full_table_still_finds_and_erases) {
  OrderPool pool(16);
  IdIndexT<ConstHash> idx(16);
  std::vector<Order*> os;
  for (std::uint64_t i = 0; i < 16; ++i) {
    os.push_back(pool.alloc());
    HSMATCH_CHECK(idx.insert(1, i, os.back()));
  }
  for (std::uint64_t i = 0; i < 16; ++i) HSMATCH_CHECK(idx.find(1, i) == os[i]);
  for (std::uint64_t i = 0; i < 16; i += 2) HSMATCH_CHECK(idx.erase(1, i));
  for (std::uint64_t i = 0; i < 16; ++i)
    HSMATCH_CHECK((idx.find(1, i) != nullptr) == (i % 2 == 1));
}

HSMATCH_TEST(no_allocation_after_construction) {
  if (!AllocCounter::available()) return;  // TSan build: operator new cannot be counted
  OrderPool pool(64);
  LevelBook bids(Side::Buy, 32), asks(Side::Sell, 32);
  IdIndex idx(64);
  const std::uint64_t before = AllocCounter::count();
  std::vector<Order*> live;  // reserved outside the measured region below
  live.reserve(64);
  const std::uint64_t after_reserve = AllocCounter::count();
  for (int round = 0; round < 50; ++round) {
    for (std::uint64_t i = 0; i < 20; ++i) {
      Order* o = pool.alloc();
      o->side = i % 2 ? Side::Buy : Side::Sell;
      o->price = 100 + static_cast<Price>(i * 7 % 13);
      o->leaves = 1;
      o->cl_ord_id = i;
      o->participant = 1;
      (o->side == Side::Buy ? bids : asks).push_back(o);
      idx.insert(1, i, o);
      live.push_back(o);
    }
    for (Order* o : live) {
      (o->side == Side::Buy ? bids : asks).unlink(o);
      idx.erase(1, o->cl_ord_id);
      pool.free(o);
    }
    live.clear();
  }
  HSMATCH_CHECK_EQ(AllocCounter::count(), after_reserve);
  (void)before;
}

HSMATCH_TEST_MAIN()
