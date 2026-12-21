# hsmatch M1 design

Source: "C++低遅延トレーディング基盤 設計・開発計画" (claude.ai/artifact/Br9zqX8rH8M1RhUfFbghsF), milestone M1. hsmatch = High Speed MATCHing.

Status: APPROVED by the user (2026-12-21). Items marked **(my call)** were decided by the author and approved with the document.

## Intent
A deterministic, single-threaded limit-order-book matching engine in C++20, plus the trading message schema (SBE) and a thin adapter that connects the engine to an `hsmsg` `Endpoint`. It is a public, standalone repository. The strategic parts of the stack (replay, strategy host, market maker, algos: M2 and later) live in a separate private repository (`lowlat-stack`, placeholder name) that depends on `hsmatch`; `hsmatch` never depends on it.

Dependency direction: `lowlat-stack` -> `hsmatch` -> `hsmsg`.

Why: the same matching code must serve a live-style simulator, replay, and unit tests, and the same input must always give the same output. Publishing the engine and its message format lets others use and check it; the private repo keeps the strategies.

## Goals
- Price-time-priority matching engine for one or more instruments, one engine instance per instrument.
- Order types: limit, market, IOC, FOK; cancel; replace (amend).
- Deterministic: no clock, no randomness, no I/O inside the engine; the same input sequence yields a byte-identical output sequence on every supported platform.
- No heap allocation on the hot path after construction (orders, price levels and the order-id index come from pre-sized pools).
- The 8 trading message types as an SBE schema, with generated C++ **and Java** codecs committed to the repo (a future Java "SlowPath" peer can use the Java codec over the `hsmsg` shared-memory ABI, `hsmsg/docs/shm-abi.md`).
- An adapter that lets a client talk to the engine through an `hsmsg` `Endpoint` over shared memory and over TCP.
- Builds and tests on macOS (Apple clang) and Linux (GCC, Clang); CI on both.

## Non-goals (M1)
- Order types beyond limit/market/IOC/FOK: post-only, STP, iceberg, GTC/GTD expiry (M2-M3); stop, auction, price limits/circuit breakers, combos (M6). All M1 orders that rest are good-till-cancel by construction.
- Replay, journal, latency/fee models, fault injection, risk checks, multi-client market-data fan-out, UDP, FIX (M2 and later).
- Kernel bypass, performance tuning, latency targets (M6). M1 makes no latency claim; it must not preclude one.
- Comparing against `exch-sim-rust` (see "Done" below).

## Anti-goals
- An engine that is correct only for "typical" input. The reference-implementation comparison must be run on adversarial, dense-crossing input (narrow price bands, many cancels/replaces), not only on friendly flows.
- Hidden dependence on wall-clock time, pointer addresses, hash iteration order, or thread scheduling in anything that affects output.
- A public repository that needs the private one to build or test.

