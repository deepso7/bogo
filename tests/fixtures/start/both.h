#pragma once
#include "calls.h"

// What has run so far, one letter each.
EXPORT void sdk_note(char letter);
EXPORT const char *sdk_notes(void);
EXPORT u64 sdk_main_thread(void);
EXPORT int sdk_count(void);
EXPORT char **sdk_texts(void);

// The host replaces this one, for calls from anywhere.
EXPORT u64 bogo_replaced(u64 value);
EXPORT u64 sdk_calls_replaced(u64 value);
EXPORT u64 (*sdk_finds_replaced(void))(u64);
EXPORT u64 sdk_neighbour(u64 value);
