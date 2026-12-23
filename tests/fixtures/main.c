// The program module. Its entry returns 0, or the number of the first check that failed.
#include "fixture.h"

enum check {
    CHECK_BSS = 1,
    CHECK_SDK_CALL,
    CHECK_SDK_DATA,
    CHECK_DATA_POINTERS,
    CHECK_JUMP_TABLE,
    CHECK_SVC_RESULT,
    CHECK_SVC_REGISTERS,
    CHECK_SVC_FLAGS,
    CHECK_SVC_VECTORS,
    CHECK_TLS_READ_ONLY,
    CHECK_TLS_READ_WRITE,
    CHECK_X18,
    CHECK_EXCLUSIVE,
    CHECK_COUNTER,
    CHECK_HOST_CALL,
    CHECK_HOST_CALLBACK,
    CHECK_HOST_WEAK,
    CHECK_HOST_POINTER,
    CHECK_STACK,
};

#define BSS_WORDS 1024
static volatile u64 zeroed[BSS_WORDS];
static u32 counter;

static u64 add_three(u64 value) { return value + 3; }
static u64 times_five(u64 value) { return value * 5; }

static u64 (*volatile local_steps[])(u64) = {add_three, times_five};
static const u32 *volatile version_pointer = &sdk_version;
static u64 (*volatile host_pointer)(u64, u64) = bogo_host_add;

static int bss_works(void) {
    for (u32 i = 0; i < BSS_WORDS; i++)
        if (zeroed[i] != 0) return 0;
    zeroed[BSS_WORDS - 1] = 0x5a;
    return zeroed[BSS_WORDS - 1] == 0x5a;
}

static int sdk_call_works(void) {
    u64 before = sdk_calls;
    u64 value = 0x0123456789abcdef ^ 0xff;
    value = value << 7 | value >> 57;
    value = ~value;
    value = value << 7 | value >> 57;
    return sdk_mix(0x0123456789abcdef, 0xff) == value && sdk_calls == before + 1;
}

// Dense cases with side effects, so the compiler emits a jump table.
static NOINLINE u64 choose(u32 which, volatile u64 *trace) {
    switch (which) {
    case 0: *trace += 11; return sdk_mix(1, 2);
    case 1: *trace ^= 22; return 201;
    case 2: *trace += 33; return add_three(*trace);
    case 3: *trace ^= 44; return 403;
    case 4: *trace += 55; return times_five(*trace);
    case 5: *trace ^= 66; return 605;
    case 6: *trace += 77; return 706;
    case 7: *trace ^= 88; return *trace;
    case 8: *trace += 99; return 808;
    case 9: *trace ^= 110; return sdk_mix(*trace, 9);
    case 10: *trace += 121; return 1010;
    case 11: *trace ^= 132; return add_three(11);
    case 12: *trace += 143; return 1212;
    case 13: *trace ^= 154; return times_five(13);
    case 14: *trace += 165; return 1414;
    case 15: *trace ^= 176; return *trace + 15;
    default: return 0;
    }
}

static int jump_table_works(void) {
    volatile u64 trace = 100;
    return choose(1, &trace) == 201 && trace == (100 ^ 22) &&
           choose(2, &trace) == (100 ^ 22) + 33 + 3 &&
           choose(6, &trace) == 706 &&
           choose(4, &trace) == ((100 ^ 22) + 33 + 77 + 55) * 5 &&
           choose(13, &trace) == 65 &&
           choose(16, &trace) == 0;
}

#define CHECKED_REGISTERS                                                                          \
    "2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,19,20,21,22,23,24,25,26,27,30"
#define ALL_VECTORS                                                                                \
    "0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31"

// Gives each register its own value, yields, and compares. x18 has its own check; x28 holds the
// address of the results, x29 is the frame pointer, and a system call may change x0 and x1.
static NOINLINE int registers_survive_svc(void) {
    u64 seen[31];
    register u64 *results __asm__("x28") = seen;
    for (u32 i = 0; i < 31; i++) seen[i] = 0;
    __asm__ volatile(
        ".irp n," CHECKED_REGISTERS "\n mov x\\n, #0x1100 + \\n\n .endr\n"
        "mov x0, #0\n svc #0x0b\n"
        ".irp n," CHECKED_REGISTERS "\n str x\\n, [%0, #8 * \\n]\n .endr\n"
        : : "r"(results)
        : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13",
          "x14", "x15", "x16", "x17", "x19", "x20", "x21", "x22", "x23", "x24", "x25", "x26",
          "x27", "x30", "cc", "memory");
    for (u32 i = 2; i < 31; i++)
        if (i != 18 && i != 28 && i != 29 && seen[i] != 0x1100 + i) return 0;
    return 1;
}

static int flags_survive_svc(void) {
    for (u64 flags = 0; flags < 16; flags++) {
        u64 after;
        __asm__ volatile(
            "msr nzcv, %1\n mov x0, #0\n svc #0x0b\n mrs %0, nzcv\n"
            : "=&r"(after) : "r"(flags << 28) : "x0", "cc", "memory");
        if (after != flags << 28) return 0;
    }
    return 1;
}

