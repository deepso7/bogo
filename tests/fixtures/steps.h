// What a scene does when tests/scene.py tests it in the app.
//
// The scene defines `marked_frame`, which shows a frame with marks that a screenshot can be checked
// against: a block of 24 in each corner, red, green, blue and white, and one of 13 in magenta around
// (mark_x, mark_y). It then waits for the display and updates `now`. Marks are placed in a picture of
// 640 by 360, and the scene's own is MARK_SCALE times as large.
#pragma once
#include "music.h"

static struct input now;
static s32 mark_x, mark_y;
static void marked_frame(void);

static char line[160];
static u32 used;

static void put(const char *text) { while (*text && used < sizeof line - 1) line[used++] = *text++; }

static void put_number(s64 value) {
    char digits[20];
    u32 n = 0;
    if (value < 0) put("-"), value = -value;
    do digits[n++] = (char)('0' + value % 10), value /= 10; while (value);
    while (n) line[used++] = digits[--n];
}

static void say(const char *what, s64 a, s64 b) {
    used = 0;
    put("scene: "), put(what), put(" "), put_number(a), put(" "), put_number(b);
    line[used++] = '\n';
    bogo_host_print(line, used);
}

// Moves the mark, and says so once that can be seen.
static void go_to(const char *what, s32 x, s32 y) {
    mark_x = x, mark_y = y;
    for (u32 i = 0; i < 4; i++) marked_frame();
    say(what, x, y);
}

#define MINUTE (60000 * TICKS_PER_MILLISECOND)

static int sees_button(u32 button) {
    for (u64 start = ticks(); ticks() - start < MINUTE; marked_frame()) if (now.buttons & button) return 1;
    return 0;
}

static int check_input(void) {
    CHECK(sees_button(BUTTON_RIGHT));
    go_to("right", 420, 180);
    CHECK(sees_button(BUTTON_A));
    go_to("a", 420, 100);
    u64 start = ticks();
    while (now.touch_count == 0 && ticks() - start < MINUTE) marked_frame();
    CHECK(now.touch_count == 1);
    go_to("touch", now.touches[0].x / MARK_SCALE, now.touches[0].y / MARK_SCALE);
    while (now.touch_count != 0 && ticks() - start < MINUTE) marked_frame();
    CHECK(now.touch_count == 0);
    return 1;
}

// Everything a gamepad has, held at once by the test's virtual one. All but the lowest
// button, which is B.
static int check_gamepad(void) {
    const u32 all = BUTTON_A | BUTTON_X | BUTTON_Y | BUTTON_L1 | BUTTON_R1 | BUTTON_R2 | BUTTON_SELECT | BUTTON_LEFT_STICK | BUTTON_RIGHT_STICK | BUTTON_LEFT | BUTTON_UP;
    u64 start = ticks();
    while ((now.buttons & all) != all && ticks() - start < MINUTE) marked_frame();
    say("buttons", now.buttons, all);
    CHECK((now.buttons & all) == all);
    say("left stick", now.left_x, now.left_y);
    say("right stick", now.right_x, now.right_y);
    say("triggers", now.left_trigger, now.right_trigger);
    CHECK(now.left_x > 30000 && now.left_y > 30000 && now.right_x < -30000 && now.right_y < -30000);
    CHECK(now.left_trigger < 1000 && now.right_trigger > 30000);
    while (now.buttons != 0 && ticks() - start < MINUTE) marked_frame();
    CHECK(now.buttons == 0);
    return 1;
}

// Two seconds of frames and sound, against the program's own clock.
static int check_rates(void) {
    u64 start = ticks(), first = bogo_video_wait(), frames = 0;
    u64 before = load(&sound_time) - bogo_audio_queued(), gaps = bogo_audio_underruns();
    while (ticks() - start < 2000 * TICKS_PER_MILLISECOND) marked_frame(), frames++;
    u64 passed = (ticks() - start) / TICKS_PER_MILLISECOND;
    say("frames drawn, and shown by the display", (s64)frames, (s64)(bogo_video_wait() - first));
    say("milliseconds, and sound frames played", (s64)passed, (s64)(load(&sound_time) - bogo_audio_queued() - before));
    say("sound gaps, and before", (s64)(bogo_audio_underruns() - gaps), (s64)gaps);
    u64 played = (load(&sound_time) - bogo_audio_queued() - before) * 1000 / passed;
    // Only that drawing goes on: without a real GPU a frame can take most of a second.
    CHECK(frames >= 2);
    CHECK(played > RATE * 9 / 10 && played < RATE * 11 / 10);
    return 1;
}

// Pauses until START. In a pause time goes on outside, but not here. A slow frame takes as long in both.
static int check_pauses(void) {
    u64 pauses = 0;
    for (;;) {
        u64 inside = ticks(), outside = bogo_host_time();
        marked_frame();
        inside = (ticks() - inside) / TICKS_PER_MILLISECOND, outside = (bogo_host_time() - outside) / 1000000;
        if (outside > inside + 1000) {
            say("paused, and saw", (s64)outside, (s64)inside);
            pauses++;
        }
        if (now.buttons & BUTTON_START) break;
    }
    say("pauses, and position", (s64)pauses, mark_x);
    return 1;
}

// The steps of tests/scene.py. Returns 0, or the number of the step that went wrong.
static int follow_steps(int with_gamepad) {
    go_to("ready", 220, 180);
    if (!check_input()) return 2;
    if (with_gamepad && !check_gamepad()) return 3;
    if (!check_rates()) return 4;
    say("ready to pause", 0, 0);
    if (!check_pauses()) return 5;
    if (!check_rates()) return 6;
    return 0;
}
