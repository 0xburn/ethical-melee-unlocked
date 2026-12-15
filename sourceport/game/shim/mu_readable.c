/* Whether the game may read a byte at an address (1.0.85 crash: menu text ran its cursor to 0x0BFFFF4A, an address
 * nothing maps). The answer for a region is kept, so text that stays in one block asks the system once. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int mu_readable_ptr(const void* p)
{
    static uintptr_t lo, hi;
    const uintptr_t a = (uintptr_t) p;
    if (a >= lo && a < hi) {
        return 1;
    }
    MEMORY_BASIC_INFORMATION m;
    if (VirtualQuery(p, &m, sizeof m) != sizeof m || m.State != MEM_COMMIT ||
        (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0 || m.Protect == 0) {
        return 0;
    }
    lo = (uintptr_t) m.BaseAddress;
    hi = lo + m.RegionSize;
    return 1;
}
#else
#include <stdint.h>
#include <unistd.h>
#include <sys/mman.h>

int mu_readable_ptr(const void* p)
{
    static uintptr_t lo, hi;
    const uintptr_t a = (uintptr_t) p;
    if (a >= lo && a < hi) {
        return 1;
    }
    const uintptr_t page = (uintptr_t) sysconf(_SC_PAGESIZE);
    void* base = (void*) (a & ~(page - 1));
    unsigned char in_core;
    /* mincore fails with ENOMEM on an unmapped page (it does not say whether it can be read, but text never
     * points at a mapped page it cannot read) */
    if (mincore(base, page, (void*) &in_core) != 0) {
        return 0;
    }
    lo = (uintptr_t) base;
    hi = lo + page;
    return 1;
}
#endif
