#pragma once

// Connects one Engine to one client over an hsmsg transport (shared memory or
// TCP). Records are [u32 len][u32 type = SBE templateId][SBE message incl. its
// header]; the transport owns `len`.
//
// Inbound:  NewOrder / ReplaceOrder / CancelOrder -> engine; Heartbeat -> echoed.
// Outbound: every ExecutionReport / Trade / BookDelta the engine emits, in order,
//           to the single client; Snapshot on send_snapshot().
//
// Back-pressure: with a transport whose full policy is Block (the ShmDuplex
// default) a client that stops reading can stall poll(); give the server side
// FullPolicy::Fail (counted in send_failed) or DropOldest if that matters.
//
// Single-threaded: poll() and send_snapshot() must be called from one thread.
// Nothing is silently dropped: an outbound record that cannot be claimed or
// committed bumps stats().send_failed (the engine has already applied the input).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

#include "hsmatch/codec/codec.hpp"
#include "hsmatch/engine.hpp"
#include "hsmsg/endpoint.hpp"

namespace hsmatch::adapter {

struct AdapterStats {
  std::uint64_t received = 0;     // every inbound record
  std::uint64_t sent = 0;         // outbound records committed
  std::uint64_t send_failed = 0;  // outbound records lost (transport full or failed)
  std::uint64_t bad_message = 0;  // short, truncated, mismatching or undecodable
  std::uint64_t unknown_type = 0; // record type this adapter does not handle
};

template <hsmsg::DuplexTransport T>
class EndpointAdapter {
 public:
  static constexpr std::size_t record_header = 8;

  EndpointAdapter(T transport, Engine& engine) : t_(std::move(transport)), engine_(&engine) {}

  T& transport() noexcept { return t_; }
  const AdapterStats& stats() const noexcept { return stats_; }

  // Handles up to max_msgs inbound records; returns how many were consumed.
  std::size_t poll(std::size_t max_msgs) {
    std::size_t n = 0;
    while (n < max_msgs) {
      const std::span<const std::byte> rec = t_.peek();
      if (rec.empty()) break;
      handle(rec);
      t_.release();
      ++n;
    }
    return n;
  }

  // Sends the current book (best `depth` levels per side) as a Snapshot.
  bool send_snapshot(std::size_t depth) {
    const BookSnapshot s = engine_->snapshot(depth);
    snap_buf_.resize(record_header + 8 + 16 + 8 + (s.bids.size() + s.asks.size()) * 20 + 16);
    const std::size_t n = codec::encode(s, snap_buf_.data(), snap_buf_.size());
    if (n == 0) {
      ++stats_.send_failed;
      return false;
    }
    return send_encoded(codec::tid::snapshot, snap_buf_.data(), n);
  }

 private:
  struct Sink {
    EndpointAdapter* a;
    void operator()(const ExecutionReport& e) { a->send(e); }
    void operator()(const Trade& e) { a->send(e); }
    void operator()(const BookDelta& e) { a->send(e); }
  };

  template <class M>
  bool send(const M& m) {
    std::byte tmp[128];
    const std::size_t n = codec::encode(m, tmp, sizeof tmp);
    if (n == 0) {
      ++stats_.send_failed;
      return false;
    }
    return send_encoded(codec::peek_template_id({tmp, n}), tmp, n);
  }

  bool send_encoded(std::uint32_t type, const std::byte* sbe, std::size_t n) {
    std::byte* p = t_.try_claim(record_header + n);
    if (p == nullptr) {
      ++stats_.send_failed;
      return false;
    }
    std::memcpy(p + 4, &type, sizeof type);
    std::memcpy(p + record_header, sbe, n);
    if (!t_.commit()) {
      ++stats_.send_failed;
      return false;
    }
    ++stats_.sent;
    return true;
  }

  void handle(std::span<const std::byte> rec) {
    ++stats_.received;
    if (rec.size() < record_header) {
      ++stats_.bad_message;
      return;
    }
    std::uint32_t type;
    std::memcpy(&type, rec.data() + 4, sizeof type);
    const auto payload = rec.subspan(record_header);
    Sink sink{this};
    switch (type) {
      case codec::tid::new_order:
        if (auto m = codec::decode_new_order(payload)) engine_->on_new_order(*m, sink); else ++stats_.bad_message;
        break;
      case codec::tid::replace_order:
        if (auto m = codec::decode_replace_order(payload)) engine_->on_replace(*m, sink); else ++stats_.bad_message;
        break;
      case codec::tid::cancel_order:
        if (auto m = codec::decode_cancel_order(payload)) engine_->on_cancel(*m, sink); else ++stats_.bad_message;
        break;
      case codec::tid::heartbeat:
        if (auto m = codec::decode_heartbeat(payload)) send(*m); else ++stats_.bad_message;
        break;
      default:
        ++stats_.unknown_type;
    }
  }

  T t_;
  Engine* engine_;
  AdapterStats stats_;
  std::vector<std::byte> snap_buf_;
};

}  // namespace hsmatch::adapter
