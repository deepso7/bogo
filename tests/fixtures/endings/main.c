// Ways for a run to end other than returning. `bogo_host_argument` picks one. tests/run.sh knows
// what the host should say about each.
#define MEMORY_FUNCTIONS
#include "calls.h"

static u8 stack[4096] __attribute__((aligned(16)));

static void sleeps_then_ends(void *argument) {
    (void)argument;
    call_sleep(20 * MILLISECOND, 0, 0, 0);
    call_print((u64) "the other thread ends\n", 22, 0, 0);
}

static int start(void (*entry)(void *)) {
    u32 handle;
    return call_create_thread(&handle, entry, 0, stack + sizeof stack, 44, 1) == 0 && call_start_thread(handle, 0, 0, 0) == 0;
}

static NOINLINE u64 never_ends(volatile u64 *above) {
    volatile u64 here[32];
    here[0] = *above;
    // Always true, but the compiler can't know that.
    return *above ? never_ends(here) + here[1] : 0;
}

static u64 calls_itself(u64 value) { return bogo_host_call(calls_itself, value + 1); }

static void crashes(void *argument) { *(volatile u32 *)argument = 1; }

HIDDEN int fixture_entry(void) {
    u64 r[6] = {0};
    volatile u64 value = 1;
    switch (bogo_host_argument()) {
    case 1: call_exit_process(0, 0, 0, 0); break;
    case 2: SVC(0x7f, r); break;
    case 3: call_break(5, 0x1234, 8, 0); break;
    case 4: *(volatile u32 *)0x10 = 1; break;
    // x18 is replaced, so the store that fails is in generated code.
    case 5: __asm__ volatile("mov x18, #7\n mov x9, #0x20\n str x18, [x9]\n" : : : "x9", "x18", "memory"); break;
    case 6: never_ends(&value); break;
    case 7: call_info(r, 10, 0, 0); call_info(r, 26, CURRENT_PROCESS, 0); break;
    case 8:
        if (!start(sleeps_then_ends)) return 1;
        call_exit_thread(0, 0, 0, 0);
        break;
    case 9: __asm__ volatile("udf #0"); break;
    case 10: calls_itself(0); break;
    case 11: bogo_host_call((u64 (*)(u64))0x123450, 0); break;
    case 12:
        if (!start(crashes)) return 1;
        call_sleep(1000 * MILLISECOND, 0, 0, 0);
        break;
    // A notification for a debugger isn't an end.
    case 13: call_break(0x80000003, 0, 0, 0); return 13;
    }
    return 99;
}
