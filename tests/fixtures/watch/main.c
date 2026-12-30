// The host's watching for writes, as graphics uses it: two copies of the same memory must stay right while
// threads write to it, files are read into it, and it is taken away and given back. With 1 it jumps into
// watched memory, with 2 it crashes elsewhere while memory is watched, and with 3 it writes to its own code.
// Needs `bogo_host_watch`, which only our tests get. Writes are plain stores, since Android's translator
// can't do exclusive ones on read-only memory.
#define MEMORY_FUNCTIONS
#include "calls.h"

enum { SET_MODE, ADD, REMOVE, IS_CLEAN, ARM, PREPARE, VERIFIED, MISSED, FAULTS, MODE, PAGE };

#define MAX_PAGE 16384u
#define WRITTEN 24u
#define READ 4u
#define ALL (WRITTEN + READ)
#define WRITERS 2u
#define COPIES 2u
#define ROUNDS 100u
#define WRITES 200u

static u8 memory[(ALL + 1) * MAX_PAGE] __attribute__((aligned(MAX_PAGE)));
static u8 stacks[3][4096] __attribute__((aligned(16)));
static u32 handles[3];
static u64 page;
static u32 stop, trouble, ready;

static u64 last[WRITERS][WRITTEN];
static struct { u64 look[ALL], seen[WRITERS][WRITTEN]; } copies[COPIES];

static const char name[] = "rom:/folder/hello.txt";
static const char text[] = "Hello from a folder.\n";

static int start(u32 i, void (*entry)(void *)) {
    if (call_create_thread(&handles[i], entry, (void *)(u64)i, stacks[i] + sizeof stacks[i], 44, (s32)(i % 3))) return 0;
    return call_start_thread(handles[i], 0, 0, 0) == 0;
}

static int join(u32 count) {
    u32 index;
    for (u32 i = 0; i < count; i++) {
        if (call_wait(&index, &handles[i], 1, -1) != 0 || call_close(handles[i], 0, 0, 0) != 0) return 0;
    }
    return 1;
}

static u64 *slot(u64 p, u32 writer) { return (u64 *)(memory + p * page) + writer; }

static void writes(void *argument) {
    u32 me = (u32)(u64)argument;
    u64 random = 0x9e3779b97f4a7c15ul * (me + 1) + last[me][0];
    for (u32 i = 0; i < WRITES; i++) {
        random = random * 6364136223846793005ul + 1442695040888963407ul;
        u64 p = (random >> 32) % WRITTEN;
        *(volatile u64 *)slot(p, me) = ++last[me][p];
    }
}

static void read_once(s64 file, u8 *to) {
    if (bogo_file_read(file, 0, to, sizeof text - 1) != (s64)(sizeof text - 1)) add_to(&trouble, 1);
    for (u32 i = 0; i < sizeof text - 1; i++) if (to[i] != (u8)text[i]) { add_to(&trouble, 1); return; }
}

static void reads(void *argument) {
    (void)argument;
    s64 file = bogo_file_open(name, sizeof name - 1, 0);
    if (file < 0) { add_to(&trouble, 1); return; }
    for (u64 i = 0; !load(&stop); i++) read_once(file, memory + (WRITTEN + i % READ) * page + 64);
    bogo_file_close(file);
}

static void writes_on(void *argument) {
    u32 me = (u32)(u64)argument;
    for (u64 i = 0; !load(&stop); i++) *(volatile u64 *)slot((i + me * 3) % WRITTEN, me) = i;
}

static void spins(void *argument) {
    (void)argument;
    add_to(&ready, 1);
    for (;;) __asm__ volatile("" : : : "memory");
}

static void look(u32 c, u64 p) {
    u64 at = (u64)memory + p * page;
    if (bogo_host_watch(IS_CLEAN, at, page, copies[c].look[p])) return;
    copies[c].look[p] = bogo_host_watch(ARM, at, page, 0);
    if (p >= WRITTEN) return;
    for (u32 w = 0; w < WRITERS; w++) copies[c].seen[w][p] = *(volatile u64 *)slot(p, w);
}

