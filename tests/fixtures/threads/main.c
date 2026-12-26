// Threads, locks, condition variables, events, timeouts and address waits. Returns 0, or the number
// of the first test that failed, or 99 if the machine was too busy to judge the loops that read the clock.
#define MEMORY_FUNCTIONS
#include "sync.h"

#define MAX 8
#define SMALL_STACK 4096
#define PRIORITY 44

struct thread {
    u32 handle;
    u32 number;
    void *argument;
};

static u8 stacks[MAX][SMALL_STACK] __attribute__((aligned(4096)));
static struct thread threads[MAX];
static u32 main_handle;

static u32 self(void) {
    struct thread *t;
    __asm__ volatile("mrs %0, tpidr_el0" : "=r"(t));
    return t ? t->handle : main_handle;
}

static void set_self(struct thread *t) { __asm__ volatile("msr tpidr_el0, %0" : : "r"(t)); }

static int start_at(u32 i, void (*entry)(void *), void *argument, s32 priority) {
    threads[i].number = i;
    threads[i].argument = argument;
    if (call_create_thread(&threads[i].handle, entry, &threads[i], stacks[i] + SMALL_STACK, priority, (s32)(i % 4))) return 0;
    return call_start_thread(threads[i].handle, 0, 0, 0) == 0;
}

static int start(u32 i, void (*entry)(void *), void *argument) { return start_at(i, entry, argument, PRIORITY); }

// Waits for the first `count` threads to exit and closes their handles.
static int join(u32 count) {
    u32 index;
    for (u32 i = 0; i < count; i++) {
        if (call_wait(&index, &threads[i].handle, 1, -1) != 0 || index != 0) return 0;
        if (call_close(threads[i].handle, 0, 0, 0) != 0) return 0;
    }
    return 1;
}

static void does_nothing(void *t) { (void)t; }

static int creation(void) {
    u32 handle, second, index;
    u64 id, other;
    void *top = stacks[0] + SMALL_STACK;
    CHECK(call_create_thread(&handle, does_nothing, 0, top, 64, 0) == INVALID_PRIORITY);
    CHECK(call_create_thread(&handle, does_nothing, 0, top, -1, 0) == INVALID_PRIORITY);
    CHECK(call_create_thread(&handle, does_nothing, 0, top, PRIORITY, 4) == INVALID_CORE);
    CHECK(call_create_thread(&handle, does_nothing, 0, top, PRIORITY, -2) == 0);
    CHECK(handle != 0 && (handle & 0xc0000000) == 0);
    CHECK(call_thread_id(&id, handle) == 0 && call_thread_id(&other, CURRENT_THREAD) == 0 && id != other);
    // It hasn't run, so it hasn't exited.
    CHECK(call_wait(&index, &handle, 1, 0) == TIMED_OUT);
    CHECK(call_start_thread(handle, 0, 0, 0) == 0);
    CHECK(call_start_thread(handle, 0, 0, 0) == INVALID_STATE);
    CHECK(call_wait(&index, &handle, 1, -1) == 0);
    CHECK(call_start_thread(handle, 0, 0, 0) == INVALID_STATE);
    CHECK(call_close(handle, 0, 0, 0) == 0);
    CHECK(call_close(handle, 0, 0, 0) == INVALID_HANDLE);
    CHECK(call_start_thread(handle, 0, 0, 0) == INVALID_HANDLE);
    CHECK(call_create_thread(&second, does_nothing, 0, top, PRIORITY, 0) == 0);
    CHECK(second != handle);
    // Closing the handle of a thread that never ran frees it.
    CHECK(call_close(second, 0, 0, 0) == 0);
    CHECK(call_close(CURRENT_THREAD, 0, 0, 0) == INVALID_HANDLE);
    return 1;
}

