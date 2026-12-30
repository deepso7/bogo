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

// Has a frame record, unlike the function above.
static NOINLINE u64 calls_loops(volatile u64 *value) { return loops(value) + *value; }

static void runs(void *argument) {
    (void)argument;
    volatile u64 here = 1;
    here = calls_loops(&here) + 1;
}

static void waits_for_lock(void *argument) {
    add_to((u32 *)&ready, 1);
    lock(&taken, *(u32 *)argument);
}

static volatile u32 crashing;

// Goes on while the others stand still, and in one run ends the program meanwhile.
static void answers_nobody(void *argument) {
    (void)argument;
    bogo_host_spoil(NO_SIGNALS);
    add_to((u32 *)&ready, 1);
    while (!crashing) __asm__ volatile("" : : : "memory");
    call_sleep(100 * MILLISECOND, 0, 0, 0);
    if (bogo_host_argument() == 3) call_exit_process(0, 0, 0, 0);
    for (;;) __asm__ volatile("" : : : "memory");
}

static void crashes(void *argument) {
    (void)argument;
    crashing = 1;
    *(volatile u32 *)0x30 = 1;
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

static void crashes_soon(void *argument) {
    call_sleep(100 * MILLISECOND, 0, 0, 0);
    crashes(argument);
}

// The first thread returns while another one's crash is being reported.
static int returns_meanwhile(void) {
    // A new thread would get no signals either.
    if (!start(0, crashes_soon)) return 1;
    bogo_host_spoil(NO_SIGNALS);
    while (!crashing) __asm__ volatile("" : : : "memory");
    call_sleep(100 * MILLISECOND, 0, 0, 0);
    return 0;
}

HIDDEN int fixture_entry(u64 zero, u32 self) {
    (void)zero;
    if (bogo_host_argument() == 4) return returns_meanwhile();
    taken = self;
    if (!start(0, runs) || !start(1, waits_for_lock) || !start(2, answers_nobody) || !start(3, has_no_frames)) return 1;
    while (ready < 4) call_sleep(MILLISECOND, 0, 0, 0);
    call_sleep(100 * MILLISECOND, 0, 0, 0);
    switch (bogo_host_argument()) {
    case 1: bogo_host_spoil(THREAD_LIST); break;
    case 2: bogo_host_spoil(WAITS); break;
    }
    crashes(0);
    return 99;
}
