#pragma once

// Domain <-> SBE conversion. Wire format of every message: the SBE message
// header (8 bytes: blockLength, templateId, schemaId, version; little-endian)
// followed by the SBE message. All functions are free and allocate nothing
// except decode_snapshot (vectors in the result).
//
// encode(): returns the number of bytes written, or 0 if `cap` is too small
//   (nothing is written past `cap`; for a Snapshot also 0 if a side has more
//   than 65534 levels).
// decode_*(): returns nullopt for a short buffer, a different templateId or
//   schemaId, a version other than the schema's, a blockLength shorter than
//   this schema's, an unknown enum value, or a repeating group that does not
//   fit. Trailing bytes are ignored.

#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <span>

#include "hsmatch/events.hpp"
#include "hsmatch/types.hpp"
#include "hsmatch_sbe/BookDelta.h"
#include "hsmatch_sbe/CancelOrder.h"
#include "hsmatch_sbe/ExecutionReport.h"
#include "hsmatch_sbe/Heartbeat.h"
#include "hsmatch_sbe/MessageHeader.h"
#include "hsmatch_sbe/NewOrder.h"
#include "hsmatch_sbe/ReplaceOrder.h"
#include "hsmatch_sbe/Snapshot.h"
#include "hsmatch_sbe/Trade.h"

namespace hsmatch::codec {

struct Heartbeat {
  std::uint64_t ts_ns = 0;
  friend bool operator==(const Heartbeat&, const Heartbeat&) = default;
};

inline constexpr std::size_t header_size = 8;

namespace tid {
inline constexpr std::uint16_t new_order = 1, replace_order = 2, cancel_order = 3, execution_report = 4,
                               book_delta = 5, trade = 6, snapshot = 7, heartbeat = 8;
}

// templateId of an encoded message, or 0 if the buffer is too short.
inline std::uint16_t peek_template_id(std::span<const std::byte> b) noexcept {
  if (b.size() < header_size) return 0;
  return static_cast<std::uint16_t>(static_cast<unsigned>(b[2]) | (static_cast<unsigned>(b[3]) << 8));
}

namespace detail {

template <class M, class F>
std::size_t encode_with(std::byte* buf, std::size_t cap, std::size_t need, F&& f) {
  if (cap < need) return 0;
  M m;
  m.wrapAndApplyHeader(reinterpret_cast<char*>(buf), 0, cap);
  f(m);
  return header_size + m.encodedLength();
}

template <class M, class F>
auto decode_with(std::span<const std::byte> b, F&& f) -> std::optional<decltype(f(std::declval<M&>()))> {
  if (b.size() < header_size) return std::nullopt;
  try {
    hsmatch::sbe::MessageHeader h;
    h.wrap(const_cast<char*>(reinterpret_cast<const char*>(b.data())), 0, 0, b.size());
    if (h.templateId() != M::SBE_TEMPLATE_ID || h.schemaId() != M::SBE_SCHEMA_ID ||
        h.version() != M::SBE_SCHEMA_VERSION || h.blockLength() < M::sbeBlockLength())
      return std::nullopt;
    M m;
    m.wrapForDecode(const_cast<char*>(reinterpret_cast<const char*>(b.data())), header_size, h.blockLength(),
                    h.version(), b.size());
    return f(m);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

template <class SbeEnum, class Domain>
typename SbeEnum::Value to_sbe(Domain v) {
  return static_cast<typename SbeEnum::Value>(static_cast<std::uint8_t>(v));
}
template <class Domain, class SbeValue>
Domain from_sbe(SbeValue v) {
  return static_cast<Domain>(static_cast<std::uint8_t>(v));
}

}  // namespace detail

// ---- encode ----------------------------------------------------------------

inline std::size_t encode(const NewOrder& o, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::NewOrder;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) {
    m.participant(o.participant).clOrdId(o.cl_ord_id)
        .side(detail::to_sbe<hsmatch::sbe::Side>(o.side))
        .ordType(detail::to_sbe<hsmatch::sbe::OrdType>(o.type))
        .tif(detail::to_sbe<hsmatch::sbe::Tif>(o.tif))
        .price(o.price).qty(o.qty).tsNs(o.ts_ns);
  });
}
inline std::size_t encode(const ReplaceOrder& o, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::ReplaceOrder;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) {
    m.participant(o.participant).origClOrdId(o.orig_cl_ord_id).newClOrdId(o.new_cl_ord_id)
        .price(o.price).qty(o.qty).tsNs(o.ts_ns);
  });
}
inline std::size_t encode(const CancelOrder& o, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::CancelOrder;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) {
    m.participant(o.participant).clOrdId(o.cl_ord_id).tsNs(o.ts_ns);
  });
}
inline std::size_t encode(const ExecutionReport& e, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::ExecutionReport;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) {
    m.eventSeq(e.event_seq).participant(e.participant).clOrdId(e.cl_ord_id).orderId(e.order_id)
        .execType(detail::to_sbe<hsmatch::sbe::ExecType>(e.exec_type))
        .rejectReason(detail::to_sbe<hsmatch::sbe::RejectReason>(e.reject))
        .side(detail::to_sbe<hsmatch::sbe::Side>(e.side))
        .price(e.price).leavesQty(e.leaves_qty).lastQty(e.last_qty).lastPrice(e.last_price)
        .cumQty(e.cum_qty).tsNs(e.ts_ns);
  });
}
inline std::size_t encode(const Trade& t, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::Trade;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) {
    m.eventSeq(t.event_seq).price(t.price).qty(t.qty).makerOrderId(t.maker_order_id)
        .takerOrderId(t.taker_order_id).takerSide(detail::to_sbe<hsmatch::sbe::Side>(t.taker_side))
        .tsNs(t.ts_ns);
  });
}
inline std::size_t encode(const BookDelta& d, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::BookDelta;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) {
    m.eventSeq(d.event_seq).side(detail::to_sbe<hsmatch::sbe::Side>(d.side)).price(d.price)
        .qty(d.qty).orderCount(d.order_count).tsNs(d.ts_ns);
  });
}
inline std::size_t encode(const Heartbeat& h, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::Heartbeat;
  return detail::encode_with<M>(buf, cap, header_size + M::sbeBlockLength(), [&](M& m) { m.tsNs(h.ts_ns); });
}
inline std::size_t encode(const BookSnapshot& s, std::byte* buf, std::size_t cap) {
  using M = hsmatch::sbe::Snapshot;
  constexpr std::size_t group_header = 4, level_bytes = 20;
  if (s.bids.size() > 65534 || s.asks.size() > 65534) return 0;
  const std::size_t need = header_size + M::sbeBlockLength() + group_header + s.bids.size() * level_bytes +
                           group_header + s.asks.size() * level_bytes;
  return detail::encode_with<M>(buf, cap, need, [&](M& m) {
    m.eventSeq(s.event_seq);
    auto& bids = m.bidsCount(static_cast<std::uint16_t>(s.bids.size()));
    for (const BookLevel& l : s.bids) bids.next().price(l.price).qty(l.qty).orders(l.orders);
    auto& asks = m.asksCount(static_cast<std::uint16_t>(s.asks.size()));
    for (const BookLevel& l : s.asks) asks.next().price(l.price).qty(l.qty).orders(l.orders);
  });
}

