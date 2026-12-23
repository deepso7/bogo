// Calls host functions of its own. Its first import isn't main's first import, so a host that mixes
// the modules up calls the wrong one.
#include "both.h"

u64 (*sdk_other)(u64);

u64 sdk_print_line(void) { return bogo_host_print("from sdk\n", 9); }
u64 sdk_add(u64 a, u64 b) { return bogo_host_add(a, b); }

// Back and forth between the two modules, through the host each time.
u64 sdk_bounce(u64 value) { return value == 0 ? 1000 : bogo_host_call(sdk_other, value - 1) + 1; }

HIDDEN int fixture_entry(void) { return 0; }
