// Lock-free single-producer / single-consumer (SPSC) ring buffer.
//
// One thread pushes (the producer), one thread pops (the consumer). No locks,
// no allocation after construction. The head (consumer) and tail (producer)
// indices live on separate cache lines so the two threads never invalidate each
// other's cache line (false sharing) — this is the difference between ~50ns and
// hundreds of ns per operation.
//
// Capacity is rounded up to a power of two so index wrap is a cheap mask. One
// slot is intentionally left empty to disambiguate full vs empty without an
// extra atomic counter.

#ifndef OKX_HFT_COMMON_RING_BUFFER_HPP_
#define OKX_HFT_COMMON_RING_BUFFER_HPP_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>

#include "common/types.hpp"

namespace okx::common {

namespace detail {
inline constexpr std::size_t RoundUpPow2(std::size_t v) {
  if (v < 2) return 2;
  --v;
  v |= v >> 1;
  v |= v >> 2;
  v |= v >> 4;
  v |= v >> 8;
  v |= v >> 16;
  v |= v >> 32;
  return v + 1;
}
}  // namespace detail

// T must be trivially copyable so we can store it inline without per-element
// construction/teardown and copy it cheaply.
template <typename T>
class SpscRingBuffer {
  static_assert(std::is_trivially_copyable_v<T>,
                "SpscRingBuffer requires a trivially copyable element type");

 public:
  explicit SpscRingBuffer(std::size_t capacity)
      : capacity_(detail::RoundUpPow2(capacity)),
        mask_(capacity_ - 1),
        storage_(std::make_unique<T[]>(capacity_)) {
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
  }

  SpscRingBuffer(const SpscRingBuffer&) = delete;
  SpscRingBuffer& operator=(const SpscRingBuffer&) = delete;

  // Producer side. Returns false if the buffer is full (item not stored).
  bool Push(const T& item) noexcept {
    const std::size_t tail = tail_.load(std::memory_order_relaxed);
    const std::size_t next = (tail + 1) & mask_;
    // acquire pairs with the consumer's release on Pop.
    if (next == head_.load(std::memory_order_acquire)) {
      return false;  // full
    }
    storage_[tail] = item;
    tail_.store(next, std::memory_order_release);
    return true;
  }

  // Consumer side. Returns false if the buffer is empty (out untouched).
  bool Pop(T& out) noexcept {
    const std::size_t head = head_.load(std::memory_order_relaxed);
    // acquire pairs with the producer's release on Push.
    if (head == tail_.load(std::memory_order_acquire)) {
      return false;  // empty
    }
    out = storage_[head];
    head_.store((head + 1) & mask_, std::memory_order_release);
    return true;
  }

  // Approximate count — exact only when observed from one side at rest.
  std::size_t SizeApprox() const noexcept {
    const std::size_t tail = tail_.load(std::memory_order_acquire);
    const std::size_t head = head_.load(std::memory_order_acquire);
    return (tail - head) & mask_;
  }

  bool EmptyApprox() const noexcept {
    return head_.load(std::memory_order_acquire) ==
           tail_.load(std::memory_order_acquire);
  }

  std::size_t capacity() const noexcept { return capacity_ - 1; }

 private:
  const std::size_t capacity_;
  const std::size_t mask_;
  std::unique_ptr<T[]> storage_;

  // Consumer-owned and producer-owned indices on dedicated cache lines.
  alignas(kCacheLineSize) std::atomic<std::size_t> head_{0};
  alignas(kCacheLineSize) std::atomic<std::size_t> tail_{0};
  // Trailing pad so nothing the allocator places after us shares tail_'s line.
  char pad_[kCacheLineSize]{};
};

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_RING_BUFFER_HPP_
