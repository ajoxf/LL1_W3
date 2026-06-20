// Fixed-size object pool, pre-allocated up front.
//
// On the hot path we must never call new/delete (unpredictable latency, lock
// contention in the global allocator). This pool reserves N slots of T at
// construction and hands them out / takes them back via an intrusive free list
// in O(1). Single-threaded by design — give each thread its own pool, or guard
// externally.

#ifndef OKX_HFT_COMMON_MEMORY_POOL_HPP_
#define OKX_HFT_COMMON_MEMORY_POOL_HPP_

#include <cstddef>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace okx::common {

template <typename T>
class MemoryPool {
 public:
  explicit MemoryPool(std::size_t capacity)
      : capacity_(capacity),
        storage_(static_cast<Slot*>(
            ::operator new[](capacity * sizeof(Slot),
                             std::align_val_t{alignof(Slot)}))) {
    // Thread every slot onto the free list.
    free_head_ = nullptr;
    for (std::size_t i = capacity_; i-- > 0;) {
      storage_[i].next = free_head_;
      free_head_ = &storage_[i];
    }
  }

  ~MemoryPool() {
    ::operator delete[](storage_, std::align_val_t{alignof(Slot)});
  }

  MemoryPool(const MemoryPool&) = delete;
  MemoryPool& operator=(const MemoryPool&) = delete;

  // Construct a T in a free slot. Returns nullptr when exhausted (no throw).
  template <typename... Args>
  T* Allocate(Args&&... args) noexcept {
    if (free_head_ == nullptr) return nullptr;
    Slot* slot = free_head_;
    free_head_ = slot->next;
    ++in_use_;
    return ::new (static_cast<void*>(&slot->value))
        T(std::forward<Args>(args)...);
  }

  // Destroy a T and return its slot to the free list.
  void Deallocate(T* ptr) noexcept {
    if (ptr == nullptr) return;
    ptr->~T();
    auto* slot = reinterpret_cast<Slot*>(ptr);
    slot->next = free_head_;
    free_head_ = slot;
    --in_use_;
  }

  std::size_t capacity() const noexcept { return capacity_; }
  std::size_t in_use() const noexcept { return in_use_; }
  std::size_t available() const noexcept { return capacity_ - in_use_; }

 private:
  // A slot is either an in-use T or a free-list node; never both at once.
  union Slot {
    Slot* next;
    T value;
    Slot() noexcept : next(nullptr) {}
    ~Slot() {}
  };

  std::size_t capacity_;
  Slot* storage_;
  Slot* free_head_ = nullptr;
  std::size_t in_use_ = 0;
};

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_MEMORY_POOL_HPP_
