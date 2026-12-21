#pragma once

// Counting replacement of the global allocation functions. Include from exactly
// ONE translation unit per test executable (the definitions are not inline).

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>

// ThreadSanitizer runtimes (clang's tsan_cxx) define operator new themselves, so
// the counter cannot be installed there: the allocation tests skip themselves
// (AllocCounter::available() == false) and the other presets still run them.
#if defined(__SANITIZE_THREAD__)
#define HSMATCH_ALLOC_HOOK 0
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define HSMATCH_ALLOC_HOOK 0
#endif
#endif
#ifndef HSMATCH_ALLOC_HOOK
#define HSMATCH_ALLOC_HOOK 1
#endif

namespace hsmatch_test {
inline std::atomic<std::uint64_t> g_alloc_count{0};
struct AllocCounter {
  static constexpr bool available() { return HSMATCH_ALLOC_HOOK != 0; }
  static std::uint64_t count() { return g_alloc_count.load(std::memory_order_relaxed); }
};
}  // namespace hsmatch_test

#if HSMATCH_ALLOC_HOOK
// The replacement pairs malloc with free on purpose; some GCC versions flag the
// inlined pair as a mismatch under -O2.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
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
#endif