static int one_page(void) {
    u64 at = (u64)memory;
    // Starts and ends inside pages. The whole ones are 1 and 2.
    bogo_host_watch(ADD, at + 128, 3 * page, 0);
    CHECK(!bogo_host_watch(IS_CLEAN, at + page, page, ~0ul));
    u64 number = bogo_host_watch(ARM, at + 128, 3 * page, 0);
    CHECK(number != 0 && bogo_host_watch(IS_CLEAN, at + page, 2 * page, number));
    CHECK(!bogo_host_watch(IS_CLEAN, at + 128, page, number));
    u64 faults = bogo_host_watch(FAULTS, 0, 0, 0);
    *(volatile u8 *)(at + 5) = 1;
    CHECK(bogo_host_watch(FAULTS, 0, 0, 0) == faults);
    *(volatile u8 *)(at + page + 5) = 1;
    *(volatile u8 *)(at + page + 6) = 1;
    CHECK(bogo_host_watch(FAULTS, 0, 0, 0) == faults + 1);
    CHECK(!bogo_host_watch(IS_CLEAN, at + page, page, number) && bogo_host_watch(IS_CLEAN, at + 2 * page, page, number));
    bogo_host_watch(REMOVE, at, 4 * page, 0);
    return 1;
}

// After each round nobody writes any more, so whatever a copy doesn't have then was missed.
static int copies_stay_right(void) {
    u64 faults = bogo_host_watch(FAULTS, 0, 0, 0);
    for (u32 round = 0; round < ROUNDS; round++) {
        bogo_host_watch(ADD, (u64)memory, ALL * page, 0);
        store(&stop, 0);
        CHECK(start(0, writes) && start(1, writes) && start(2, reads));
        for (u32 i = 0; i < 8; i++) {
            for (u32 c = 0; c < COPIES; c++) for (u64 p = 0; p < ALL; p++) look(c, p);
        }
        store(&stop, 1);
        CHECK(join(3) && load(&trouble) == 0);
        for (u32 c = 0; c < COPIES; c++) {
            for (u64 p = 0; p < WRITTEN; p++) {
                look(c, p);
                for (u32 w = 0; w < WRITERS; w++) CHECK(copies[c].seen[w][p] == last[w][p]);
            }
        }
        bogo_host_watch(REMOVE, (u64)memory, ALL * page, 0);
    }
    CHECK(bogo_host_watch(FAULTS, 0, 0, 0) > faults);
    return 1;
}

static int comes_and_goes(void) {
    store(&stop, 0);
    CHECK(start(0, writes_on) && start(1, writes_on) && start(2, reads));
    for (u32 round = 0; round < 1000; round++) {
        // Insert before a live interval, then cut a hole while both writers can fault.
        bogo_host_watch(ADD, (u64)memory + 8 * page, (ALL - 8) * page, 0);
        bogo_host_watch(ARM, (u64)memory + 8 * page, (ALL - 8) * page, 0);
        bogo_host_watch(ADD, (u64)memory, 8 * page, 0);
        bogo_host_watch(ARM, (u64)memory, ALL * page, 0);
        bogo_host_watch(REMOVE, (u64)memory + 3 * page, 2 * page, 0);
        bogo_host_watch(ADD, (u64)memory + 3 * page, 2 * page, 0);
        bogo_host_watch(ARM, (u64)memory, ALL * page, 0);
        if (round % 3 == 0) bogo_host_watch(PREPARE, (u64)memory, ALL * page, 0);
        if (round % 5 == 0) call_sleep(MILLISECOND / 10, 0, 0, 0);
        bogo_host_watch(REMOVE, (u64)memory, ALL * page, 0);
    }
    store(&stop, 1);
    CHECK(join(3) && load(&trouble) == 0);
    return 1;
}

HIDDEN int fixture_entry(void) {
    page = bogo_host_watch(PAGE, 0, 0, 0);
    CHECK(page == 4096 || page == 16384);
    bogo_host_watch(SET_MODE, 1, 0, 0);
    CHECK(bogo_host_watch(MODE, 0, 0, 0) == 1);

    u64 what = bogo_host_argument();
    if (what != 0) {
        *(volatile u32 *)memory = 0xd65f03c0u; // ret
        bogo_host_watch(ADD, (u64)memory, 2 * page, 0);
        CHECK(bogo_host_watch(ARM, (u64)memory, 2 * page, 0) != 0);
        CHECK(start(0, spins));
        while (load(&ready) == 0) call_sleep(MILLISECOND, 0, 0, 0);
        if (what == 1) ((void (*)(void))(u64)memory)();
        // So that the write below could be a late one, for all the host knows.
        bogo_host_watch(PREPARE, (u64)memory, page, 0);
        *(volatile u32 *)(what == 2 ? 0x30ul : (u64)&fixture_entry) = 1;
        return 9;
    }
    CHECK(one_page() && copies_stay_right() && comes_and_goes());
    CHECK(bogo_host_watch(MODE, 0, 0, 0) == 1);
    bogo_host_watch(SET_MODE, 2, 0, 0);
    bogo_host_watch(VERIFIED, 0x100000, 0, 0);
    call_print((u64)"watch: ok\n", 10, 0, 0);
    return 0;
}
