// Host functions called from two modules: arithmetic, callbacks, files and time. Needs `rom:/` from
// tests/fixtures/rom and an empty `save:/`. Returns 0, or the number of the first test that failed.
#define MEMORY_FUNCTIONS
#include "both.h"

#define NAME(text) text, sizeof text - 1

static int time(void) {
    u64 first = bogo_host_time();
    call_sleep(2 * MILLISECOND, 0, 0, 0);
    // After 2020 and before 2100.
    CHECK(first > 1577836800000000000 && first < 4102444800000000000);
    CHECK(bogo_host_time() - first >= 2 * MILLISECOND);
    return 1;
}

static u64 main_bounce(u64 value) { return value == 0 ? 2000 : bogo_host_call(sdk_bounce, value - 1) + 1; }

static int both_modules(void) {
    sdk_other = main_bounce;
    CHECK(sdk_print_line() == 0);
    CHECK(bogo_host_print("from main\n", 10) == 0);
    CHECK(sdk_add(3, 4) == 7 && bogo_host_add(5, 6) == 11 && sdk_add(-1ul, 2) == 1);
    CHECK(sdk_bounce(6) == 1006 && sdk_bounce(7) == 2007 && main_bounce(7) == 1007);
    CHECK(bogo_host_argument() == 0);
    return 1;
}

static u32 trouble;
static u8 stacks[4][4096] __attribute__((aligned(16)));

static void calls_both(void *argument) {
    u64 seed = (u64)argument;
    for (u64 i = 0; i < 1000; i++) {
        if (sdk_add(seed, i) != seed + i || bogo_host_add(i, seed) != seed + i) add_to(&trouble, 1);
        if (i % 50 == 0 && (sdk_bounce(5) != 2005 || main_bounce(5) != 1005)) add_to(&trouble, 1);
    }
}

static int from_threads(void) {
    u32 handles[4], index;
    for (u32 i = 0; i < 4; i++) {
        CHECK(call_create_thread(&handles[i], calls_both, (void *)(i * 1000ul), stacks[i + 0] + 4096, 44, (s32)i) == 0);
        CHECK(call_start_thread(handles[i], 0, 0, 0) == 0);
    }
    for (u32 i = 0; i < 4; i++) CHECK(call_wait(&index, &handles[i], 1, -1) == 0 && call_close(handles[i], 0, 0, 0) == 0);
    CHECK(trouble == 0);
    return 1;
}

static u64 spoils(u64 value) {
    __asm__ volatile("movi v0.16b, #1\n movi v7.16b, #1\n movi v31.16b, #1\n mov x9, #1\n mov x15, #1\n mov x18, #1\n"
                     : : : "v0", "v7", "v31", "x9", "x15", "x18");
    return value + 1;
}

// A callback may change registers that its caller doesn't expect a call to keep, but not the others.
static NOINLINE int registers(void) {
    register u64 x19 __asm__("x19") = 0x1919;
    register u64 x28 __asm__("x28") = 0x2828;
    register double d8 __asm__("d8") = 8.5;
    __asm__ volatile("" : "+r"(x19), "+r"(x28), "+w"(d8));
    u64 got = bogo_host_call(spoils, 41);
    __asm__ volatile("" : "+r"(x19), "+r"(x28), "+w"(d8));
    CHECK(got == 42 && x19 == 0x1919 && x28 == 0x2828 && d8 == 8.5);
    return 1;
}

static int same(const u8 *a, const char *b, u64 size) {
    for (u64 i = 0; i < size; i++) if (a[i] != (u8)b[i]) return 0;
    return 1;
}

static int reading(void) {
    u8 buffer[64];
    s64 file = bogo_file_open(NAME("rom:/folder/hello.txt"), 0);
    CHECK(file >= 0 && bogo_file_size(file) == 21);
    CHECK(bogo_file_read(file, 0, buffer, sizeof buffer) == 21 && same(buffer, "Hello from a folder.\n", 21));
    CHECK(bogo_file_read(file, 6, buffer, 4) == 4 && same(buffer, "from", 4));
    CHECK(bogo_file_read(file, 100, buffer, 4) == 0);
    CHECK(bogo_file_read(file, 0, (void *)8, 4) == -1);
    CHECK(bogo_file_read(file, 0, (void *)reading, 4) == -1);
    CHECK(bogo_file_read(file, 0, buffer, -1ul) == -1);
    CHECK(bogo_file_read(file, -1ul, buffer, 4) == -1);
    CHECK(bogo_file_write(file, 0, buffer, 4) == -1);
    CHECK(bogo_file_close(file) == 0 && bogo_file_close(file) == -1 && bogo_file_read(file, 0, buffer, 4) == -1);
    s64 again = bogo_file_open(NAME("rom:/folder/hello.txt"), 0);
    CHECK(again >= 0 && again != file && bogo_file_close(again) == 0);
    return 1;
}

static int no_escape(void) {
#define REFUSED(text) CHECK(bogo_file_open(NAME(text), 0) == -1)
    REFUSED("rom:/missing");
    REFUSED("rom:/folder");
    REFUSED("rom:/");
    REFUSED("rom:/../fixtures.txt");
    REFUSED("rom:/folder/../../secret.txt");
    REFUSED("rom:/folder/./hello.txt");
    REFUSED("rom://etc/passwd");
    REFUSED("rom:/link.txt");
    REFUSED("rom:/linked/secret.txt");
    REFUSED("/etc/passwd");
    REFUSED("etc/passwd");
    REFUSED("save:/../rom/folder/hello.txt");
    REFUSED("rom:/folder/hello.txt\0");
    REFUSED("rom:/folder\\hello.txt");
    REFUSED("rom:/\xff\xfe");
    CHECK(bogo_file_open(NAME("rom:/new.txt"), 1) == -1);
    CHECK(bogo_file_open(NAME("rom:/folder/hello.txt"), 1) == -1);
    CHECK(bogo_file_open((const char *)8, 10, 0) == -1 && bogo_file_open("rom:/x", 1ul << 40, 0) == -1);
    return 1;
}

static int saving(void) {
    u8 buffer[16];
    s64 file = bogo_file_open(NAME("save:/slot.bin"), 1);
    CHECK(file >= 0 && bogo_file_write(file, 0, "abcdef", 6) == 6 && bogo_file_write(file, 2, "XY", 2) == 2);
    CHECK(bogo_file_read(file, 0, buffer, 4) == -1 && bogo_file_close(file) == 0);
    file = bogo_file_open(NAME("save:/slot.bin"), 0);
    CHECK(file >= 0 && bogo_file_read(file, 0, buffer, 16) == 6 && same(buffer, "abXYef", 6) && bogo_file_close(file) == 0);
    // More files than there are places. The ones that fit still work.
    s64 many[70];
    u32 opened = 0;
    for (u32 i = 0; i < 70; i++) opened += (many[i] = bogo_file_open(NAME("save:/slot.bin"), 0)) >= 0;
    CHECK(opened == 64 && many[63] >= 0 && many[64] == -1);
    for (u32 i = 0; i < 64; i++) CHECK(bogo_file_size(many[i]) == 6 && bogo_file_close(many[i]) == 0);
    return 1;
}

HIDDEN int fixture_entry(void) {
    static int (*volatile const tests[])(void) = {time, both_modules, from_threads, registers, reading, no_escape, saving};
    for (u32 i = 0; i < sizeof tests / sizeof *tests; i++)
        if (!tests[i]()) return (int)i + 1;
    return 0;
}