## Constraints and decisions
User-approved:
- Dependencies: Homebrew `cmake` + `ninja`; in-repo test harness; **no** GoogleTest, rapidcheck, Google Benchmark.
- SBE via `sbe-tool` (Java), **generated C++ and Java code committed**; sbe-tool is needed only to regenerate, never to build or test.
- Property tests: in-repo harness, seeded PRNG generator, sequence shrinking (departs from the design doc's rapidcheck).
- M1 completion is checked against an in-repo **reference implementation** (departs from the design doc's "matches exch-sim-rust": exch-sim-rust has no replace, and its matching is entangled with HTTP, auth, DB and external-feed updates).
- The 8 trading message types live in `hsmatch`.
- M1 includes the `hsmsg` adapter (not library-only).
- Engine/events boundary as in "Engine contract" below.

Author's calls **(my call)**:
- Same layout and toolchain conventions as `hsmsg`: namespace `hsmatch`, CMakePresets (`macos-debug|release`, `linux-debug|release|asan|tsan`), `-Wall -Wextra -Wpedantic -Werror` when top-level, GitHub Actions matrix like `hsmsg`.
- Language/standard: C++20.

## Approaches considered
**How the engine meets the outside.**
1. Library only (no `hsmsg` use). Simplest and fully deterministic, but `hsmatch -> hsmsg` would be an empty dependency and nothing shows the engine working across processes. Rejected by the user.
2. **Library + thin adapter (chosen).** Engine core is pure; the adapter is a separate target that decodes SBE from an `Endpoint`, calls the engine, and encodes the events back. The core stays deterministic; the adapter is where I/O lives.

**How correctness is established.**
1. Compare to `exch-sim-rust`. Rejected: no replace; matching not separable without modifying `exch_sim`.
2. **In-repo reference implementation (chosen).** A deliberately naive C++ engine (`std::map` + `std::deque`) in the test tree, sharing only the domain types (enums, input/output structs) with the core, never core code.
3. Hand-written scenarios only. Kept as a complement, not a substitute.

**Serialization.** SBE with sbe-tool and committed output (chosen); hand-written SBE-compatible structs rejected (risk of drift from other languages' codecs).

## Architecture
```
include/hsmatch/
  types.hpp        domain types: Price (int64 ticks), Qty (int64 lots), Side, OrdType,
                   TimeInForce, ids, RejectReason, ExecType
  instrument.hpp   InstrumentConfig: tick size, lot size, min/max price, pool capacities
  engine.hpp       Engine<Sink>: the matching engine (template on event sink, no virtuals)
  book.hpp ...     book / price levels / order pool / order index (internal)
  events.hpp       output event structs (domain level)
schema/            hsmatch.xml (SBE schema) + generated/{cpp,java}
include/hsmatch/codec/  SBE <-> domain conversion
include/hsmatch/adapter/ EndpointAdapter: Endpoint -> Engine -> Endpoint
tests/             in-repo harness, reference engine, property tests, scenarios, golden files
tools/             gen-sbe.sh (needs Java + sbe jar; not part of build)
```
Targets: `hsmatch::core` (engine, no `hsmsg`), `hsmatch::schema` (generated codecs), `hsmatch::adapter` (links `hsmsg`). The core must compile and test without `hsmsg`. **(my call)**

## Engine contract
Per instrument, one `Engine` owned by one thread. Input is domain structs (the adapter decodes SBE into them); output is events pushed to a sink callable in a fixed order. **(my call: the core does not use SBE types; the codec layer maps them.)**

### Inputs
`NewOrder{participant u32, cl_ord_id u64, side, type (Limit|Market), tif (GTC|IOC|FOK), price i64 ticks (Limit only), qty i64, ts_ns u64}`
`CancelOrder{participant, cl_ord_id, ts_ns}`
`ReplaceOrder{participant, orig_cl_ord_id, new_cl_ord_id, price, qty, ts_ns}`
`ts_ns` is supplied by the caller and only echoed into events; the engine has no clock.

### Identity
Orders are identified by `(participant u32, cl_ord_id u64)`. The engine assigns an `order_id u64` (sequential from 1) when an order is accepted, and an `event_seq u64` (sequential from 1) on every output event. A duplicate live `(participant, cl_ord_id)` is rejected.

### Instrument config
Tick size and lot size are properties of the instrument; prices and quantities cross the engine boundary as integers in ticks and lots (the adapter/codec does not scale). `min_price`/`max_price` (ticks) bound valid prices; quantities must be positive multiples of 1 lot. Out-of-band input is rejected, never clamped.

### Matching rules
- Priority: better price first; within a price, earlier acceptance first. Execution price = the resting order's price.
- Limit: matches while the opposite best price crosses; the remainder rests at its limit price (GTC) unless IOC (remainder cancelled) or FOK (see below).
- Market: matches against the opposite side until filled or the opposite side is empty; the remainder is cancelled; a market order never rests.
- IOC: as limit, remainder cancelled.
- FOK: executes only if the full quantity can be filled immediately at prices that cross the limit; otherwise nothing executes and the order is cancelled (ExecType Cancelled, not Rejected).
- Cancel: removes a resting order; unknown or already-gone order -> Rejected (reason `UnknownOrder`).
- Replace: the target is the resting order `(participant, orig_cl_ord_id)`.
  - `qty` in `ReplaceOrder` is the new **remaining** (leaves) quantity; it must be a positive multiple of the lot size (`InvalidQty` otherwise). **(my call)**
  - Same price and `qty` < current remaining: quantity is reduced, **priority is kept**; the order keeps its `order_id`, and its `cl_ord_id` becomes `new_cl_ord_id`.
  - Same price and `qty` == current remaining: no-op, Rejected `NoChange`.
  - Price changed, or same price and `qty` > current remaining: the order loses priority (it gets a new acceptance sequence, same `order_id`, `cl_ord_id` becomes `new_cl_ord_id`) and is processed as a fresh order at the new price/qty, so it may match immediately. **(my call: a quantity increase loses priority.)**
  - The replaced order keeps its side and is always GTC (only resting orders can be replaced).
  - Unknown target -> Rejected `UnknownOrder`; duplicate `new_cl_ord_id` -> Rejected `DuplicateClOrdId`.

### Reject reasons (M1)
`InvalidPrice, InvalidQty, DuplicateClOrdId, UnknownOrder, NoChange, PoolExhausted`. A limit order without a valid in-band price, or a market order carrying a price, is `InvalidPrice`. Market + FOK is valid (fill entirely or cancel).

### Output events and their order **(my call)**
For one input, events are emitted in this order, each with the next `event_seq`:
1. `ExecutionReport` with ExecType `New` for the order (or `Rejected`, and then nothing else), or `Replaced`/`Cancelled` for replace/cancel.
2. For each match, best price/oldest first: `Trade`, then the maker's `ExecutionReport` (ExecType `Trade`), then the taker's `ExecutionReport` (ExecType `Trade`).
3. If an IOC/market remainder or an unfillable FOK is cancelled: `ExecutionReport` ExecType `Cancelled`.
4. `BookDelta` events, one per price level whose aggregate (quantity, order count) changed, in ascending price order, after the order-level events of this input.
Rejected inputs produce no `Trade` or `BookDelta`.

`ExecutionReport` goes to the order's participant (the engine tags it; routing is the adapter's or the caller's job). `Trade` and `BookDelta` are public.

### Snapshot
The engine exposes a read-only function that walks the book (best-first, bounded depth) and returns the levels; the codec turns it into a `Snapshot` message. The engine does not emit snapshots by itself.

### Memory
Order pool, price-level pool and the order-id index are sized from `InstrumentConfig` at construction. Pool exhaustion -> Rejected `PoolExhausted` (the book stays valid). No allocation, no `std::map`/`std::unordered_map` in the hot path. Level structure per the design doc: price-indexed array near the best price with a fallback for far prices, intrusive doubly-linked FIFO per level (O(1) cancel), open-addressing hash for order lookup. The exact far-price mechanism is the builder's choice provided the no-allocation rule holds.

## Messages (SBE schema)
The 8 types from the design doc: `NewOrder`, `ReplaceOrder`, `CancelOrder`, `ExecutionReport`, `BookDelta`, `Trade`, `Snapshot`, `Heartbeat`.
- Prices `int64` ticks, quantities `int64` lots; no floating point.
- Fixed-length except `Snapshot` (repeating groups of levels).
- SBE message header is kept in the payload (self-describing for other-language peers); the `hsmsg` record `type` equals the SBE `templateId`. **(my call)**
- `ExecutionReport`, `Trade`, `BookDelta` carry `event_seq`; `Snapshot` carries the `event_seq` it is consistent with.
- `Heartbeat` is session-level: the adapter answers a `Heartbeat` with a `Heartbeat`; the engine never sees it. **(my call)**

## Adapter
`EndpointAdapter` binds one `hsmsg::Endpoint` (server side) to one `Engine`. Protocol: client sends `NewOrder`, `ReplaceOrder`, `CancelOrder`, `Heartbeat`; server sends `ExecutionReport`, `Trade`, `BookDelta`, `Snapshot`, `Heartbeat`. One client per adapter in M1: all events (public and private) go to it. It exposes `poll(max)` (drains inbound, runs the engine, sends events) and `send_snapshot(depth)`. Transport-agnostic (shm or TCP); an outbound `send` that fails is counted, never silently ignored. Multi-client and market-data fan-out come in M5.

## Testing
- **Scenario tests**: hand-written, covering each rule above (priority, partial fills, FOK all-or-nothing, replace priority retention/loss, duplicate ids, rejects, pool exhaustion).
- **Reference engine**: naive `std::map`/`std::deque` implementation in `tests/`, same domain input/output types, no shared matching code with the core.
- **Property/differential tests**: seeded PRNG generates input sequences over a narrow price band (dense crossing) and a mix of NewOrder (all types/tifs), Cancel (live, stale, unknown), Replace (all branches); feed both engines; the two event streams must be identical; plus invariants after every input (book never crossed; sum of order leaves equals level quantity; no negative quantity; event_seq contiguous). A failure prints the seed and a **shrunk** minimal sequence. Fixed seed set in CI (N seeds), a longer run opt-in.
- **Determinism**: same input twice gives byte-identical output; a golden hash of one fixed long sequence is checked in and must match on macOS and Linux.
- **Codec/schema**: encode -> decode round trips for all 8 types; a Java round-trip check is a manual/optional script (needs Java), not CI-required.
- **Adapter**: client/server round trip over shm and over TCP (loopback), covering the same scenarios through the wire.
- **Sanitizers** on Linux (ASan, TSan) as in `hsmsg`.

## Done (M1 completion)
1. All scenario, property/differential, determinism, codec and adapter tests pass on macOS (Apple clang) and in the Linux CI matrix (GCC, Clang; debug, release, ASan, TSan).
2. Committed SBE output matches the schema (a check regenerates and compares when sbe-tool is available, optional).
3. README documents build, schema, engine contract and the adapter.
Departure from the design doc, approved: the design doc's gate "matches exch-sim-rust's fills" is replaced by "matches the reference implementation". A later, separate cross-check against `exch-sim-rust` on limit/market/IOC/FOK/cancel only is possible but is **not** part of M1.

## Left to builder
Level-array window sizing and far-price structure; hash function and table sizing; internal naming; exact SBE field layout and `blockLength`; shrinking algorithm details; golden-sequence length; CI matrix details (follow `hsmsg`).

## Decisions on the former open questions (approved with the design)
1. `hsmatch` obtains `hsmsg` via CMake `add_subdirectory` of a sibling checkout (default `../hsmsg`, overridable with `HSMATCH_HSMSG_DIR`). Switching to `FetchContent` is deferred until `hsmsg` is published.
2. `tools/gen-sbe.sh` takes the sbe-tool jar path from `SBE_JAR`; it never downloads anything, and the jar is not vendored.
