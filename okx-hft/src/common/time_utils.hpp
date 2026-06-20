// RDTSC-based timing and a pre-allocated latency tracker.
//
// On the hot path we measure elapsed time with the CPU timestamp counter
// (RDTSC) rather than clock_gettime: it is a handful of cycles with no syscall.
// Raw RDTSC values are cycle counts; TscClock calibrates a cycles->nanoseconds
// factor once at startup against std::chrono.
//
// LatencyTracker records samples into a fixed pre-allocated buffer and computes
// min/mean/p50/p99/p999 on demand. No allocation while recording.

#ifndef OKX_HFT_COMMON_TIME_UTILS_HPP_
#define OKX_HFT_COMMON_TIME_UTILS_HPP_

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64)
#include <x86intrin.h>
#endif

namespace okx::common {

// Read the timestamp counter. rdtscp is ordered against prior instructions and
// returns the core id (ignored here), giving more stable measurements than a
// bare rdtsc for short intervals.
inline std::uint64_t ReadTsc() noexcept {
#if defined(__x86_64__) || defined(_M_X64)
  unsigned aux;
  return __rdtscp(&aux);
#else
  // Portable fallback for non-x86 (e.g. CI on ARM): steady_clock nanoseconds.
  return static_cast<std::uint64_t>(
      std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

// Calibrated converter between TSC cycles and nanoseconds.
class TscClock {
 public:
  // Calibrate by sleeping a short interval and comparing TSC delta to wall
  // delta. Done once at startup; the factor is then a cheap multiply.
  static TscClock Calibrate(std::chrono::milliseconds sample =
                                std::chrono::milliseconds(50)) {
    const auto wall_start = std::chrono::steady_clock::now();
    const std::uint64_t tsc_start = ReadTsc();
    std::this_thread::sleep_for(sample);
    const std::uint64_t tsc_end = ReadTsc();
    const auto wall_end = std::chrono::steady_clock::now();

    const double wall_ns =
        std::chrono::duration<double, std::nano>(wall_end - wall_start).count();
    const std::uint64_t tsc_delta = tsc_end - tsc_start;
    const double ns_per_cycle = tsc_delta ? wall_ns / static_cast<double>(tsc_delta)
                                          : 1.0;
    return TscClock(ns_per_cycle);
  }

  double ns_per_cycle() const noexcept { return ns_per_cycle_; }

  std::uint64_t CyclesToNanos(std::uint64_t cycles) const noexcept {
    return static_cast<std::uint64_t>(static_cast<double>(cycles) *
                                      ns_per_cycle_);
  }

  double EstimatedGhz() const noexcept {
    return ns_per_cycle_ > 0.0 ? 1.0 / ns_per_cycle_ : 0.0;
  }

 private:
  explicit TscClock(double ns_per_cycle) : ns_per_cycle_(ns_per_cycle) {}
  double ns_per_cycle_ = 1.0;
};

// Summary statistics over recorded latency samples (all in nanoseconds).
struct LatencyStats {
  std::uint64_t count = 0;
  std::uint64_t min = 0;
  std::uint64_t max = 0;
  double mean = 0.0;
  std::uint64_t p50 = 0;
  std::uint64_t p99 = 0;
  std::uint64_t p999 = 0;
};

// Records up to `capacity` samples into a pre-allocated buffer. Once full it
// keeps the most recent samples (ring overwrite) so it never allocates and
// never blocks. Percentiles are computed by copying+sorting on demand, which is
// off the hot path (call it from a stats/reporting thread).
class LatencyTracker {
 public:
  explicit LatencyTracker(std::size_t capacity = 1u << 20)
      : samples_(capacity), scratch_(capacity) {}

  void Record(std::uint64_t nanos) noexcept {
    samples_[write_pos_] = nanos;
    write_pos_ = (write_pos_ + 1) % samples_.size();
    if (size_ < samples_.size()) ++size_;
  }

  void Reset() noexcept {
    write_pos_ = 0;
    size_ = 0;
  }

  std::size_t size() const noexcept { return size_; }

  LatencyStats Compute() {
    LatencyStats s;
    if (size_ == 0) return s;
    scratch_.assign(samples_.begin(),
                    samples_.begin() + static_cast<std::ptrdiff_t>(size_));
    std::sort(scratch_.begin(), scratch_.end());

    s.count = size_;
    s.min = scratch_.front();
    s.max = scratch_.back();
    unsigned long long sum = 0;
    for (auto v : scratch_) sum += v;
    s.mean = static_cast<double>(sum) / static_cast<double>(size_);
    s.p50 = Percentile(0.50);
    s.p99 = Percentile(0.99);
    s.p999 = Percentile(0.999);
    return s;
  }

 private:
  std::uint64_t Percentile(double q) const {
    // scratch_ is sorted by the caller (Compute) before this is used.
    if (size_ == 0) return 0;
    std::size_t idx = static_cast<std::size_t>(q * static_cast<double>(size_ - 1));
    return scratch_[idx];
  }

  std::vector<std::uint64_t> samples_;
  std::vector<std::uint64_t> scratch_;
  std::size_t write_pos_ = 0;
  std::size_t size_ = 0;
};

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_TIME_UTILS_HPP_