// ---- decode ----------------------------------------------------------------

inline std::optional<NewOrder> decode_new_order(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::NewOrder>(b, [](auto& m) {
    return NewOrder{m.participant(), m.clOrdId(), detail::from_sbe<Side>(m.side()),
                    detail::from_sbe<OrdType>(m.ordType()), detail::from_sbe<Tif>(m.tif()), m.price(), m.qty(),
                    m.tsNs()};
  });
}
inline std::optional<ReplaceOrder> decode_replace_order(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::ReplaceOrder>(b, [](auto& m) {
    return ReplaceOrder{m.participant(), m.origClOrdId(), m.newClOrdId(), m.price(), m.qty(), m.tsNs()};
  });
}
inline std::optional<CancelOrder> decode_cancel_order(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::CancelOrder>(
      b, [](auto& m) { return CancelOrder{m.participant(), m.clOrdId(), m.tsNs()}; });
}
inline std::optional<ExecutionReport> decode_execution_report(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::ExecutionReport>(b, [](auto& m) {
    return ExecutionReport{m.eventSeq(), m.participant(), m.clOrdId(), m.orderId(),
                           detail::from_sbe<ExecType>(m.execType()),
                           detail::from_sbe<RejectReason>(m.rejectReason()),
                           detail::from_sbe<Side>(m.side()), m.price(), m.leavesQty(), m.lastQty(),
                           m.lastPrice(), m.cumQty(), m.tsNs()};
  });
}
inline std::optional<Trade> decode_trade(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::Trade>(b, [](auto& m) {
    return Trade{m.eventSeq(), m.price(), m.qty(), m.makerOrderId(), m.takerOrderId(),
                 detail::from_sbe<Side>(m.takerSide()), m.tsNs()};
  });
}
inline std::optional<BookDelta> decode_book_delta(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::BookDelta>(b, [](auto& m) {
    return BookDelta{m.eventSeq(), detail::from_sbe<Side>(m.side()), m.price(), m.qty(), m.orderCount(), m.tsNs()};
  });
}
inline std::optional<Heartbeat> decode_heartbeat(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::Heartbeat>(b, [](auto& m) { return Heartbeat{m.tsNs()}; });
}
inline std::optional<BookSnapshot> decode_snapshot(std::span<const std::byte> b) {
  return detail::decode_with<hsmatch::sbe::Snapshot>(b, [](auto& m) {
    BookSnapshot s;
    s.event_seq = m.eventSeq();
    auto& bids = m.bids();
    while (bids.hasNext()) {
      auto& l = bids.next();
      s.bids.push_back(BookLevel{l.price(), l.qty(), l.orders()});
    }
    auto& asks = m.asks();
    while (asks.hasNext()) {
      auto& l = asks.next();
      s.asks.push_back(BookLevel{l.price(), l.qty(), l.orders()});
    }
    return s;
  });
}

}  // namespace hsmatch::codec