static int properties(void) {
    s32 priority, core;
    u64 mask;
    CHECK(call_get_priority(&priority, CURRENT_THREAD) == 0 && priority == PRIORITY);
    CHECK(call_set_priority(CURRENT_THREAD, 30, 0, 0) == 0);
    CHECK(call_get_priority(&priority, main_handle) == 0 && priority == 30);
    CHECK(call_set_priority(CURRENT_THREAD, 64, 0, 0) == INVALID_PRIORITY);
    CHECK(call_set_priority(0x1234, 30, 0, 0) == INVALID_HANDLE);
    CHECK(call_set_priority(CURRENT_THREAD, PRIORITY, 0, 0) == 0);
    CHECK(call_get_core_mask(&core, &mask, CURRENT_THREAD) == 0 && core == 0 && mask == 1);
    CHECK(call_set_core_mask(CURRENT_THREAD, 2, 0xc, 0) == 0);
    CHECK(call_get_core_mask(&core, &mask, CURRENT_THREAD) == 0 && core == 2 && mask == 0xc);
    CHECK(call_processor(0, 0, 0, 0) == 2);
    CHECK(call_set_core_mask(CURRENT_THREAD, 1, 0xc, 0) == INVALID_COMBINATION);
    CHECK(call_set_core_mask(CURRENT_THREAD, 0, 0x10, 0) == INVALID_CORE);
    CHECK(call_set_core_mask(CURRENT_THREAD, (u32)-2, 0, 0) == 0);
    CHECK(call_processor(0, 0, 0, 0) == 0);
    return 1;
}

#define ROUNDS 2000
static u32 mutex, key, other_key, trouble;
static volatile u64 plain_counter;

static void counts(void *argument) {
    set_self(argument);
    u32 me = self();
    for (u32 i = 0; i < ROUNDS; i++) {
        lock(&mutex, me);
        u64 before = plain_counter;
        // Gives the others a chance to break in.
        if (i % 64 == 0) call_sleep(0, 0, 0, 0);
        plain_counter = before + 1;
        unlock(&mutex, me);
    }
    if (self() != me) add_to(&trouble, 1);
}

static int contention(void) {
    plain_counter = 0;
    for (u32 i = 0; i < MAX; i++) CHECK(start(i, counts, 0));
    CHECK(join(MAX));
    CHECK(plain_counter == MAX * ROUNDS);
    CHECK(mutex == 0 && sdk_calls_failed == 0 && trouble == 0);
    return 1;
}

#define ITEMS 500
#define QUEUE 4
static u32 queue[QUEUE], queued, taken;
static u64 total;

static void produces(void *argument) {
    set_self(argument);
    u32 me = self();
    for (u32 i = 1; i <= ITEMS; i++) {
        lock(&mutex, me);
        while (queued == QUEUE) wait_on(&other_key, &mutex, me, -1);
        queue[queued++] = i;
        wake(&key, 1);
        unlock(&mutex, me);
    }
}

static void consumes(void *argument) {
    set_self(argument);
    u32 me = self();
    for (u32 i = 0; i < ITEMS; i++) {
        lock(&mutex, me);
        while (queued == 0) wait_on(&key, &mutex, me, -1);
        total += queue[--queued];
        taken++;
        wake(&other_key, 1);
        unlock(&mutex, me);
    }
}

static int conditions(void) {
    total = taken = queued = 0;
    for (u32 i = 0; i < MAX; i++) CHECK(start(i, i % 2 ? consumes : produces, 0));
    CHECK(join(MAX));
    CHECK(taken == MAX / 2 * ITEMS && total == (u64)MAX / 2 * ITEMS * (ITEMS + 1) / 2);
    CHECK(mutex == 0 && queued == 0 && sdk_calls_failed == 0);
    return 1;
}

static u32 waiting, woken, order[MAX];

static void waits_its_turn(void *argument) {
    struct thread *t = argument;
    set_self(t);
    lock(&mutex, t->handle);
    waiting++;
    wait_on(&key, &mutex, t->handle, -1);
    order[woken++] = t->number;
    unlock(&mutex, t->handle);
}

static void until(u32 *value, u32 wanted) {
    for (;;) {
        lock(&mutex, main_handle);
        u32 now = *value;
        unlock(&mutex, main_handle);
        if (now == wanted) return;
        call_sleep(MILLISECOND / 10, 0, 0, 0);
    }
}

