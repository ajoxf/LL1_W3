// Asynchronous logger with fixed-size entries and a background drain thread.
//
// The hot path must never touch I/O. Producers copy a fixed-size record into an
// SPSC ring buffer (a few hundred ns, no syscall, no allocation) and a
// background thread drains the ring and writes formatted lines to the sink.
// Records carry a TSC timestamp so ordering survives the async hop.
//
// Fixed-size message text (truncated past the limit) keeps every record
// trivially copyable and the buffer allocation-free.

#ifndef OKX_HFT_COMMON_LOGGER_HPP_
#define OKX_HFT_COMMON_LOGGER_HPP_

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <thread>

#include "common/ring_buffer.hpp"
#include "common/time_utils.hpp"

namespace okx::common {

enum class LogLevel : std::uint8_t {
  kTrace = 0,
  kDebug = 1,
  kInfo = 2,
  kWarn = 3,
  kError = 4
};

inline const char* LogLevelName(LogLevel l) {
  switch (l) {
    case LogLevel::kTrace: return "TRACE";
    case LogLevel::kDebug: return "DEBUG";
    case LogLevel::kInfo:  return "INFO";
    case LogLevel::kWarn:  return "WARN";
    case LogLevel::kError: return "ERROR";
  }
  return "?";
}

inline constexpr std::size_t kLogMsgCapacity = 200;

struct LogRecord {
  std::uint64_t tsc = 0;
  LogLevel level = LogLevel::kInfo;
  std::uint16_t len = 0;
  char msg[kLogMsgCapacity];
};

// One producer thread per logger instance is the intended use (the underlying
// ring is SPSC). Spawn additional loggers for additional producers.
class AsyncLogger {
 public:
  explicit AsyncLogger(std::FILE* sink = stderr, std::size_t capacity = 1u << 16)
      : sink_(sink), queue_(capacity) {
    running_.store(true, std::memory_order_release);
    drainer_ = std::thread([this] { DrainLoop(); });
  }

  ~AsyncLogger() {
    running_.store(false, std::memory_order_release);
    if (drainer_.joinable()) drainer_.join();
    Drain();  // flush any stragglers
  }

  AsyncLogger(const AsyncLogger&) = delete;
  AsyncLogger& operator=(const AsyncLogger&) = delete;

  // Hot-path call: copy a record into the ring. Returns false if the ring is
  // full (message dropped rather than blocking the producer). Counts drops.
  bool Log(LogLevel level, std::string_view msg) noexcept {
    LogRecord rec;
    rec.tsc = ReadTsc();
    rec.level = level;
    std::size_t n = msg.size() < kLogMsgCapacity ? msg.size() : kLogMsgCapacity;
    std::memcpy(rec.msg, msg.data(), n);
    rec.len = static_cast<std::uint16_t>(n);
    if (!queue_.Push(rec)) {
      dropped_.fetch_add(1, std::memory_order_relaxed);
      return false;
    }
    return true;
  }

  std::uint64_t dropped() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
  }

 private:
  void DrainLoop() {
    while (running_.load(std::memory_order_acquire)) {
      if (Drain() == 0) {
        std::this_thread::sleep_for(std::chrono::microseconds(200));
      }
    }
  }

  std::size_t Drain() {
    LogRecord rec;
    std::size_t n = 0;
    while (queue_.Pop(rec)) {
      std::fprintf(sink_, "[%llu] %-5s %.*s\n",
                   static_cast<unsigned long long>(rec.tsc),
                   LogLevelName(rec.level), static_cast<int>(rec.len), rec.msg);
      ++n;
    }
    if (n) std::fflush(sink_);
    return n;
  }

  std::FILE* sink_;
  SpscRingBuffer<LogRecord> queue_;
  std::atomic<bool> running_{false};
  std::atomic<std::uint64_t> dropped_{0};
  std::thread drainer_;
};

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_LOGGER_HPP_
