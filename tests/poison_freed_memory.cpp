// Fills memory with junk as soon as it is freed (test program only). Code that
// keeps using something after it is gone, such as a reference into a list that
// has since grown, usually still finds the old numbers there and looks fine.
// With this it goes wrong every time, so the tests catch it.

#ifdef _WIN32

#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <new>

// Called through a volatile pointer: otherwise the compiler sees a write to
// memory that is about to be freed and leaves it out.
static void* (*volatile fill)(void*, int, std::size_t) = std::memset;

void* operator new(std::size_t size) {
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept {
    if (!p) return;
    fill(p, 0xDD, _msize(p));
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept { operator delete(p); }

#endif
