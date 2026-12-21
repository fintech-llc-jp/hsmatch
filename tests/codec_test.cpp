#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include "hsmatch/codec/codec.hpp"
#include "hsmatch_test.hpp"

using namespace hsmatch;
namespace c = hsmatch::codec;

namespace {
constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
constexpr std::uint64_t kU64 = std::numeric_limits<std::uint64_t>::max();
constexpr std::uint32_t kU32 = std::numeric_limits<std::uint32_t>::max();

using Buf = std::vector<std::byte>;

template <class T>
Buf enc(const T& v) {
  Buf b(65536);
  const std::size_t n = c::encode(v, b.data(), b.size());
  b.resize(n);
  return b;
}
std::span<const std::byte> sp(const Buf& b) { return {b.data(), b.size()}; }

NewOrder extreme_new() { return NewOrder{kU32, kU64, Side::Sell, OrdType::Market, Tif::Fok, kMin, kMax, kU64}; }
ReplaceOrder extreme_replace() { return ReplaceOrder{kU32, kU64, 0, kMax, kMin, kU64}; }
CancelOrder extreme_cancel() { return CancelOrder{kU32, kU64, kU64}; }
ExecutionReport extreme_er() {
  return ExecutionReport{kU64, kU32, kU64, kU64 - 1, ExecType::Rejected, RejectReason::PoolExhausted, Side::Sell,
                         kMin, kMax, kMin, kMax, kMin, kU64};
}
Trade extreme_trade() { return Trade{kU64, kMax, kMin, 1, kU64, Side::Sell, kU64}; }
BookDelta extreme_delta() { return BookDelta{kU64, Side::Sell, kMin, kMax, kU32, kU64}; }
}  // namespace

HSMATCH_TEST(round_trip_every_message_type_with_extreme_values) {
  { auto b = enc(extreme_new()); auto d = c::decode_new_order(sp(b)); HSMATCH_CHECK(d && *d == extreme_new()); }
  { auto b = enc(extreme_replace()); auto d = c::decode_replace_order(sp(b)); HSMATCH_CHECK(d && *d == extreme_replace()); }
  { auto b = enc(extreme_cancel()); auto d = c::decode_cancel_order(sp(b)); HSMATCH_CHECK(d && *d == extreme_cancel()); }
  { auto b = enc(extreme_er()); auto d = c::decode_execution_report(sp(b)); HSMATCH_CHECK(d && *d == extreme_er()); }
  { auto b = enc(extreme_trade()); auto d = c::decode_trade(sp(b)); HSMATCH_CHECK(d && *d == extreme_trade()); }
  { auto b = enc(extreme_delta()); auto d = c::decode_book_delta(sp(b)); HSMATCH_CHECK(d && *d == extreme_delta()); }
  { auto b = enc(c::Heartbeat{kU64}); auto d = c::decode_heartbeat(sp(b)); HSMATCH_CHECK(d && d->ts_ns == kU64); }
}

HSMATCH_TEST(snapshot_round_trip_empty_small_and_large) {
  for (std::size_t n : {std::size_t{0}, std::size_t{3}, std::size_t{1000}}) {
    BookSnapshot s;
    s.event_seq = kU64;
    for (std::size_t i = 0; i < n; ++i) {
      s.bids.push_back(BookLevel{kMax - static_cast<Price>(i), kMax - static_cast<Qty>(i), static_cast<std::uint32_t>(i + 1)});
      if (i % 2 == 0) s.asks.push_back(BookLevel{static_cast<Price>(i + 1), static_cast<Qty>(i + 1), kU32});
    }
    auto b = enc(s);
    HSMATCH_CHECK(!b.empty());
    auto d = c::decode_snapshot(sp(b));
    HSMATCH_CHECK(d && *d == s);
  }
}

HSMATCH_TEST(template_ids_follow_the_schema) {
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(extreme_new()))), 1);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(extreme_replace()))), 2);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(extreme_cancel()))), 3);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(extreme_er()))), 4);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(extreme_delta()))), 5);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(extreme_trade()))), 6);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(BookSnapshot{}))), 7);
  HSMATCH_CHECK_EQ(c::peek_template_id(sp(enc(c::Heartbeat{1}))), 8);
  HSMATCH_CHECK_EQ(c::peek_template_id(std::span<const std::byte>{}), 0);
}

HSMATCH_TEST(encode_into_too_small_buffer_returns_zero_and_never_overruns) {
  BookSnapshot s;
  s.bids = {{100, 1, 1}, {99, 2, 1}};
  const Buf full = enc(s);
  for (std::size_t cap = 0; cap < full.size(); ++cap) {
    Buf b(cap + 16, std::byte{0xAA});  // 16 guard bytes after the usable region
    HSMATCH_CHECK_EQ(c::encode(s, b.data(), cap), 0u);
    for (std::size_t i = cap; i < b.size(); ++i) HSMATCH_CHECK(b[i] == std::byte{0xAA});
  }
  const Buf one = enc(extreme_new());
  for (std::size_t cap = 0; cap < one.size(); ++cap) {
    Buf b(cap + 16, std::byte{0xAA});
    HSMATCH_CHECK_EQ(c::encode(extreme_new(), b.data(), cap), 0u);
    for (std::size_t i = cap; i < b.size(); ++i) HSMATCH_CHECK(b[i] == std::byte{0xAA});
  }
}

HSMATCH_TEST(decode_rejects_truncated_wrong_type_and_bad_enum) {
  const Buf nb = enc(extreme_new());
  for (std::size_t len = 0; len < nb.size(); ++len)
    HSMATCH_CHECK(!c::decode_new_order({nb.data(), len}));
  HSMATCH_CHECK(!c::decode_cancel_order(sp(nb)));  // wrong template id
  HSMATCH_CHECK(!c::decode_trade(sp(nb)));
  BookSnapshot s;
  s.bids = {{100, 1, 1}};
  s.asks = {{101, 1, 1}, {102, 2, 1}};
  const Buf sb = enc(s);
  for (std::size_t len = 0; len < sb.size(); ++len)
    HSMATCH_CHECK(!c::decode_snapshot({sb.data(), len}));
  // corrupt the `side` byte (header 8 + participant 4 + clOrdId 8 = offset 20) to an invalid value
  Buf bad = nb;
  bad[20] = std::byte{9};
  HSMATCH_CHECK(!c::decode_new_order(sp(bad)));
  // a wrong schema id in the header is refused
  Buf wrong = nb;
  wrong[4] = std::byte{7};
  HSMATCH_CHECK(!c::decode_new_order(sp(wrong)));
}

HSMATCH_TEST(wire_bytes_are_little_endian_and_packed) {
  const NewOrder o{0x01020304u, 0x1112131415161718ull, Side::Buy, OrdType::Limit, Tif::Ioc,
                   0x0102030405060708ll, 258, 0xFFFFFFFFFFFFFFFFull};
  const Buf b = enc(o);
  const unsigned char want[] = {
      0x27, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00,  // header: blockLength 39, templateId 1, schemaId 1, version 0
      0x04, 0x03, 0x02, 0x01,                          // participant
      0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11,  // clOrdId
      0x01, 0x01, 0x02,                                // side, ordType, tif
      0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01,  // price
      0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // qty = 258
      0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,  // tsNs
  };
  HSMATCH_CHECK_EQ(b.size(), sizeof want);
  HSMATCH_CHECK(b.size() == sizeof want && std::memcmp(b.data(), want, sizeof want) == 0);
}

HSMATCH_TEST_MAIN()
