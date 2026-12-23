// Shared by the two fixture modules. Freestanding; see README.md for what a host must provide.
#pragma once

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;

#define EXPORT __attribute__((visibility("default")))
#define NOINLINE __attribute__((noinline))

// sdk.c
EXPORT extern const u32 sdk_version;
EXPORT extern u64 sdk_calls;
EXPORT u64 sdk_mix(u64 a, u64 b);
EXPORT u64 sdk_ticks(void);
EXPORT u32 sdk_print(const char *text, u64 length);
EXPORT void sdk_yield(void);
EXPORT u64 sdk_apply(u64 (*step)(u64), u64 value, u32 times);

// The host.
u64 bogo_host_add(u64 a, u64 b);
u64 bogo_host_call(u64 (*callback)(u64), u64 value);
__attribute__((weak)) void bogo_host_absent(void);
