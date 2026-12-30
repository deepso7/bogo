// Tests host write-watching: interior whole-page alignment, hysteresis, multi-threaded writers with
// concurrent arming, concurrent pread into watched pages, removing a range while writers write,
// check-mode reporting, a wild jump into a watched page, and a real crash while ranges are watched.
// Needs `bogo_host_watch`, which only runs with --faults / files/faults provide.
#define MEMORY_FUNCTIONS
#include "calls.h"

enum {
    W_SET_MODE = 0, W_ADD = 1, W_REMOVE = 2, W_IS_CLEAN = 3, W_ARM = 4,
    W_PREPARE = 5, W_VERIFIED = 6, W_MISSED = 7, W_FAULTS = 8, W_MODE = 9, W_PAGE = 10,
};

#define MAX_PAGE 16384u
#define RACE_PAGES 24u
#define READ_PAGES 4u
#define REM_PAGES 8u
#define WRITERS 2u
#define RACE_ITERS 6000u

static u8 pool[(RACE_PAGES + READ_PAGES + 4) * MAX_PAGE] __attribute__((aligned(MAX_PAGE)));
static u8 rem_pool[REM_PAGES * MAX_PAGE] __attribute__((aligned(MAX_PAGE)));
static u8 stacks[4][4096] __attribute__((aligned(16)));
static u64 page_size;

static u64 expected[WRITERS][RACE_PAGES];
static u64 shadow[WRITERS][RACE_PAGES];
static u32 writers_done;
static u32 read_failed;
static u32 read_done;
static u32 rem_stop;
static u32 crash_ready;

static int start_thread(u32 i, void (*entry)(void *), void *arg) {
    static u32 handles[4];
    if (call_create_thread(&handles[i], entry, arg, stacks[i] + sizeof stacks[i], 44, (s32)(i % 3))) return 0;
    return call_start_thread(handles[i], 0, 0, 0) == 0;
}

static void race_writer(void *arg) {
    u32 id = (u32)(u64)arg;
    u64 st = 0x9e3779b97f4a7c15ul ^ (id + 1);
    for (u32 i = 0; i < RACE_ITERS; i++) {
        st = st * 6364136223846793005ul + 1442695040888963407ul;
        u64 p = (st >> 32) % RACE_PAGES;
        u64 v = ++expected[id][p];
        // Plain aligned store into watched page (no exclusives on watched pages so x86 translation works too).
        volatile u64 *slot = (volatile u64 *)(pool + (1 + p) * page_size + (u64)id * 8);
        *slot = v;
        __asm__ volatile("dmb ishst" : : : "memory");
    }
    add_to(&writers_done, 1);
}

static void file_reader(void *arg) {
    (void)arg;
    const char name[] = "rom:/folder/hello.txt";
    const char want[] = "Hello from a folder.\n";
    s64 fd = bogo_file_open(name, sizeof name - 1, 0);
    if (fd < 0) { add_to(&read_failed, 1); add_to(&read_done, 1); return; }
    for (u32 i = 0; i < 400; i++) {
        u8 *dst = pool + (1 + RACE_PAGES + (i % READ_PAGES)) * page_size;
        s64 n = bogo_file_read(fd, 0, dst, sizeof want - 1);
        if (n != (s64)(sizeof want - 1)) { add_to(&read_failed, 1); break; }
        for (u32 k = 0; k < sizeof want - 1; k++) {
            if (dst[k] != (u8)want[k]) { add_to(&read_failed, 1); break; }
        }
    }
    bogo_file_close(fd);
    add_to(&read_done, 1);
}

static void rem_writer(void *arg) {
    u32 id = (u32)(u64)arg;
    for (u32 i = 0; !load(&rem_stop); i++) {
        u64 p = (i + id * 3) % REM_PAGES;
        volatile u64 *slot = (volatile u64 *)(rem_pool + p * page_size + (u64)id * 8);
        *slot = i + 1;
    }
    add_to(&writers_done, 1);
}

static void spins(void *arg) {
    (void)arg;
    add_to(&crash_ready, 1);
    for (;;) __asm__ volatile("" : : : "memory");
}

static int test_basic_and_hysteresis(void) {
    // Misaligned span: interior whole pages start at pool + page_size.
    CHECK(bogo_host_watch(W_ADD, (u64)pool + 128, (RACE_PAGES + READ_PAGES + 1) * page_size + 512) == 1);
    u64 p1 = (u64)pool + page_size;
    u64 p2 = (u64)pool + 2 * page_size;
    CHECK(bogo_host_watch(W_IS_CLEAN, p1, page_size) == 0);
    // Boundary slice [pool + 128, p1) is never reported clean.
    CHECK(bogo_host_watch(W_ARM, (u64)pool + 128, 3 * page_size) == 0);
    CHECK(bogo_host_watch(W_IS_CLEAN, (u64)pool + 128, page_size) == 0);
    CHECK(bogo_host_watch(W_IS_CLEAN, p1, page_size) == 1);
    CHECK(bogo_host_watch(W_IS_CLEAN, p2, page_size) == 1);

    // First write faults once and dirties only p2.
    u64 f0 = bogo_host_watch(W_FAULTS, 0, 0, 0);
    *(volatile u8 *)(p2 + 5) = 0x42;
    CHECK(*(volatile u8 *)(p2 + 5) == 0x42);
    CHECK(bogo_host_watch(W_IS_CLEAN, p2, page_size) == 0);
    CHECK(bogo_host_watch(W_IS_CLEAN, p1, page_size) == 1);
    CHECK(bogo_host_watch(W_FAULTS, 0, 0, 0) == f0 + 1);

    // Second dirty round demotes p2 to hot -> stays RW, stops faulting.
    CHECK(bogo_host_watch(W_ARM, p2, page_size) == 1);
    *(volatile u8 *)(p2 + 6) = 0x43;
    CHECK(bogo_host_watch(W_FAULTS, 0, 0, 0) == f0 + 2);
    CHECK(bogo_host_watch(W_ARM, p2, page_size) == 0);
    CHECK(bogo_host_watch(W_IS_CLEAN, p2, page_size) == 0);
    *(volatile u8 *)(p2 + 7) = 0x44;
    CHECK(bogo_host_watch(W_FAULTS, 0, 0, 0) == f0 + 2);

    bogo_host_watch(W_REMOVE, (u64)pool + 128, (RACE_PAGES + READ_PAGES + 1) * page_size + 512);
    return 1;
}

