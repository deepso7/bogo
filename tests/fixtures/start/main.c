// A program that starts at `nnMain`, as those made with the Switch's SDK do. What `nnMain` returns
// means nothing, so it says how it went. The argument 1 saves until something kills the program, 2
// checks what that left, 3 says what the controller does, and 4 saves five times a second. 5 and 6 are 1 and
// 2 with a big save. 7 and 8 time a big and a full one. 9 fills the disk, which must be a small one made for
// that, and 10 checks what that left. 11 commits without files to spare. 12 is the first start of a program with an
// old SDK, and 13 any later one.
#define MEMORY_FUNCTIONS
#include "both.h"
#include "older.h"
#include "big.h"
#include "model.h"

HIDDEN void _init(void) { sdk_note('m'); }

static int is(const char *a, const char *b) {
    for (; *a && *a == *b; a++, b++) {}
    return *a == *b;
}

static int started(void) {
    s32 priority;
    u64 mine, given;
    CHECK(is(sdk_notes(), "abcdefghms"));
    CHECK(sdk_main_thread() != 0 && call_get_priority(&priority, (u32)sdk_main_thread()) == 0 && priority == 44);
    CHECK(call_thread_id(&mine, CURRENT_THREAD) == 0 && call_thread_id(&given, (u32)sdk_main_thread()) == 0 && mine == given);
    CHECK(sdk_count() == 1 && is(sdk_texts()[0], "game") && sdk_texts()[1] == 0);
    return 1;
}

static int replaced(void) {
    CHECK(bogo_replaced(5) == 1005);
    CHECK(sdk_calls_replaced(5) == 1006);
    CHECK(sdk_finds_replaced()(6) == 1006);
    CHECK(sdk_neighbour(5) == 25);
    return 1;
}

EXPORT void nnMain(void) {
    begun = ticks();
    u64 what = bogo_host_argument();
    if (what == 1 || what == 4) { save_until_killed(what == 4 ? 200 * MILLISECOND : 0); return; }
    if (what == 2) { check_killed_save(); return; }
    if (what == 3) { watch(); return; }
    if (what == 5) { save_big_until_killed(); return; }
    if (what == 6) { check_big_save(); return; }
    if (what == 7 || what == 8) { time_big_save(what == 8); return; }
    if (what == 9) { fill(); return; }
    if (what == 10) { check_filled(); return; }
    if (what == 11) { commit_without_files(); return; }
    if (what == 12 || what == 13) {
        if (get_ready() == 0 && old_save(what == 12)) call_print((u64)"saved well\n", 11, 0, 0);
        return;
    }
    if (what >= 100) {
        dice += what * 0x9e3779b97f4a7c15ul;
        if (get_ready() == 0 && each_change() && random_work(3000)) call_print((u64)"worked well\n", 12, 0, 0);
        return;
    }
    if (started() && replaced() && get_ready() == 0 && user_and_rom() && saves() && one_mount_for_each_call() && each_change() && random_work(200) && applet_and_pad() && sound() && rarer() && online_library() && others() && newer() && older()) call_print((u64)"started well\n", 13, 0, 0);
}

// Offset 0 of the module, where a program without `nnMain` would start.
HIDDEN int fixture_entry(void) { return 99; }
