// A mutex and a condition variable made from system calls. The lock word holds the owner's handle,
// and bit 30 says that somebody waits.
#pragma once
#include "calls.h"

EXPORT void lock(u32 *word, u32 self);
EXPORT void unlock(u32 *word, u32 self);
EXPORT u32 wait_on(u32 *key, u32 *word, u32 self, s64 timeout);
EXPORT void wake(u32 *key, s32 count);
EXPORT u64 sdk_step(u64 value);
EXPORT u32 sdk_calls_failed;