static int wake_order(void) {
    waiting = woken = 0;
    // Later threads matter more, so they wake first.
    for (u32 i = 0; i < 4; i++) CHECK(start_at(i, waits_its_turn, 0, 50 - (s32)i));
    until(&waiting, 4);
    for (u32 i = 0; i < 3; i++) {
        CHECK(load(&key) == 1);
        wake(&key, 1);
        until(&woken, i + 1);
        CHECK(order[i] == 3 - i);
    }
    // Everybody at once.
    CHECK(start_at(4, waits_its_turn, 0, 20));
    until(&waiting, 5);
    wake(&key, -1);
    CHECK(join(5));
    CHECK(woken == 5 && load(&key) == 0);
    return 1;
}

static int timeouts(void) {
    u32 index = 77, writer, reader;
    lock(&mutex, main_handle);
    u64 before = ticks();
    CHECK(wait_on(&key, &mutex, main_handle, 5 * MILLISECOND) == TIMED_OUT);
    CHECK(ticks() - before >= 5 * TICKS_PER_MILLISECOND);
    CHECK(mutex == main_handle);
    unlock(&mutex, main_handle);
    CHECK(call_wait_key((u64)&mutex + 1, (u64)&key, main_handle, 0) == INVALID_ADDRESS);
    CHECK(call_wait_key((u64)&mutex, 8, main_handle, 0) == INVALID_CURRENT_MEMORY);

    CHECK(call_create_event(&writer, &reader) == 0);
    before = ticks();
    CHECK(call_wait(&index, &reader, 1, 5 * MILLISECOND) == TIMED_OUT);
    CHECK(ticks() - before >= 5 * TICKS_PER_MILLISECOND);
    before = ticks();
    CHECK(call_wait(&index, 0, 0, 2 * MILLISECOND) == TIMED_OUT);
    CHECK(ticks() - before >= 2 * TICKS_PER_MILLISECOND);
    before = ticks();
    call_sleep(3 * MILLISECOND, 0, 0, 0);
    CHECK(ticks() - before >= 3 * TICKS_PER_MILLISECOND);
    CHECK(call_close(writer, 0, 0, 0) == 0 && call_close(reader, 0, 0, 0) == 0);
    return 1;
}

static u32 ping[2], pong[2];

static void answers(void *argument) {
    set_self(argument);
    u32 index;
    for (u32 i = 0; i < 1000; i++) {
        if (call_wait(&index, &ping[1], 1, -1) || call_reset_signal(ping[1], 0, 0, 0)) add_to(&trouble, 1);
        if (call_signal_event(pong[0], 0, 0, 0)) add_to(&trouble, 1);
    }
}

static int events(void) {
    u32 index = 0;
    CHECK(call_create_event(&ping[0], &ping[1]) == 0 && call_create_event(&pong[0], &pong[1]) == 0);
    u32 both[2] = {pong[1], ping[1]};
    CHECK(call_wait(&index, both, 2, 0) == TIMED_OUT);
    CHECK(call_signal_event(ping[1], 0, 0, 0) == INVALID_HANDLE);
    CHECK(call_reset_signal(ping[0], 0, 0, 0) == INVALID_HANDLE);
    CHECK(call_reset_signal(ping[1], 0, 0, 0) == INVALID_STATE);
    CHECK(call_signal_event(ping[0], 0, 0, 0) == 0);
    // It stays signaled until it is reset.
    CHECK(call_wait(&index, both, 2, 0) == 0 && index == 1);
    CHECK(call_wait(&index, both, 2, -1) == 0 && index == 1);
    CHECK(call_reset_signal(ping[1], 0, 0, 0) == 0);
    CHECK(call_wait(&index, both, 2, 0) == TIMED_OUT);
    CHECK(call_signal_event(ping[0], 0, 0, 0) == 0 && call_clear_event(ping[0], 0, 0, 0) == 0);
    CHECK(call_wait(&index, both, 2, 0) == TIMED_OUT);
    CHECK(call_wait(&index, &ping[0], 1, 0) == INVALID_HANDLE);
    CHECK(call_wait(&index, both, 65, 0) == OUT_OF_RANGE);
    CHECK(call_wait(&index, (u32 *)16, 1, 0) == INVALID_POINTER);
    u32 current = CURRENT_THREAD;
    CHECK(call_wait(&index, &current, 1, 0) == INVALID_HANDLE);

    trouble = 0;
    CHECK(start(0, answers, 0));
    for (u32 i = 0; i < 1000; i++) {
        CHECK(call_signal_event(ping[0], 0, 0, 0) == 0);
        CHECK(call_wait(&index, &pong[1], 1, -1) == 0);
        CHECK(call_reset_signal(pong[1], 0, 0, 0) == 0);
    }
    CHECK(join(1) && trouble == 0);
    for (u32 i = 0; i < 2; i++) CHECK(call_close(ping[i], 0, 0, 0) == 0 && call_close(pong[i], 0, 0, 0) == 0);
    return 1;
}

