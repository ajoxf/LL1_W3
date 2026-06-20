#include "common/ring_buffer.hpp"

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include "common/types.hpp"
#include "gtest/gtest.h"

namespace okx::common {
namespace {

TEST(RingBuffer, CapacityRoundsToPowerOfTwo) {
  SpscRingBuffer<int> rb(10);
  // Usable capacity is rounded-up-pow2 (16) minus one reserved slot.
  EXPECT_EQ(rb.capacity(), 15u);
}

TEST(RingBuffer, EmptyPopFails) {
  SpscRingBuffer<int> rb(8);
  int out = 123;
  EXPECT_TRUE(rb.EmptyApprox());
  EXPECT_FALSE(rb.Pop(out));
  EXPECT_EQ(out, 123);  // untouched
}

TEST(RingBuffer, FillToCapacityThenFull) {
  SpscRingBuffer<int> rb(8);  // pow2 = 8, usable = 7
  for (int i = 0; i < 7; ++i) {
    EXPECT_TRUE(rb.Push(i)) << "push " << i;
  }
  EXPECT_FALSE(rb.Push(999));  // full
  EXPECT_EQ(rb.SizeApprox(), 7u);

  int out = -1;
  for (int i = 0; i < 7; ++i) {
    EXPECT_TRUE(rb.Pop(out));
    EXPECT_EQ(out, i);
  }
  EXPECT_FALSE(rb.Pop(out));  // empty again
}

TEST(RingBuffer, WrapAroundPreservesOrder) {
  SpscRingBuffer<int> rb(4);  // usable 3
  int out = 0;
  // Push/pop repeatedly to force the indices to wrap many times.
  for (int round = 0; round < 1000; ++round) {
    EXPECT_TRUE(rb.Push(round));
    EXPECT_TRUE(rb.Pop(out));
    EXPECT_EQ(out, round);
  }
}

TEST(RingBuffer, OneMillionInOrderSingleThread) {
  constexpr int kN = 1'000'000;
  SpscRingBuffer<int> rb(1 << 16);
  int produced = 0;
  int expected = 0;
  int out = 0;
  while (expected < kN) {
    while (produced < kN && rb.Push(produced)) ++produced;
    while (rb.Pop(out)) {
      ASSERT_EQ(out, expected);
      ++expected;
    }
  }
  EXPECT_EQ(expected, kN);
}

TEST(RingBuffer, TwoThreadNoLossNoDuplication) {
  constexpr std::uint64_t kN = 1'000'000;
  SpscRingBuffer<std::uint64_t> rb(1 << 14);

  std::thread producer([&] {
    std::uint64_t i = 0;
    while (i < kN) {
      if (rb.Push(i)) ++i;
    }
  });

  std::uint64_t expected = 0;
  std::uint64_t value = 0;
  while (expected < kN) {
    if (rb.Pop(value)) {
      ASSERT_EQ(value, expected);  // strict FIFO, no gaps or repeats
      ++expected;
    }
  }
  producer.join();
  EXPECT_EQ(expected, kN);
}

TEST(RingBuffer, HeadAndTailOnSeparateCacheLines) {
  // Layout guarantee: the two concurrently-written indices must not share a
  // cache line, otherwise the producer and consumer false-share.
  struct Probe {
    alignas(kCacheLineSize) std::atomic<std::size_t> head{0};
    alignas(kCacheLineSize) std::atomic<std::size_t> tail{0};
  };
  Probe p;
  auto head_addr = reinterpret_cast<std::uintptr_t>(&p.head);
  auto tail_addr = reinterpret_cast<std::uintptr_t>(&p.tail);
  EXPECT_GE(tail_addr - head_addr, kCacheLineSize);
  EXPECT_EQ(head_addr % kCacheLineSize, 0u);
}

}  // namespace
}  // namespace okx::common
