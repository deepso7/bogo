// Ways for a run to end other than returning. `bogo_host_argument` picks one. tests/run.sh knows
// what the host should say about each.
#define MEMORY_FUNCTIONS
#include "calls.h"
#include "locks.h"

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

// Threads for the report of a crash to find, each at something else.
static u8 stacks[4][4096] __attribute__((aligned(16)));
static volatile u32 ready;
static u32 taken;

static NOINLINE u64 loops(volatile u64 *value) {
    add_to((u32 *)&ready, 1);
    while (*value) __asm__ volatile("" : : : "memory");
    return 1;
}

static void runs(void *argument) {
    (void)argument;
    volatile u64 here = 1;
    here = loops(&here) + 1;
}

static void waits_for_lock(void *argument) {
    add_to((u32 *)&ready, 1);
    lock(&taken, *(u32 *)argument);
}

static void answers_nobody(void *argument) {
    bogo_host_spoil(0);
    runs(argument);
}

// Its frame record is nowhere.
static void has_no_frames(void *argument) {
    (void)argument;
    add_to((u32 *)&ready, 1);
    __asm__ volatile("mov x29, #0x1230\n adr x30, 1f\n 1: b 1b\n" : : : "x30", "memory");
}

static int crashes_among_threads(u64 spoiled, u32 self) {
    void (*const entries[])(void *) = {runs, waits_for_lock, answers_nobody, has_no_frames};
    static u32 handles[4];
    taken = self;
    for (u32 i = 0; i < 4; i++) {
        if (call_create_thread(&handles[i], entries[i], &handles[i], stacks[i] + sizeof stacks[i], 44, 1)) return 0;
        if (call_start_thread(handles[i], 0, 0, 0)) return 0;
    }
    while (ready < 4) call_sleep(MILLISECOND, 0, 0, 0);
    call_sleep(100 * MILLISECOND, 0, 0, 0);
    if (spoiled) bogo_host_spoil(spoiled);
    crashes((void *)0x30);
    return 0;
}

HIDDEN int fixture_entry(u64 zero, u32 self) {
    (void)zero;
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
    case 14: case 15: case 16: crashes_among_threads(bogo_host_argument() - 14, self); break;
    }
    return 99;
}