static u32 cancel_result;

static void gets_cancelled(void *argument) {
    set_self(argument);
    u32 index;
    cancel_result = call_wait(&index, 0, 0, -1);
}

static int cancelling(void) {
    u32 index;
    CHECK(start(0, gets_cancelled, 0));
    CHECK(call_cancel(threads[0].handle, 0, 0, 0) == 0);
    CHECK(join(1) && cancel_result == CANCELLED);
    // Without a wait in progress, the next one is cancelled, once.
    CHECK(call_cancel(CURRENT_THREAD, 0, 0, 0) == 0);
    CHECK(call_wait(&index, 0, 0, MILLISECOND) == CANCELLED);
    CHECK(call_wait(&index, 0, 0, MILLISECOND) == TIMED_OUT);
    CHECK(call_cancel(0x1234, 0, 0, 0) == INVALID_HANDLE);
    return 1;
}

static u32 slots;

// A semaphore: takes one, or waits until there is one.
static void takes_slots(void *argument) {
    set_self(argument);
    for (u32 i = 0; i < 500; i++) {
        for (;;) {
            u32 seen = load(&slots);
            if (seen != 0) {
                if (swap_if(&slots, seen, seen - 1) == seen) break;
                continue;
            }
            u32 result = call_wait_address((u64)&slots, 2, 0, (u64)-1l);
            if (result != 0 && result != INVALID_STATE) add_to(&trouble, 1);
        }
    }
}

static int address_waits(void) {
    enum { LESS, DECREMENT, EQUAL };
    u32 word = 5;
    CHECK(call_wait_address((u64)&word, EQUAL, 4, 0) == INVALID_STATE);
    CHECK(call_wait_address((u64)&word, EQUAL, 5, 0) == TIMED_OUT);
    CHECK(call_wait_address((u64)&word, EQUAL, 5, 2 * MILLISECOND) == TIMED_OUT);
    CHECK(call_wait_address((u64)&word, LESS, 5, 0) == INVALID_STATE);
    CHECK(call_wait_address((u64)&word, LESS, 6, 0) == TIMED_OUT && load(&word) == 5);
    CHECK(call_wait_address((u64)&word, DECREMENT, 6, 0) == TIMED_OUT && load(&word) == 4);
    CHECK(call_wait_address((u64)&word, DECREMENT, 4, 0) == INVALID_STATE && load(&word) == 4);
    CHECK(call_wait_address((u64)&word, 3, 4, 0) == INVALID_ENUM);
    CHECK(call_wait_address((u64)&word + 2, EQUAL, 4, 0) == INVALID_ADDRESS);
    CHECK(call_wait_address(0x1000, EQUAL, 4, 0) == INVALID_CURRENT_MEMORY);
    CHECK(call_signal_address((u64)&word, 1, 9, 1) == INVALID_STATE && load(&word) == 4);
    CHECK(call_signal_address((u64)&word, 1, 4, 1) == 0 && load(&word) == 5);
    // Nobody waits, so the count goes up.
    CHECK(call_signal_address((u64)&word, 2, 5, 1) == 0 && load(&word) == 6);

    slots = trouble = 0;
    for (u32 i = 0; i < 4; i++) CHECK(start(i, takes_slots, 0));
    for (u32 i = 0; i < 4 * 500; i++) {
        add_to(&slots, 1);
        CHECK(call_signal_address((u64)&slots, 0, 0, 1) == 0);
    }
    CHECK(join(4) && slots == 0 && trouble == 0);
    return 1;
}

