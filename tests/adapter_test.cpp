#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "hsmatch/adapter/adapter.hpp"
#include "hsmatch/codec/codec.hpp"
#include "hsmatch/engine.hpp"
#include "hsmatch_test.hpp"
#include "hsmsg/shm/shm_duplex.hpp"
#include "hsmsg/tcp/tcp_duplex.hpp"
#include "prop_gen.hpp"
#include "recording_sink.hpp"

using namespace hsmatch;
using namespace hsmatch_test;
using namespace std::chrono_literals;
using hsmsg::shm::FullPolicy;
using hsmsg::shm::ShmDuplex;
using hsmsg::shm::ShmSegment;
using hsmsg::tcp::TcpDuplex;
using hsmsg::tcp::TcpListener;
using hsmsg::tcp::TcpOptions;

namespace {

constexpr std::uint32_t kSchema = 1, kVer = 0;  // the SBE schema id/version of hsmatch.xml
using Buf = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;

InstrumentConfig default_cfg() { return InstrumentConfig{1, 1000, 1, 1000000, 16, 16}; }

std::string unique_name() {
  static int n = 0;
  return "/hma" + std::to_string(::getpid()) + "_" + std::to_string(n++);
}
struct NameGuard {
  std::string name = unique_name();
  ~NameGuard() { ShmSegment::unlink(name); }
};

// ---- a raw client speaking the record format [u32 len][u32 type][SBE message] ----
template <class T>
bool client_send_raw(T& t, std::uint32_t type, std::span<const std::byte> payload) {
  std::byte* p = t.try_claim(8 + payload.size());
  if (!p) return false;
  std::memcpy(p + 4, &type, 4);
  if (!payload.empty()) std::memcpy(p + 8, payload.data(), payload.size());
  return t.commit();
}
template <class T, class M>
bool client_send(T& t, const M& m) {
  Buf b(256);
  const std::size_t n = codec::encode(m, b.data(), b.size());
  return n != 0 && client_send_raw(t, codec::peek_template_id({b.data(), n}), {b.data(), n});
}
template <class T>
bool client_send_input(T& t, const Input& in) {
  return std::visit([&](const auto& x) { return client_send(t, x); }, in);
}

struct Received {
  std::vector<Event> events;
  std::vector<BookSnapshot> snaps;
  std::vector<codec::Heartbeat> hbs;
  std::size_t undecodable = 0;
};
template <class T>
void drain(T& t, Received& r) {
  for (;;) {
    auto rec = t.peek();
    if (rec.empty()) return;
    const auto payload = rec.subspan(8);
    switch (codec::peek_template_id(payload)) {
      case codec::tid::execution_report:
        if (auto e = codec::decode_execution_report(payload)) r.events.push_back(*e); else ++r.undecodable;
        break;
      case codec::tid::trade:
        if (auto e = codec::decode_trade(payload)) r.events.push_back(*e); else ++r.undecodable;
        break;
      case codec::tid::book_delta:
        if (auto e = codec::decode_book_delta(payload)) r.events.push_back(*e); else ++r.undecodable;
        break;
      case codec::tid::snapshot:
        if (auto e = codec::decode_snapshot(payload)) r.snaps.push_back(*e); else ++r.undecodable;
        break;
      case codec::tid::heartbeat:
        if (auto e = codec::decode_heartbeat(payload)) r.hbs.push_back(*e); else ++r.undecodable;
        break;
      default:
        ++r.undecodable;
    }
    t.release();
  }
}
template <class T, class Pred>
bool wait_for(T& t, Received& r, Pred&& done, std::chrono::nanoseconds limit = 10s) {
  const auto deadline = Clock::now() + limit;
  for (;;) {
    drain(t, r);
    if (done()) return true;
    if (Clock::now() > deadline) return false;
    std::this_thread::yield();
  }
}

template <class E>
void feed(E& e, const Input& in, RecordingSink& s) {
  std::visit(
      [&](const auto& x) {
        using X = std::decay_t<decltype(x)>;
        if constexpr (std::is_same_v<X, NewOrder>) e.on_new_order(x, s);
        else if constexpr (std::is_same_v<X, CancelOrder>) e.on_cancel(x, s);
        else e.on_replace(x, s);
      },
      in);
}

NewOrder lim(std::uint32_t p, std::uint64_t id, Side s, Price px, Qty q, Tif t = Tif::Gtc, OrdType ty = OrdType::Limit) {
  return NewOrder{p, id, s, ty, t, px, q, 0};
}

// Hand-written sequences (default config).
std::vector<Input> seq_a() {
  return {lim(2, 1, Side::Sell, 100, 5), lim(1, 1, Side::Buy, 101, 8)};
}
std::vector<Input> seq_b() {
  return {lim(2, 1, Side::Sell, 100, 4), lim(2, 2, Side::Sell, 102, 3),
          lim(1, 1, Side::Buy, 0, 10, Tif::Ioc, OrdType::Market)};
}
std::vector<Input> seq_c() {
  return {lim(2, 1, Side::Sell, 100, 6), lim(2, 2, Side::Sell, 101, 3), lim(1, 1, Side::Buy, 101, 10, Tif::Fok),
          lim(1, 2, Side::Buy, 101, 9, Tif::Fok)};
}
std::vector<Input> seq_d() {
  return {lim(1, 1, Side::Buy, 100, 5), lim(2, 1, Side::Sell, 101, 5), ReplaceOrder{2, 1, 11, 99, 5, 0},
          lim(1, 2, Side::Buy, 90, 3), CancelOrder{1, 2, 0}, CancelOrder{1, 2, 0}};
}

// Runs `inputs` through an adapter over a connected pair of transports and checks
// the client sees exactly the events a direct Engine produces, then checks the
// snapshot request and the heartbeat echo.
template <class ServerT, class ClientT>
void run_over_wire(ServerT server_transport, ClientT& client, const InstrumentConfig& cfg,
                   std::vector<Input> inputs) {
  std::uint64_t ts = 0;
  for (Input& in : inputs) std::visit([&](auto& x) { x.ts_ns = ++ts; }, in);

  Engine direct(cfg);
  RecordingSink expect;
  for (const Input& in : inputs) feed(direct, in, expect);

  Engine served(cfg);
  hsmatch::adapter::EndpointAdapter<ServerT> adapter(std::move(server_transport), served);
  std::atomic<bool> stop{false};
  std::atomic<bool> want_snapshot{false};
  std::thread server([&] {
    while (!stop.load(std::memory_order_acquire)) {
      adapter.poll(64);
      if (want_snapshot.exchange(false)) adapter.send_snapshot(5);
      std::this_thread::yield();
    }
  });

  Received got;
  for (const Input& in : inputs) HSMATCH_CHECK(client_send_input(client, in));
  const bool all = wait_for(client, got, [&] { return got.events.size() >= expect.events.size(); });
  HSMATCH_CHECK(all);
  HSMATCH_CHECK_EQ(got.events.size(), expect.events.size());
  HSMATCH_CHECK(got.events == expect.events);

  want_snapshot = true;
  HSMATCH_CHECK(wait_for(client, got, [&] { return !got.snaps.empty(); }));
  HSMATCH_CHECK(!got.snaps.empty() && got.snaps[0] == direct.snapshot(5));

  HSMATCH_CHECK(client_send(client, codec::Heartbeat{123}));
  HSMATCH_CHECK(wait_for(client, got, [&] { return !got.hbs.empty(); }));
  HSMATCH_CHECK(!got.hbs.empty() && got.hbs[0].ts_ns == 123);

  stop = true;
  server.join();
  HSMATCH_CHECK_EQ(got.undecodable, 0u);
  HSMATCH_CHECK_EQ(adapter.stats().received, inputs.size() + 1);  // inputs + the heartbeat
  HSMATCH_CHECK_EQ(adapter.stats().send_failed, 0u);
  HSMATCH_CHECK_EQ(adapter.stats().bad_message, 0u);
}

void over_shm(const InstrumentConfig& cfg, const std::vector<Input>& inputs) {
  NameGuard g;
  ShmDuplex server = ShmDuplex::create(g.name, kSchema, kVer, std::size_t{1} << 20);
  ShmDuplex client = ShmDuplex::attach(g.name, kSchema, kVer);
  run_over_wire(std::move(server), client, cfg, inputs);
}

void over_tcp(const InstrumentConfig& cfg, const std::vector<Input>& inputs) {
  TcpListener l("127.0.0.1", 0);
  const std::uint16_t port = l.port();
  std::optional<TcpDuplex> server;
  std::thread acc([&] { server.emplace(l.accept(kSchema, kVer)); });
  TcpDuplex client = TcpDuplex::connect("127.0.0.1", port, kSchema, kVer);
  acc.join();
  run_over_wire(std::move(*server), client, cfg, inputs);
}

}  // namespace

