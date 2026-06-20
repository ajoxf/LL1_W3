// Ring buffer throughput / latency benchmark.
//
// Milestone 1 targets: > 100M msg/s and < 50ns one-way (push+pop) on a single
// thread, plus a 2-thread cross-core throughput figure.

#include <atomic>
#include <cstdint>
#include <thread>

#include "benchmark/benchmark.h"
#include "common/ring_buffer.hpp"

namespace {

using okx::common::SpscRingBuffer;

// Single-thread push+pop pair: measures raw per-message cost (one-way latency
// is half the pair, reported via the "ns/pair" custom counter).
void BM_PushPopSingleThread(benchmark::State& state) {
  SpscRingBuffer<std::uint64_t> rb(1 << 16);
  std::uint64_t out = 0;
  std::uint64_t v = 0;
  for (auto _ : state) {
    rb.Push(v++);
    rb.Pop(out);
    benchmark::DoNotOptimize(out);
  }
  state.SetItemsProcessed(state.iterations());
  state.counters["msg_per_s"] =
      benchmark::Counter(static_cast<double>(state.iterations()),
                         benchmark::Counter::kIsRate);
}
BENCHMARK(BM_PushPopSingleThread);

// Producer thread streams N items; the benchmark thread consumes them. Reports
// end-to-end SPSC throughput across two cores.
void BM_SpscThroughput(benchmark::State& state) {
  const std::uint64_t kN = static_cast<std::uint64_t>(state.range(0));
  for (auto _ : state) {
    SpscRingBuffer<std::uint64_t> rb(1 << 16);
    std::thread producer([&] {
      std::uint64_t i = 0;
      while (i < kN) {
        if (rb.Push(i)) ++i;
      }
    });
    std::uint64_t got = 0;
    std::uint64_t value = 0;
    while (got < kN) {
      if (rb.Pop(value)) {
        benchmark::DoNotOptimize(value);
        ++got;
      }
    }
    producer.join();
  }
  state.SetItemsProcessed(static_cast<std::int64_t>(state.iterations() * kN));
}
BENCHMARK(BM_SpscThroughput)->Arg(1 << 20)->UseRealTime();

}  // namespace

BENCHMARK_MAIN();
