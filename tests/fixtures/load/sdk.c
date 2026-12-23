// The SDK's part of the load test: what starts the program, locks, and events for sound.
#define MEMORY_FUNCTIONS
#include "startup.h"
#include "events.h"
#include "locks.h"

u64 sdk_step(u64 value) { return value; }

HIDDEN int fixture_entry(void) { return 0; }
