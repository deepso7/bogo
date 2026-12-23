#pragma once
#include "calls.h"

EXPORT u64 sdk_add(u64 a, u64 b);
EXPORT u64 sdk_bounce(u64 value);
EXPORT u64 sdk_print_line(void);
EXPORT extern u64 (*sdk_other)(u64);
