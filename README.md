# hsmatch

**H**igh **S**peed **MATCH**ing: a deterministic limit-order-book matching engine in C++20, an SBE message schema with generated C++ and Java codecs, and a thin adapter that serves one engine to one client over [hsmsg](../hsmsg) (shared memory or TCP).

Status: milestone M1. Verified on macOS (Apple clang, arm64) and, in Docker, Linux aarch64 with GCC 14. **CI (`.github/workflows/ci.yml`) has not run on a real runner yet**, and x86_64 and Clang-on-Linux are untested here.

## Build and test

Needs CMake ≥ 3.25 and Ninja. The adapter builds against a sibling checkout of hsmsg (`../hsmsg`, override with `-DHSMATCH_HSMSG_DIR=...`); `-DHSMATCH_BUILD_ADAPTER=OFF` builds only core, schema and codec.

```bash
cmake --preset macos-debug && cmake --build --preset macos-debug && ctest --preset macos-debug
# presets: macos-debug|release, linux-debug|release|asan|tsan
HSMATCH_SEEDS=3000 ./build/macos-release/tests/differential_test   # more property-test seeds (default 200)
```

## Layout

| Path | What |
|---|---|
| `include/hsmatch/engine.hpp` | the engine (header-only, no hsmsg needed) |
| `include/hsmatch/{types,events,instrument}.hpp` | domain types, events, `InstrumentConfig` |
| `include/hsmatch/detail/` | order pool, level book, id index (no allocation after construction) |
| `schema/hsmatch.xml`, `schema/generated/{cpp,java}` | SBE schema and its generated code (committed) |
| `include/hsmatch/codec/codec.hpp` | domain ⇄ SBE conversion |
| `include/hsmatch/adapter/adapter.hpp` | `EndpointAdapter<DuplexTransport>` |
| `tests/` | in-repo harness, naive reference engine, property/differential/determinism tests |

## Engine contract

One engine per instrument, single-threaded, deterministic: the same inputs give the same output bytes. Prices are `int64` ticks, quantities `int64` lots; the engine has no clock (callers supply `ts_ns`) and assigns `order_id` and `event_seq`.

* Inputs: `NewOrder` (Limit/Market × GTC/IOC/FOK), `CancelOrder`, `ReplaceOrder`. Orders are identified by `(participant, cl_ord_id)`.
* Replace: same price and lower quantity keeps time priority; a price change or higher quantity loses it (re-enters at the back, and may match).
* Events per input, in order: `ExecutionReport` (New / Replaced / Cancelled / Rejected); then per match `Trade`, maker report, taker report; then a Cancelled report for an unfilled IOC/market remainder or a failed FOK; then one `BookDelta` per changed level, ascending price (Buy before Sell at equal price). `Trade` and `BookDelta` are public, `ExecutionReport` is per participant.
* Rejects: invalid price, invalid quantity, duplicate `cl_ord_id`, unknown order, no-change replace, pool exhausted (decided before matching, only for an order that would rest). Rejected reports carry `order_id` 0.
* The book is read through `Engine::snapshot(depth)`; the engine never emits snapshots itself.
* Fixed capacity: `InstrumentConfig{min_price, max_price, lot_size, max_qty, max_orders, max_levels}`. The level book is a sorted array (O(levels) insert), chosen for simplicity; swappable later.

## Messages (SBE schema `hsmatch.sbe`, id 1, version 0, little-endian)

`NewOrder`=1, `ReplaceOrder`=2, `CancelOrder`=3, `ExecutionReport`=4, `BookDelta`=5, `Trade`=6, `Snapshot`=7 (two repeating groups: bids, asks), `Heartbeat`=8. A record on the wire is `[u32 len][u32 type = templateId][SBE header + message]`.

Regenerate after editing the schema (needs Java and `sbe-all-1.42.1.jar`; the script never downloads anything and the jar is not vendored):

```bash
SBE_JAR=/path/to/sbe-all-1.42.1.jar tools/gen-sbe.sh
```

The generated C++ needs only the standard library. A Java peer can use `schema/generated/java` and, for shared memory, the byte-level layout in [`../hsmsg/docs/shm-abi.md`](../hsmsg/docs/shm-abi.md) (the NewOrder wire bytes were cross-checked between the Java and C++ encoders by hand).

## Adapter sketch

```cpp
hsmatch::Engine engine(cfg);
auto shm = hsmsg::shm::ShmDuplex::create("/hsmatch", /*schema_id*/ 1, /*schema_version*/ 0, 1 << 20);
hsmatch::adapter::EndpointAdapter adapter(std::move(shm), engine);
for (;;) adapter.poll(64);          // inputs -> engine -> events back to the client
adapter.send_snapshot(10);          // on request; Heartbeats are echoed by poll()
```

Give the server-side `ShmDuplex` `FullPolicy::Fail` (or `DropOldest`) if a stalled client must not stall the engine: with the default `Block` policy a client that stops reading can block `poll()`.

`stats()` reports `received`, `sent`, `send_failed` (outbound record lost: transport full or failed), `bad_message`, `unknown_type`; none of them stops the loop.

## Testing approach

A naive reference engine (`tests/ref_engine.hpp`) is the M1 acceptance oracle (instead of exch-sim-rust, which has no replace and is entangled with HTTP and a database). Seeded random inputs run through both engines and must produce identical event streams, with invariant checks and shrinking of failing sequences. `determinism_test` pins the output hash for seed 1 (`tests/golden/`), identical on macOS and Linux. `engine_alloc_test` asserts zero heap allocation after construction.

## Known limitations

Single client per adapter; no self-trade prevention, GTD or iceberg orders; no sequence-number resend; hsmsg is taken via `add_subdirectory` of a sibling checkout (FetchContent later).

## License

Apache-2.0, see `LICENSE` and `NOTICE`.
