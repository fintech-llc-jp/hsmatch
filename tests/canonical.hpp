#pragma once

// Canonical byte serialization of events (explicit little-endian, field by
// field, so padding and host byte order never leak) and a 64-bit FNV-1a hash.

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

#include "hsmatch/events.hpp"

namespace hsmatch_test {

using Bytes = std::vector<std::byte>;

template <class T>
void put(Bytes& b, T v) {
  using U = std::make_unsigned_t<T>;
  U u = static_cast<U>(v);
  for (std::size_t i = 0; i < sizeof(T); ++i) {
    b.push_back(static_cast<std::byte>(u & 0xFF));
    u = static_cast<U>(u >> 8);
  }
}

inline void append_le(Bytes& b, const hsmatch::Event& ev) {
  using namespace hsmatch;
  if (const auto* e = std::get_if<ExecutionReport>(&ev)) {
    put<std::uint8_t>(b, 1);
    put(b, e->event_seq); put(b, e->participant); put(b, e->cl_ord_id); put(b, e->order_id);
    put(b, static_cast<std::uint8_t>(e->exec_type)); put(b, static_cast<std::uint8_t>(e->reject));
    put(b, static_cast<std::uint8_t>(e->side));
    put(b, e->price); put(b, e->leaves_qty); put(b, e->last_qty); put(b, e->last_price); put(b, e->cum_qty);
    put(b, e->ts_ns);
  } else if (const auto* t = std::get_if<Trade>(&ev)) {
    put<std::uint8_t>(b, 2);
    put(b, t->event_seq); put(b, t->price); put(b, t->qty); put(b, t->maker_order_id); put(b, t->taker_order_id);
    put(b, static_cast<std::uint8_t>(t->taker_side)); put(b, t->ts_ns);
  } else {
    const auto& d = std::get<BookDelta>(ev);
    put<std::uint8_t>(b, 3);
    put(b, d.event_seq); put(b, static_cast<std::uint8_t>(d.side)); put(b, d.price); put(b, d.qty);
    put(b, d.order_count); put(b, d.ts_ns);
  }
}

inline std::uint64_t fnv1a64(std::span<const std::byte> data) {
  std::uint64_t h = 0xcbf29ce484222325ull;
  for (std::byte x : data) {
    h ^= static_cast<std::uint64_t>(x);
    h *= 0x100000001b3ull;
  }
  return h;
}

}  // namespace hsmatch_test
