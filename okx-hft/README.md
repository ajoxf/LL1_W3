# okx-hft — Low-Latency Crypto Market-Making System (C++20)

A production-grade, low-latency market-making system for the OKX v5 exchange.
Target: tick-to-trade **p99 < 500 µs** from a co-located AWS Tokyo
(ap-northeast-1) EC2 instance.

> **Status:** Milestone 1 (Foundation) complete. Subsequent milestones build on
> these primitives.

## Design rules

- **No floating point** in pricing/PnL. OKX prices/sizes are decimal strings;
  they are parsed into scaled integers (ticks/lots) via each instrument's
  `tickSz`/`lotSz` (`src/common/fixed_point.hpp`).
- **No allocation / no `std::map` / no exceptions** on the hot path. Pre-allocate
  everything; pass messages over a lock-free SPSC ring buffer; pin threads.

## Milestone 1 — Foundation (done)

| Component | File | What it does |
|-----------|------|--------------|
| Scaled-decimal math | `src/common/fixed_point.hpp` | Exact decimal-string ↔ scaled-integer / ticks parse & format |
| Lock-free SPSC ring | `src/common/ring_buffer.hpp` | Cache-line-isolated head/tail, power-of-two mask |
| Memory pool | `src/common/memory_pool.hpp` | Pre-allocated fixed-size object pool, O(1) alloc/free |
| RDTSC clock + latency | `src/common/time_utils.hpp` | `rdtscp` timing, ns calibration, min/mean/p50/p99/p999 tracker |
| Async logger | `src/common/logger.hpp` | Fixed-size records, background drain thread |
| CPU utils | `src/common/cpu_utils.hpp` | Thread pinning + huge-page allocation (Linux) |
| Core types | `src/common/types.hpp` | `ScaledPrice`, `ScaledQty`, `InstrumentId`, `Side` |

### Build & test

```bash
cd okx-hft
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/benchmarks/bench_ring_buffer        # throughput / latency
```

Sanitizer builds (tests keep exceptions for GoogleTest):

```bash
cmake -S . -B build-asan -DOKX_SANITIZER=address -DOKX_ENABLE_NATIVE=OFF
cmake -S . -B build-tsan -DOKX_SANITIZER=thread  -DOKX_ENABLE_NATIVE=OFF
cmake -S . -B build-ubsan -DOKX_SANITIZER=undefined -DOKX_ENABLE_NATIVE=OFF
```

> Use `-DOKX_ENABLE_NATIVE=OFF` for portable CI; on the trading host keep
> `-march=native` on.

### Milestone 1 targets

- Ring buffer **> 100M msg/s**, **< 50 ns** one-way.
- Ring buffer tests: full/empty, 1M in-order, 2-thread no-loss, cache-line layout.
- RDTSC monotonic + calibration; fixed-point round-trips for tickSz `1e-1 .. 1e-8`.

## Roadmap

2. Instrument reference + scaled numerics
3. Market-data feed (WebSocket, CRC32 book validation)
4. Order book + market-making strategy (inventory/flow/funding skew)
5. Risk manager + rate-limit governor
6. OMS + order gateway (login/keepalive/reconnect/reconcile)
7. AWS Tokyo deployment (trading-plane vs research-plane split)
8. Backtest, replay, dashboard

## Configuration

See `config/system.toml` (endpoints, instIds, risk/rate limits, skew knobs).

> Treat OKX's official v5 API docs as ground truth for every endpoint, channel,
> field, checksum formula and rate limit.
