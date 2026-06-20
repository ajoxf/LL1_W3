// CPU pinning and huge-page helpers (Linux).
//
// Pinning the trading threads to dedicated cores keeps them off the scheduler's
// migration path and preserves cache/TLB warmth. Huge pages reduce TLB misses
// for the large pre-allocated buffers. These are best-effort: they return false
// (no throw) when unsupported or not permitted, so callers can degrade
// gracefully in CI / containers.

#ifndef OKX_HFT_COMMON_CPU_UTILS_HPP_
#define OKX_HFT_COMMON_CPU_UTILS_HPP_

#include <cstddef>

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#endif

namespace okx::common {

// Pin the calling thread to a single logical core. Returns true on success.
inline bool PinThreadToCore(int core_id) noexcept {
#if defined(__linux__)
  if (core_id < 0) return false;
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(static_cast<unsigned>(core_id), &set);
  return pthread_setaffinity_np(pthread_self(), sizeof(set), &set) == 0;
#else
  (void)core_id;
  return false;
#endif
}

// Allocate `bytes` backed by transparent/explicit huge pages when available,
// falling back to a normal anonymous mapping. Returns nullptr on failure.
inline void* AllocateHugePages(std::size_t bytes) noexcept {
#if defined(__linux__)
  void* p = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB, -1, 0);
  if (p != MAP_FAILED) return p;
  // Fall back to a normal mapping and advise THP.
  p = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) return nullptr;
#if defined(MADV_HUGEPAGE)
  ::madvise(p, bytes, MADV_HUGEPAGE);
#endif
  return p;
#else
  (void)bytes;
  return nullptr;
#endif
}

inline void FreeHugePages(void* p, std::size_t bytes) noexcept {
#if defined(__linux__)
  if (p != nullptr) ::munmap(p, bytes);
#else
  (void)p;
  (void)bytes;
#endif
}

}  // namespace okx::common

#endif  // OKX_HFT_COMMON_CPU_UTILS_HPP_
