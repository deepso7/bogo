// The library module: exported functions and data, most of them thin wrappers around system calls.
#include "fixture.h"

const u32 sdk_version = 0x00010203;
u64 sdk_calls;

// Internal pointers, so this module has relative relocations of its own.
static u64 rotate(u64 value) { return value << 7 | value >> 57; }
static u64 invert(u64 value) { return ~value; }
static u64 (*const volatile steps[])(u64) = {rotate, invert, rotate};

u64 sdk_mix(u64 a, u64 b) {
    sdk_calls++;
    u64 value = a ^ b;
    for (u32 i = 0; i < 3; i++) value = steps[i](value);
    return value;
}

u64 sdk_ticks(void) {
    register u64 result __asm__("x0");
    __asm__ volatile("svc #0x1e" : "=r"(result) : : "memory");
    return result;
}

u32 sdk_print(const char *text, u64 length) {
    register u64 x0 __asm__("x0") = (u64)text;
    register u64 x1 __asm__("x1") = length;
    __asm__ volatile("svc #0x27" : "+r"(x0), "+r"(x1) : : "memory");
    return (u32)x0;
}

void sdk_yield(void) {
    register u64 x0 __asm__("x0") = 0;
    __asm__ volatile("svc #0x0b" : "+r"(x0) : : "memory");
}

u64 sdk_apply(u64 (*step)(u64), u64 value, u32 times) {
    while (times--) value = step(value);
    return value;
}

// A library has nothing to run at its entry.
__attribute__((visibility("hidden"))) int fixture_entry(void) { return 0; }
