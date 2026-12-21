#pragma once

// Counting replacement of the global allocation functions. Include from exactly
// ONE translation unit per test executable (the definitions are not inline).

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace hsmatch_test {
inline std::atomic<std::uint64_t> g_alloc_count{0};
struct AllocCounter {
  static std::uint64_t count() { return g_alloc_count.load(std::memory_order_relaxed); }
};
}  // namespace hsmatch_test

void* operator new(std::size_t n) {
  hsmatch_test::g_alloc_count.fetch_add(1, std::memory_order_relaxed);
  if (void* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
