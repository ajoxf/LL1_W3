#include "common/time_utils.hpp"

#include <cstdint>
#include <thread>

#include "gtest/gtest.h"

namespace okx::common {
namespace {

TEST(TscClock, MonotonicReads) {
  std::uint64_t a = ReadTsc();
  std::uint64_t b = ReadTsc();
  std::uint64_t c = ReadTsc();
  EXPECT_LE(a, b);
  EXPECT_LE(b, c);
}

TEST(TscClock, CalibrationIsSane) {
  TscClock clk = TscClock::Calibrate(std::chrono::milliseconds(20));
  // Any real modern CPU is between ~0.5 and ~6 GHz; on non-x86 fallback the
  // counter is already in ns (ns_per_cycle ~= 1).
  EXPECT_GT(clk.ns_per_cycle(), 0.0);
  EXPECT_LT(clk.ns_per_cycle(), 100.0);
}

TEST(TscClock, MeasuresKnownInterval) {
  TscClock clk = TscClock::Calibrate(std::chrono::milliseconds(30));
  std::uint64_t start = ReadTsc();
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  std::uint64_t elapsed_ns = clk.CyclesToNanos(ReadTsc() - start);
  // Allow generous slack for scheduler jitter in CI.
  EXPECT_GT(elapsed_ns, 10'000'000u);   // > 10ms
  EXPECT_LT(elapsed_ns, 200'000'000u);  // < 200ms
}

TEST(LatencyTracker, EmptyStats) {
  LatencyTracker t(16);
  LatencyStats s = t.Compute();
  EXPECT_EQ(s.count, 0u);
}

TEST(LatencyTracker, PercentilesOverKnownDistribution) {
  LatencyTracker t(2000);
  for (std::uint64_t i = 1; i <= 1000; ++i) t.Record(i);  // 1..1000 ns
  LatencyStats s = t.Compute();
  EXPECT_EQ(s.count, 1000u);
  EXPECT_EQ(s.min, 1u);
  EXPECT_EQ(s.max, 1000u);
  EXPECT_NEAR(s.mean, 500.5, 1.0);
  // Percentile picks index q*(n-1): p50 ~ 500, p99 ~ 990, p999 ~ 999.
  EXPECT_NEAR(static_cast<double>(s.p50), 500.0, 2.0);
  EXPECT_NEAR(static_cast<double>(s.p99), 990.0, 2.0);
  EXPECT_NEAR(static_cast<double>(s.p999), 999.0, 2.0);
}

TEST(LatencyTracker, RingOverwriteKeepsRecentSamples) {
  LatencyTracker t(4);  // tiny ring
  for (std::uint64_t i = 0; i < 100; ++i) t.Record(i);
  LatencyStats s = t.Compute();
  EXPECT_EQ(s.count, 4u);
  // Only the last 4 values (96,97,98,99) remain.
  EXPECT_EQ(s.min, 96u);
  EXPECT_EQ(s.max, 99u);
}

}  // namespace
}  // namespace okx::common
