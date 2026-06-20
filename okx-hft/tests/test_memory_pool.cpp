#include "common/memory_pool.hpp"

#include <vector>

#include "gtest/gtest.h"

namespace okx::common {
namespace {

struct Tracked {
  static int live;
  int value;
  explicit Tracked(int v) : value(v) { ++live; }
  ~Tracked() { --live; }
};
int Tracked::live = 0;

TEST(MemoryPool, AllocateConstructsAndDeallocateDestroys) {
  Tracked::live = 0;
  MemoryPool<Tracked> pool(4);
  EXPECT_EQ(pool.available(), 4u);

  Tracked* a = pool.Allocate(42);
  ASSERT_NE(a, nullptr);
  EXPECT_EQ(a->value, 42);
  EXPECT_EQ(Tracked::live, 1);
  EXPECT_EQ(pool.in_use(), 1u);

  pool.Deallocate(a);
  EXPECT_EQ(Tracked::live, 0);
  EXPECT_EQ(pool.in_use(), 0u);
}

TEST(MemoryPool, ExhaustionReturnsNullptr) {
  MemoryPool<int> pool(3);
  int* a = pool.Allocate(1);
  int* b = pool.Allocate(2);
  int* c = pool.Allocate(3);
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  ASSERT_NE(c, nullptr);
  EXPECT_EQ(pool.Allocate(4), nullptr);  // exhausted, no throw

  pool.Deallocate(b);
  int* d = pool.Allocate(5);  // slot recycled
  ASSERT_NE(d, nullptr);
  EXPECT_EQ(*d, 5);
}

TEST(MemoryPool, RecycledSlotsAreReused) {
  MemoryPool<int> pool(2);
  std::vector<int*> ptrs;
  for (int round = 0; round < 1000; ++round) {
    int* p = pool.Allocate(round);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(*p, round);
    pool.Deallocate(p);
  }
  EXPECT_EQ(pool.in_use(), 0u);
}

}  // namespace
}  // namespace okx::common