static u64 deep(u64 value) { return value == 0 ? 100 : bogo_host_call(deep, value - 1) + sdk_step(0); }

// 4 KB of stack, host functions that need far more, and calls back into the program.
static void runs_deep(void *argument) {
    struct thread *t = argument;
    set_self(t);
    static const char name[] = "rom:/no/such/file";
    for (u32 i = 0; i < 200; i++) {
        if (bogo_host_call(deep, 4) != 104) add_to(&trouble, 1);
        if (bogo_file_open(name, sizeof name - 1, 0) != -1) add_to(&trouble, 1);
        if (sdk_step(i) != i + 1) add_to(&trouble, 1);
    }
    if (self() != t->handle) add_to(&trouble, 1);
}

static u64 exits(u64 value) {
    call_exit_thread(0, 0, 0, 0);
    add_to(&trouble, 1);
    return value;
}

// ExitThread from inside two host functions.
static u64 exits_deeper(u64 value) { return bogo_host_call(exits, value); }

static void leaves_early(void *argument) {
    set_self(argument);
    bogo_host_call(exits_deeper, 1);
    add_to(&trouble, 1);
}

static int small_stacks(void) {
    trouble = 0;
    for (u32 i = 0; i < MAX; i++) CHECK(start(i, i % 2 ? leaves_early : runs_deep, 0));
    CHECK(join(MAX) && trouble == 0);
    return 1;
}

static u64 regions[MAX];

static void notes_region(void *argument) {
    struct thread *t = argument;
    set_self(t);
    u64 at;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(at));
    regions[t->number] = at;
    for (u32 i = 0; i < 32; i++) if (((u64 *)at)[i] != 0) add_to(&trouble, 1);
    for (u32 i = 0; i < 32; i++) ((volatile u64 *)at)[i] = t->number + 1;
    call_sleep(MILLISECOND, 0, 0, 0);
    for (u32 i = 0; i < 32; i++) if (((volatile u64 *)at)[i] != t->number + 1) add_to(&trouble, 1);
}

// Threads that read the clock often. One that only waits should sleep, and one that works must not.

// Bogo may take 4 ms until it looks at a loop again, so a piece mustn't be much shorter.
#define PIECE (10 * TICKS_PER_MILLISECOND)
#define LONG_GAP (TICKS_PER_MILLISECOND / 20)
// Before a sleep bogo stops the clock for a few reads, for up to 0.2 ms. That is no sleep, though the clock jumps then.
#define SLEEP_GAP (TICKS_PER_MILLISECOND / 5)
struct job { u32 rounds, result; };
static struct job jobs[64];
static u32 spin_lock, next_job;
static u64 times[4], lost, last_read, long_gap;
static volatile float due_in;
static volatile u32 comparing;

// In a comparison, a call in each round. After any call bogo starts anew to see whether a thread only waits, so it
// never makes this one sleep. This one does nothing and takes no lock.
static void maybe_call(void) { if (comparing) bogo_host_add(0, 0); }

// The time between two reads that one job can't explain.
static u64 read_and_note(void) {
    u64 now = read_clock();
    if (now - last_read > long_gap) lost += now - last_read;
    last_read = now;
    maybe_call();
    return now;
}

__attribute__((noinline)) static void run_job(struct job *j) {
    u32 x = j->result;
    for (u32 i = 0; i < j->rounds; i++) x = x * 1664525 + 1013904223;
    j->result = x;
}

// The main loop of a game: it adds up time until a frame is due.
static void waits_by_clock(u64 end) {
    u32 before = (u32)(read_clock() * 10 / 192 / 1000);
    due_in = 0;
    while (read_and_note() < end) {
        u32 now = (u32)(read_clock() * 10 / 192 / 1000);
        due_in += (float)(now - before) * 0.001f;
        before = now;
    }
}

