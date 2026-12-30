// Crashes among other threads, for the report. It needs `bogo_host_spoil`, which only a run that asks for
// it has. `bogo_host_argument` says what goes wrong besides; tests/common.sh knows what must be reported.
#define MEMORY_FUNCTIONS
#include "calls.h"
#include "locks.h"

// What `bogo_host_spoil` does.
enum { NO_SIGNALS, THREAD_LIST, WAITS };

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
    bogo_host_spoil(NO_SIGNALS);
    runs(argument);
}

// Its frame record is nowhere.
static void has_no_frames(void *argument) {
    (void)argument;
    add_to((u32 *)&ready, 1);
    __asm__ volatile("mov x29, #0x1230\n adr x30, 1f\n 1: b 1b\n" : : : "x30", "memory");
}

static int start(u32 i, void (*entry)(void *)) {
    static u32 handles[4];
    if (call_create_thread(&handles[i], entry, &handles[i], stacks[i] + sizeof stacks[i], 44, 1)) return 0;
    return call_start_thread(handles[i], 0, 0, 0) == 0;
}

HIDDEN int fixture_entry(u64 zero, u32 self) {
    (void)zero;
    taken = self;
    if (!start(0, runs) || !start(1, waits_for_lock) || !start(2, answers_nobody) || !start(3, has_no_frames)) return 1;
    while (ready < 4) call_sleep(MILLISECOND, 0, 0, 0);
    call_sleep(100 * MILLISECOND, 0, 0, 0);
    switch (bogo_host_argument()) {
    case 1: bogo_host_spoil(THREAD_LIST); break;
    case 2: bogo_host_spoil(WAITS); break;
    }
    *(volatile u32 *)0x30 = 1;
    return 99;
}