static int test_mt_and_pread(void) {
    memset(pool, 0, sizeof pool);
    memset(expected, 0, sizeof expected);
    memset(shadow, 0, sizeof shadow);
    store(&writers_done, 0);
    store(&read_failed, 0);
    store(&read_done, 0);

    u64 base = (u64)pool + page_size;
    u64 total_pages = RACE_PAGES + READ_PAGES;
    CHECK(bogo_host_watch(W_ADD, base, total_pages * page_size) == 1);
    CHECK(bogo_host_watch(W_ARM, base, total_pages * page_size) == 1);

    CHECK(start_thread(0, race_writer, (void *)0));
    CHECK(start_thread(1, race_writer, (void *)1));
    CHECK(start_thread(2, file_reader, 0));

    while (load(&writers_done) < WRITERS || load(&read_done) == 0) {
        for (u64 p = 0; p < total_pages; p++) {
            u64 at = base + p * page_size;
            if (!bogo_host_watch(W_IS_CLEAN, at, page_size)) {
                bogo_host_watch(W_ARM, at, page_size);
                if (p < RACE_PAGES) {
                    __asm__ volatile("dmb ishld" : : : "memory");
                    for (u32 id = 0; id < WRITERS; id++) {
                        shadow[id][p] = *(volatile u64 *)(at + (u64)id * 8);
                    }
                }
            }
        }
    }
    // Final sweep: every page modified since our last arm must be non-clean.
    for (u64 p = 0; p < RACE_PAGES; p++) {
        u64 at = base + p * page_size;
        if (!bogo_host_watch(W_IS_CLEAN, at, page_size)) {
            for (u32 id = 0; id < WRITERS; id++) {
                shadow[id][p] = *(volatile u64 *)(at + (u64)id * 8);
            }
        }
    }
    CHECK(load(&read_failed) == 0);
    for (u64 p = 0; p < RACE_PAGES; p++) {
        for (u32 id = 0; id < WRITERS; id++) CHECK(shadow[id][p] == expected[id][p]);
    }
    bogo_host_watch(W_REMOVE, base, total_pages * page_size);
    return 1;
}

static int test_concurrent_remove(void) {
    store(&writers_done, 0);
    store(&rem_stop, 0);
    CHECK(start_thread(0, rem_writer, (void *)0));
    CHECK(start_thread(1, rem_writer, (void *)1));
    for (u32 r = 0; r < 20; r++) {
        CHECK(bogo_host_watch(W_ADD, (u64)rem_pool, REM_PAGES * page_size) == 1);
        bogo_host_watch(W_ARM, (u64)rem_pool, REM_PAGES * page_size);
        call_sleep(MILLISECOND, 0, 0, 0);
        bogo_host_watch(W_REMOVE, (u64)rem_pool, REM_PAGES * page_size);
    }
    store(&rem_stop, 1);
    while (load(&writers_done) < 2) call_sleep(MILLISECOND, 0, 0, 0);
    return 1;
}

HIDDEN int fixture_entry(void) {
    page_size = bogo_host_watch(W_PAGE, 0, 0, 0);
    CHECK(page_size == 4096 || page_size == 16384);
    CHECK(bogo_host_watch(W_SET_MODE, 1, 0, 0) == 1);

    u64 arg = bogo_host_argument();
    if (arg == 1) {
        // Wild jump into a watched PROT_READ page must crash, never loop.
        u64 target = (u64)pool + page_size;
        *(volatile u32 *)target = 0xd65f03c0u; // ret
        CHECK(bogo_host_watch(W_ADD, target, page_size) == 1);
        CHECK(bogo_host_watch(W_ARM, target, page_size) == 1);
        ((void (*)(void))target)();
        return 99;
    }
    if (arg == 2) {
        // Real crash while watched pages are armed and another thread runs.
        u64 target = (u64)pool + page_size;
        CHECK(bogo_host_watch(W_ADD, target, 2 * page_size) == 1);
        CHECK(bogo_host_watch(W_ARM, target, 2 * page_size) == 1);
        CHECK(start_thread(0, spins, 0));
        while (load(&crash_ready) == 0) call_sleep(MILLISECOND, 0, 0, 0);
        *(volatile u32 *)0x30 = 1;
        return 99;
    }

    if (!test_basic_and_hysteresis()) return 2;
    if (!test_mt_and_pread()) return 3;
    if (!test_concurrent_remove()) return 4;

    // Exercise check-mode summary in the report.
    CHECK(bogo_host_watch(W_SET_MODE, 2, 0, 0) == 1);
    bogo_host_watch(W_VERIFIED, 0x100000, 0, 0);
    call_print((u64)"watch: ok\n", 10, 0, 0);
    return 0;
}