// A profiler around jobs from a queue. Everything is in memory.
static void times_jobs(u64 end) {
    for (;;) {
        u64 before = read_and_note();
        if (before >= end) return;
        run_job(&jobs[add_to(&next_job, 1) % 64]);
        times[next_job % 4] += read_clock() - before;
    }
}

// Work on the same thing until the time is up.
static void works_until(u64 end) { while (read_and_note() < end) run_job(&jobs[0]); }

static void locks_and_unlocks(u64 end) {
    for (;;) {
        while (swap_if(&spin_lock, 0, 1) != 0) if (read_and_note() >= end) return;
        run_job(&jobs[1]);
        store(&spin_lock, 0);
        if (read_and_note() >= end) return;
    }
}

static void also_locks(void *argument) {
    set_self(argument);
    u64 end = read_clock() + PIECE;
    while (read_clock() < end) {
        maybe_call();
        while (swap_if(&spin_lock, 0, 1) != 0) {
            if (read_clock() >= end) return;
            maybe_call();
        }
        run_job(&jobs[2]);
        store(&spin_lock, 0);
    }
}

#define MOST_PAIRS 100
#define ENOUGH 8
static u8 losses[2][MOST_PAIRS];
static u32 not_judged;

// Which part of 100 of one piece was lost.
static u32 lost_in(void (*loop)(u64 end), u32 compare) {
    comparing = compare;
    long_gap = loop == waits_by_clock ? SLEEP_GAP : LONG_GAP;
    bogo_host_add(0, 0);
    if (loop == locks_and_unlocks && !start(0, also_locks, 0)) add_to(&trouble, 1);
    u64 begin = last_read = read_clock();
    lost = 0;
    loop(begin + PIECE);
    u32 part = (u32)(lost * 100 / (read_clock() - begin));
    if (loop == locks_and_unlocks && !join(1)) add_to(&trouble, 1);
    store(&spin_lock, 0);
    return part;
}

static u32 put_text(char *out, u32 n, const char *text) {
    while (*text) out[n++] = *text++;
    return n;
}

static u32 put_number(char *out, u32 n, u32 value) {
    u32 digits = 1;
    while (value / digits >= 10) digits *= 10;
    for (; digits; digits /= 10) out[n++] = (char)('0' + value / digits % 10);
    return n;
}

static void say_losses(const char *name, const char *problem, u32 pairs) {
    static char out[1024];
    u32 n = put_text(out, put_text(out, put_text(out, 0, "clock loops: "), name), problem);
    out[n++] = '\n';
    call_print((u64)out, n, 0, 0);
    for (u32 side = 0; side < 2; side++) {
        n = put_text(out, 0, side ? "  lost of 100, with a call in each round:" : "  lost of 100, as it is:");
        for (u32 i = 0; i < pairs; i++) {
            out[n++] = ' ';
            n = put_number(out, n, losses[side][i]);
        }
        out[n++] = '\n';
        call_print((u64)out, n, 0, 0);
    }
}

// Whether bogo leaves a loop that works alone, or makes one that waits sleep. A busy machine takes time from any
// loop, so pieces of it take turns with pieces that have a call in each round and are the same otherwise.
//
// A loop that works must lose less than `limit` of 100 in one piece: a sleep of bogo's would be in all of them.
// The comparison can't excuse a loss. What else bogo might do to a thread, at each read or at any time, slows both
// loops, and then nothing is judged. That fails too, if it stays so when tests/common.sh runs this again. Only the
// words would blame the machine, so on one that isn't busy they mean bogo.
//
// A loop that waits must sleep in nearly every pair whose comparison shows that the machine took nothing.
static int is_right(const char *name, void (*loop)(u64 end), u32 limit) {
    int waits = loop == waits_by_clock;
    u32 clean = 0, slept = 0, pairs = 0;
    while (pairs < MOST_PAIRS && !(waits && clean == ENOUGH)) {
        for (u32 k = 0; k < 2; k++) losses[(pairs + k) % 2][pairs] = (u8)lost_in(loop, (pairs + k) % 2);
        u32 as_it_is = losses[0][pairs], compared = losses[1][pairs];
        pairs++;
        if (!waits && as_it_is < limit) return 1;
        clean += compared < limit;
        slept += compared < limit && as_it_is > 50;
    }
    if (waits && clean == ENOUGH && slept >= ENOUGH - 1) return 1;
    // By chance, a loop that nobody slows down looks slow beside so many clean ones once in a thousand times.
    if (clean >= ENOUGH) {
        say_losses(name, waits ? " doesn't sleep" : " is slowed down by bogo", pairs);
        return 0;
    }
    say_losses(name, " not judged, as the machine is too busy", pairs);
    not_judged++;
    return 1;
}

