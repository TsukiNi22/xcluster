/**************************************************************\
Edition:
##  @date 25/12/2026 by @author Tsukini

File Name:
##  @file Memory.cpp

File Description:
##  You know, I don t think there are good or bad descriptions,
##  for me, life is all about functions...
\**************************************************************/

#include "cluster/base/Memory.hpp"
#include <cstdint>
#include <cstdlib>
#include <atomic>
#include <chrono>
#if defined(__GLIBC__)
    #include <malloc.h>
#endif

_cold void cluster::memory_setup(void)
{
    #if defined(__GLIBC__)
        if (std::getenv("MALLOC_ARENA_MAX") == nullptr) (void)::mallopt(M_ARENA_MAX, MEMORY_ARENAS); // the user's choice wins
        (void)::mallopt(M_MMAP_THRESHOLD, MEMORY_MAP_FROM);
    #endif
}

void cluster::memory_trim(void)
{
    #if defined(__GLIBC__)
        static std::atomic<std::int64_t> last{0};
        const std::int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        std::int64_t seen = last.load();
        if (now - seen < MEMORY_TRIM_GAP || !last.compare_exchange_strong(seen, now)) return;
        (void)::malloc_trim(0);
    #endif
}
