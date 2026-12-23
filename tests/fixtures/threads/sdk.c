#define MEMORY_FUNCTIONS
#include "locks.h"

// Calls the host from this module, for threads whose stacks are small.
u64 sdk_step(u64 value) { return bogo_host_add(value, 1); }

HIDDEN int fixture_entry(void) { return 0; }
