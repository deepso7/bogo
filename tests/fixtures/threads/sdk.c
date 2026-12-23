#define MEMORY_FUNCTIONS
#include "sync.h"

#define WAITERS 0x40000000u

u32 sdk_calls_failed;

void lock(u32 *word, u32 self) {
    for (;;) {
        u32 seen = swap_if(word, 0, self);
        if (seen == 0) return;
        if (!(seen & WAITERS) && swap_if(word, seen, seen | WAITERS) != seen) continue;
        if (call_lock(seen & ~WAITERS, (u64)word, self, 0) != 0) add_to(&sdk_calls_failed, 1);
        if ((load(word) & ~WAITERS) == self) return;
    }
}

void unlock(u32 *word, u32 self) {
    if (swap_if(word, self, 0) == self) return;
    if (call_unlock((u64)word, 0, 0, 0) != 0) add_to(&sdk_calls_failed, 1);
}

// On a timeout the lock isn't held any more, so take it again.
u32 wait_on(u32 *key, u32 *word, u32 self, s64 timeout) {
    u32 result = call_wait_key((u64)word, (u64)key, self, (u64)timeout);
    if (result != 0) lock(word, self);
    return result;
}

void wake(u32 *key, s32 count) { call_signal_key((u64)key, (u32)count, 0, 0); }

// Calls the host from this module, for threads whose stacks are small.
u64 sdk_step(u64 value) { return bogo_host_add(value, 1); }

HIDDEN int fixture_entry(void) { return 0; }
