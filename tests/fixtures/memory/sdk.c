#include "calls.h"

// The SDK calls it through the table of its own functions.
EXPORT __attribute__((noinline)) void make_allocator(u64 *object, u64 from, u64 to, u64 guard) __asm__("_ZN2nn2os6detail21AddressSpaceAllocatorC1Emmm");
void make_allocator(u64 *object, u64 from, u64 to, u64 guard) { object[0] = from, object[1] = to, object[2] = guard; }

EXPORT void sdk_make_allocator(u64 *object, u64 from, u64 to, u64 guard) { make_allocator(object, from, to, guard); }

HIDDEN int fixture_entry(void) { return 0; }
