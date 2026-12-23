// count.cpp: counts every allocation through C++'s new and C's malloc family, so face_test can say that rendering
// allocates nothing. Linked only into the test.
#include <atomic>
#include <cstdlib>
#include <new>

static std::atomic<long> made {0};
extern "C" long tropic_test_allocations (void) { return made.load(); }

void* operator new (std::size_t n) { ++made; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { ++made; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { ++made; return std::malloc (n ? n : 1); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { ++made; return std::malloc (n ? n : 1); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
