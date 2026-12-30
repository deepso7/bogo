// Prints what one trip into the host costs: the fastest of many short batches, because other programs
// on the machine only ever make a batch slower.
#define MEMORY_FUNCTIONS
#include "calls.h"

#define BATCHES 400u
#define TRIPS 500u

static void print_cost(const char *name, u64 nanoseconds) {
    char out[96];
    u32 n = 0;
    u64 tenths = nanoseconds * 10 / TRIPS, digits = 10;
    while (*name) out[n++] = *name++;
    while (tenths / digits >= 10) digits *= 10;
    for (; digits; digits /= 10) {
        if (digits == 1) out[n++] = '.';
        out[n++] = (char)('0' + tenths / digits % 10);
    }
    for (const char *p = " ns\n"; *p; p++) out[n++] = *p;
    call_print((u64)out, n, 0, 0);
}

static NOINLINE u64 plain(u64 a, u64 b) {
    __asm__ volatile("" : "+r"(a));
    return a + b;
}

#define MEASURE(name, body)                                                                        \
    do {                                                                                           \
        u64 best = -1ul;                                                                           \
        for (u32 batch = 0; batch < BATCHES; batch++) {                                            \
            u64 before = bogo_host_time();                                                         \
            for (u32 i = 0; i < TRIPS; i++) body;                                                  \
            u64 cost = bogo_host_time() - before;                                                  \
            if (cost < best) best = cost;                                                          \
        }                                                                                          \
        print_cost(name, best);                                                                    \
    } while (0)

HIDDEN int fixture_entry(void) {
    u64 r[6] = {0};
    s32 priority;
    volatile u64 value;
    u32 count = 0, seen, failed;
    MEASURE("function call inside the program: ", value = plain(i, 1));
    MEASURE("import call (bogo_host_add): ", value = bogo_host_add(i, 1));
    MEASURE("svc without the kernel lock (GetSystemTick): ", SVC(0x1e, r));
    MEASURE("svc with the kernel lock (GetThreadPriority): ", call_get_priority(&priority, CURRENT_THREAD));
    // Packs made by older bogos still have the load without acquire: what that costs shows between the two.
    MEASURE("atomic count (ldxr, stxr): ", __asm__ volatile("1: ldxr %w0, [%2]\n add %w0, %w0, #1\n stxr %w1, %w0, [%2]\n cbnz %w1, 1b" : "=&r"(seen), "=&r"(failed) : "r"(&count) : "memory"));
    MEASURE("atomic count with release (ldaxr, stlxr): ", add_to(&count, 1));
    MEASURE("counter read: ", __asm__ volatile("mrs %0, cntvct_el0" : "=r"(value)));
    MEASURE("thread pointer read: ", __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(value)));
    return 0;
}