HSMATCH_TEST(shm_hand_written_sequences) {
  for (auto make : {seq_a, seq_b, seq_c, seq_d}) over_shm(default_cfg(), make());
}
HSMATCH_TEST(tcp_hand_written_sequences) {
  for (auto make : {seq_a, seq_b, seq_c, seq_d}) over_tcp(default_cfg(), make());
}
HSMATCH_TEST(shm_random_sequence_matches_direct_engine) {
  over_shm(gen_instrument(), generate(5, 500));
}
HSMATCH_TEST(tcp_random_sequence_matches_direct_engine) {
  over_tcp(gen_instrument(), generate(5, 500));
}

HSMATCH_TEST(bad_and_unknown_records_are_counted_and_do_not_stop_the_loop) {
  NameGuard g;
  ShmDuplex server = ShmDuplex::create(g.name, kSchema, kVer, std::size_t{1} << 16);
  ShmDuplex client = ShmDuplex::attach(g.name, kSchema, kVer);
  Engine engine(default_cfg());
  hsmatch::adapter::EndpointAdapter<ShmDuplex> adapter(std::move(server), engine);

  // 1. a NewOrder header (blockLength 39) followed by only 10 body bytes
  Buf enc(128);
  const std::size_t n = codec::encode(lim(1, 1, Side::Buy, 100, 5), enc.data(), enc.size());
  HSMATCH_CHECK(client_send_raw(client, codec::tid::new_order, {enc.data(), 8 + 10}));
  // 2. a record whose `type` field disagrees with the SBE templateId
  HSMATCH_CHECK(client_send_raw(client, codec::tid::cancel_order, {enc.data(), n}));
  // 3. an unknown template id (valid SBE header shape, templateId 99)
  Buf unk(enc.begin(), enc.begin() + 16);
  unk[2] = std::byte{99};
  HSMATCH_CHECK(client_send_raw(client, 99, {unk.data(), unk.size()}));
  // 4. a fine order afterwards still works
  HSMATCH_CHECK(client_send(client, lim(1, 7, Side::Buy, 100, 5)));
  adapter.poll(100);

  HSMATCH_CHECK_EQ(adapter.stats().received, 4u);
  HSMATCH_CHECK_EQ(adapter.stats().bad_message, 2u);
  HSMATCH_CHECK_EQ(adapter.stats().unknown_type, 1u);
  Received got;
  drain(client, got);
  HSMATCH_CHECK_EQ(got.events.size(), 2u);  // ExecutionReport New + BookDelta of the good order
  HSMATCH_CHECK(engine.snapshot(5).bids == (std::vector<BookLevel>{{100, 5, 1}}));
}

HSMATCH_TEST(full_outbound_ring_counts_send_failed_and_engine_still_advances) {
  NameGuard g;
  ShmDuplex server = ShmDuplex::create(g.name, kSchema, kVer, 4096, FullPolicy::Fail);
  ShmDuplex client = ShmDuplex::attach(g.name, kSchema, kVer);
  Engine served(default_cfg()), direct(default_cfg());
  hsmatch::adapter::EndpointAdapter<ShmDuplex> adapter(std::move(server), served);
  RecordingSink ignore;
  for (std::uint64_t i = 1; i <= 40; ++i) {
    const NewOrder o = lim(1, i, Side::Sell, 100 + static_cast<Price>(i), 1);
    HSMATCH_CHECK(client_send(client, o));  // the client never reads: the outbound ring fills up
    direct.on_new_order(o, ignore);
  }
  adapter.poll(1000);
  HSMATCH_CHECK_EQ(adapter.stats().received, 40u);
  HSMATCH_CHECK(adapter.stats().send_failed > 0);
  HSMATCH_CHECK(adapter.stats().sent > 0);
  HSMATCH_CHECK(served.snapshot(100) == direct.snapshot(100));  // engine state unaffected by lost output
}

HSMATCH_TEST_MAIN()