static NOINLINE int vectors_survive_svc(void) {
    u8 seen[32][16] __attribute__((aligned(16)));
    __asm__ volatile(
        ".irp n," ALL_VECTORS "\n movi v\\n\\().16b, #0x40 + \\n\n .endr\n"
        "mov x0, #0\n svc #0x0b\n"
        ".irp n," ALL_VECTORS "\n str q\\n, [%0, #16 * \\n]\n .endr\n"
        : : "r"(seen)
        : "x0", "x1", "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8", "v9", "v10", "v11",
          "v12", "v13", "v14", "v15", "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23",
          "v24", "v25", "v26", "v27", "v28", "v29", "v30", "v31", "memory");
    for (u32 i = 0; i < 32; i++)
        for (u32 j = 0; j < 16; j++)
            if (seen[i][j] != 0x40 + i) return 0;
    return 1;
}

// The first 0x100 bytes of the thread's read-only register block are scratch for messages.
static int tls_read_only_works(void) {
    volatile u64 *first, *second;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(first));
    first[4] = 0xfeed;
    sdk_yield();
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(second));
    return first && first == second && second[4] == 0xfeed;
}

static int tls_read_write_works(void) {
    u64 saved, seen;
    __asm__ volatile("mrs %0, tpidr_el0" : "=r"(saved));
    __asm__ volatile("msr tpidr_el0, %0" : : "r"(0x1234567890UL));
    sdk_yield();
    __asm__ volatile("mrs %0, tpidr_el0" : "=r"(seen));
    __asm__ volatile("msr tpidr_el0, %0" : : "r"(saved));
    return seen == 0x1234567890;
}

// x18 is an ordinary register to this program: arithmetic, a store and a load through it.
static int x18_works(void) {
    volatile u64 slot = 5;
    u64 value;
    __asm__ volatile(
        "mov x18, #0x1200\n"
        "add x18, x18, #0x34\n"
        "mov x0, #0\n svc #0x0b\n"
        "ldr x1, [%1]\n"
        "add x18, x18, x1\n"
        "str x18, [%1]\n"
        "mov x18, %1\n"
        "ldr %0, [x18]\n"
        : "=&r"(value) : "r"(&slot) : "x0", "x1", "x18", "memory");
    return value == 0x1239 && slot == 0x1239;
}

static u32 add_exclusive(u32 *at, u32 amount) {
    u32 before, after, failed;
    __asm__ volatile(
        "1: ldaxr %w0, [%3]\n add %w1, %w0, %w4\n stlxr %w2, %w1, [%3]\n cbnz %w2, 1b\n"
        : "=&r"(before), "=&r"(after), "=&r"(failed) : "r"(at), "r"(amount) : "memory");
    return before;
}

static int exclusive_works(void) {
    u32 sum = 0;
    for (u32 i = 0; i < 100; i++) {
        if (add_exclusive(&counter, i) != sum) return 0;
        sum += i;
    }
    return counter == 4950;
}

static int counters_work(void) {
    u64 frequency, first, second, physical;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
    __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(first) : : "memory");
    sdk_yield();
    __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(second) : : "memory");
    __asm__ volatile("isb\n mrs %0, cntpct_el0" : "=r"(physical) : : "memory");
    return frequency && first && physical && second >= first;
}

static int svc_result_works(void) {
    static const char text[] = "bogo fixture\n";
    u64 before = sdk_ticks();
    if (sdk_print(text, sizeof text - 1) != 0) return 0;
    return before != 0 && sdk_ticks() >= before;
}

// Runs on the guest stack while the host is in the middle of a call.
static u64 callback(u64 value) { return bogo_host_add(sdk_apply(times_five, value, 2), 1); }

static int stack_is_sane(void) {
    u64 sp;
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    return sp % 16 == 0;
}

__attribute__((visibility("hidden"))) int fixture_entry(void) {
    if (!bss_works()) return CHECK_BSS;
    if (!sdk_call_works()) return CHECK_SDK_CALL;
    if (*version_pointer != 0x00010203 || sdk_version != 0x00010203) return CHECK_SDK_DATA;
    if (local_steps[1](local_steps[0](4)) != 35) return CHECK_DATA_POINTERS;
    if (!jump_table_works()) return CHECK_JUMP_TABLE;
    if (!svc_result_works()) return CHECK_SVC_RESULT;
    if (!registers_survive_svc()) return CHECK_SVC_REGISTERS;
    if (!flags_survive_svc()) return CHECK_SVC_FLAGS;
    if (!vectors_survive_svc()) return CHECK_SVC_VECTORS;
    if (!tls_read_only_works()) return CHECK_TLS_READ_ONLY;
    if (!tls_read_write_works()) return CHECK_TLS_READ_WRITE;
    if (!x18_works()) return CHECK_X18;
    if (!exclusive_works()) return CHECK_EXCLUSIVE;
    if (!counters_work()) return CHECK_COUNTER;
    if (bogo_host_add(40, 2) != 42) return CHECK_HOST_CALL;
    if (bogo_host_call(callback, 3) != 76) return CHECK_HOST_CALLBACK;
    if (bogo_host_absent) return CHECK_HOST_WEAK;
    if (host_pointer(20, 3) != 23) return CHECK_HOST_POINTER;
    if (!stack_is_sane()) return CHECK_STACK;
    return 0;
}