static int clock_loops(void) {
    trouble = 0;
    for (u32 i = 0; i < 64; i++) jobs[i].rounds = 50 + i * 8;
    CHECK(is_right("waiting for a time", waits_by_clock, 10));
    CHECK(is_right("jobs with a profiler", times_jobs, 10));
    CHECK(is_right("work until a deadline", works_until, 10));
    jobs[0].rounds = 1;
    CHECK(is_right("little work until a deadline", works_until, 10));
    CHECK(is_right("a contested spin lock", locks_and_unlocks, 20));
    CHECK(trouble == 0);
    return 1;
}

static int thread_local_regions(void) {
    trouble = 0;
    // Twice, so that the second round reuses the first one's memory and must find it clear.
    for (u32 round = 0; round < 2; round++) {
        for (u32 i = 0; i < MAX; i++) CHECK(start(i, notes_region, 0));
        CHECK(join(MAX) && trouble == 0);
        for (u32 i = 0; i < MAX; i++)
            for (u32 j = 0; j < i; j++) CHECK(regions[i] != regions[j]);
    }
    return 1;
}

// More threads, one after another, than can exist at once.
static int many_threads(void) {
    for (u32 i = 0; i < 300; i++) CHECK(start(0, does_nothing, 0) && join(1));
    return 1;
}

static u32 free_lock, mark, about_to_wait, enough;

static void waits_again_and_again(void *argument) {
    set_self(argument);
    u32 me = self();
    for (u32 round = 1;; round++) {
        lock(&free_lock, me);
        if (load(&enough)) break;
        store(&about_to_wait, round);
        wait_on(&mark, &free_lock, me, -1);
        unlock(&free_lock, me);
    }
    unlock(&free_lock, me);
}

// A thread that waits on a condition variable must be marked there before its lock is free. Whoever takes the lock
// then would otherwise see nobody waiting, and never wake it. Programs rarely hang from that, so this looks for the
// moment itself: the lock is free, and there is no mark yet.
static int marked_before_unlocked(void) {
    u32 missed = 0;
    enough = about_to_wait = 0;
    CHECK(start(0, waits_again_and_again, 0));
    u64 end = read_clock() + 300 * TICKS_PER_MILLISECOND;
    for (u32 round = 1; !enough; round++) {
        // It has the lock when it says so, and only its wait frees it.
        while (load(&about_to_wait) != round) {}
        while (load(&free_lock) != 0) {}
        if (load(&mark) == 0) missed++;
        // It is woken in any case, so nothing hangs.
        while (load(&mark) == 0) {}
        if (read_clock() >= end || missed) store(&enough, 1);
        wake(&mark, 1);
    }
    CHECK(join(1));
    CHECK(missed == 0);
    return 1;
}

HIDDEN int fixture_entry(u64 zero, u32 handle) {
    static int (*volatile const tests[])(void) = {
        creation, properties, contention, conditions, wake_order, timeouts, events,
        cancelling, address_waits, small_stacks, thread_local_regions, clock_loops, many_threads, marked_before_unlocked,
    };
    main_handle = handle;
    if (zero != 0) return 100;
    for (u32 i = 0; i < sizeof tests / sizeof *tests; i++)
        if (!tests[i]()) return (int)i + 1;
    return not_judged ? 99 : 0;
}
