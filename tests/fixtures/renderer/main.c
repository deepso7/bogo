// The sound renderer that bogo has itself, as a program with an old SDK uses it, from `nnMain`. 1 plays a tone
// until the app is closed. 2 wants what bogo's renderer can't do; the log must say so.
#define MEMORY_FUNCTIONS
#include "renderer.h"
#undef SDK
#include "sdk_names.h"

HIDDEN void _init(void) {}

static u8 work[4][0x100000] __attribute__((aligned(0x1000)));
static s16 sound[0x4000] __attribute__((aligned(0x1000)));

static struct parameter usual(void) { return (struct parameter){.rate = 48000, .samples = 240, .channels = 8, .voices = VOICES, .sinks = 1, .revision = REVISION}; }
static u64 milliseconds(u64 since) { return (ticks() - since) / TICKS_PER_MILLISECOND; }

static int frame_within(struct event *e, u32 milliseconds) {
    u32 index;
    if (call_wait(&index, &e->reader, 1, milliseconds * MILLISECOND) != 0) return 0;
    call_reset_signal(e->reader, 0, 0, 0);
    return 1;
}
static int next_frame(struct event *e) { return frame_within(e, 2000); }
static void close_event(struct event *e) { call_close(e->reader, 0, 0, 0), call_close(e->writer, 0, 0, 0); }

static void make_tone(void) { for (u32 i = 0; i < 0x4000; i++) { s32 place = (s32)(i % 160); sound[i] = (s16)(((place < 80 ? place : 160 - place) - 40) * 150); } }

static int plays(s32 rate) {
    struct parameter p = usual();
    struct { struct handle h; u64 behind; } o = {.behind = 0x1234567890};
    struct event frame;
    struct config c = {.pool = sound, .pool_size = 0x8000, .pool_state = 4};
    p.rate = rate, p.samples = rate / 200;
    u64 size = renderer_size(&p);
    CHECK(size >= 0x10000 && size <= sizeof work[0] && size % 0x1000 == 0);
    CHECK(open_with_event(&o.h, &frame, &p, work[0], size) == 0 && o.behind == 0x1234567890 && renderer_state(o.h) == 1);
    CHECK(sdk_counts()->rate == (u32)rate);
    CHECK(update(o.h, &c) == 0 && c.pool_answer == 5);
    c.pool_state = 5;
    // Four waves of 1000 samples, and then two more in the places that are free again.
    c.voice[0] = (struct voice){.used = 1, .is_new = 1, .waves = 4, .volume = 0.5f};
    for (u32 i = 0; i < 4; i++) c.voice[0].wave[i] = (struct wave){sound + i * 1000, 1000, 0};
    CHECK(update(o.h, &c) == 0 && c.played[0] == 0 && start_renderer(o.h) == 0 && renderer_state(o.h) == 0);
    u64 start = ticks();
    u32 frames = 0, more = 0;
    u64 heard = 0;
    while (c.finished[0] < 6 && frames++ < 1000) {
        CHECK(next_frame(&frame));
        c.voice[0].waves = 4 + more - c.finished[0], c.voice[0].first = c.finished[0] % 4;
        if (more < 2 && c.finished[0] > more) c.voice[0].wave[more % 4] = (struct wave){sound + more * 1000, 1000, 0}, more++;
        c.voice[0].waves = 4 + more - c.finished[0];
        CHECK(update(o.h, &c) == 0 && c.played[0] >= heard && c.finished[0] * 1000 <= c.played[0] && c.finished[0] <= 4 + more);
        heard = c.played[0];
    }
    CHECK(c.finished[0] == 6 && c.played[0] == 6000);
    // 6000 samples take that long, less what the renderer is ahead.
    CHECK(milliseconds(start) >= 6000000 / (u64)rate - 60 && milliseconds(start) < 3000);

    // An endless one, whose memory can't be taken away before it was stopped.
    c.voice[1] = (struct voice){.used = 1, .is_new = 1, .waves = 1, .volume = 0.5f, .wave[0] = {sound, 1600, 1}};
    CHECK(update(o.h, &c) == 0);
    for (int i = 0; i < 100; i++) CHECK(next_frame(&frame) && update(o.h, &c) == 0);
    CHECK(c.finished[1] == 0 && c.played[1] >= 80 * (u64)p.samples && c.played[1] % (u64)p.samples == 0);
    c.pool_state = 2, c.voice[0].used = 0;
    CHECK(update(o.h, &c) == 0 && c.pool_answer == 0);
    c.voice[1].state = 1;
    u32 rounds = 0;
    do CHECK(next_frame(&frame) && update(o.h, &c) == 0 && rounds++ < 20); while (c.finished[1] == 0);
    CHECK(c.played[1] == 0 && c.finished[1] == 1);
    c.voice[1].used = 0, c.pool_state = 2;
    for (rounds = 0; c.pool_answer != 3 && rounds < 20; rounds++) CHECK(update(o.h, &c) == 0);
    CHECK(c.pool_answer == 3);
    c.pool_state = 3;

    // Stopped, nothing goes on and no event comes.
    stop_renderer(o.h);
    CHECK(renderer_state(o.h) == 1);
    call_sleep(30 * MILLISECOND, 0, 0, 0), call_reset_signal(frame.reader, 0, 0, 0);
    CHECK(!frame_within(&frame, 60) && update(o.h, &c) == 0);
    close_renderer(o.h), close_event(&frame);
    // The program has its memory back.
    work[0][0] = 1;
    CHECK(sdk_counts()->wrong == 0);
    return 1;
}

static int again_and_several(void) {
    struct parameter p = usual();
    struct handle h[5];
    struct event frame[4];
    struct config c = {0};
    for (int i = 0; i < 12; i++) {
        CHECK(open_with_event(&h[0], &frame[0], &p, work[0], sizeof work[0]) == 0 && start_renderer(h[0]) == 0);
        for (int k = 0; k < i; k++) CHECK(next_frame(&frame[0]) && update(h[0], &c) == 0);
        close_renderer(h[0]), close_event(&frame[0]);
    }
    for (int i = 0; i < 4; i++) CHECK(open_with_event(&h[i], &frame[i], &p, work[i], sizeof work[i]) == 0 && start_renderer(h[i]) == 0);
    CHECK(open_renderer(&h[4], &p, work[0], sizeof work[0]) != 0);
    for (int i = 0; i < 40; i++) for (int k = 0; k < 4; k++) CHECK(next_frame(&frame[k]) && update(h[k], &c) == 0);
    for (int i = 0; i < 4; i++) close_renderer(h[i]), close_event(&frame[i]);
    CHECK(sdk_counts()->wrong == 0);
    // Nobody else gets to the service, and other services are as absent as ever.
    u32 session;
    CHECK(connect(&session, "audout:u") != 0);
    CHECK(open_renderer(&h[0], NOWHERE, work[0], sizeof work[0]) != 0 && open_renderer(NOWHERE, &p, work[0], sizeof work[0]) != 0);
    return 1;
}

// A program that opens a renderer without an event, and asks for it later.
static int asks_later(void) {
    struct parameter p = usual();
    struct { struct handle h; u64 behind; } o = {.behind = 5};
    struct event first, second;
    struct config c = {0};
    CHECK(open_renderer(&o.h, &p, work[0], sizeof work[0]) == 0 && query_event(&o.h, &first) == 0 && start_renderer(o.h) == 0);
    for (int i = 0; i < 20; i++) CHECK(next_frame(&first) && update(o.h, &c) == 0);
    // The program may ask and close as often as it likes, and the event that it was opened with may go too.
    for (int i = 0; i < 600; i++) CHECK(query_event(&o.h, &second) == 0 && (close_event(&second), 1));
    CHECK(query_event(&o.h, &second) == 0 && o.behind == 5);
    // Nothing is left behind by a call that fails.
    CHECK(query_event(&o.h, NOWHERE) != 0);
    close_event(&first);
    CHECK(query_event(&o.h, &first) == 0);
    // All who ask have the same event, so a signal ends one wait.
    for (int i = 0; i < 20; i++) CHECK(next_frame(&first) && next_frame(&second) && update(o.h, &c) == 0);
    stop_renderer(o.h);
    call_sleep(30 * MILLISECOND, 0, 0, 0), call_reset_signal(first.reader, 0, 0, 0), call_reset_signal(second.reader, 0, 0, 0);
    CHECK(!frame_within(&first, 60) && !frame_within(&second, 1));
    close_renderer(o.h), close_event(&first), close_event(&second);
    CHECK(sdk_counts()->wrong == 0);
    return 1;
}

static struct ring rings[2] __attribute__((aligned(0x1000)));

// Serves the rings at each frame as a program does that has no more to tell the renderer: `frames` of them.
static int serves(struct event *frame, u32 frames) {
    for (u32 i = 0; i < frames; i++) {
        u32 before = *(volatile u32 *)&rings[0].renderer.written;
        CHECK(next_frame(frame) && next_frame(frame));
        CHECK(*(volatile u32 *)&rings[0].renderer.written != before);
    }
    return 1;
}

// An effect that is set up before the start, and no update after it.
static int without_updates(void) {
    struct parameter p = usual();
    struct handle h;
    struct event frame;
    struct config c = {.rings = rings, .aux_is_new = 1, .aux_is_on = 1};
    p.effects = 1;
    CHECK(open_with_event(&h, &frame, &p, work[0], sizeof work[0]) == 0 && update(h, &c) == 0 && c.aux_answer == 4);
    CHECK(start_renderer(h) == 0 && serves(&frame, 10));
    // Stopped, and told that the effect isn't in use.
    stop_renderer(h);
    CHECK(update(h, &c) == 0 && c.aux_answer == 4);
    u32 written = *(volatile u32 *)&rings[0].renderer.written;
    call_sleep(60 * MILLISECOND, 0, 0, 0), call_reset_signal(frame.reader, 0, 0, 0);
    CHECK(*(volatile u32 *)&rings[0].renderer.written == written);
    CHECK(start_renderer(h) == 0 && serves(&frame, 10) && update(h, &c) == 0 && c.aux_answer == 3);
    close_renderer(h), close_event(&frame);
    CHECK(sdk_counts()->wrong == 0);
    return 1;
}

static int in_silence(void) {
    struct parameter p = usual();
    struct { struct handle h; u64 behind; } o = {.behind = 77};
    struct event frame, later;
    struct config c = {0};
    p.revision = 0x39564552;
    CHECK(open_with_event(&o.h, &frame, &p, work[0], sizeof work[0]) == 0 && o.behind == 77 && start_renderer(o.h) == 0 && query_event(&o.h, &later) == 0);
    u64 start = ticks();
    for (int i = 0; i < 100; i++) CHECK(next_frame(&frame) && next_frame(&later) && update(o.h, &c) == 0);
    CHECK(milliseconds(start) >= 400);
    close_renderer(o.h);
    return 1;
}

static void play_on(void) {
    struct parameter p = usual();
    struct handle h;
    struct event frame;
    struct config c = {.voice[0] = {.used = 1, .is_new = 1, .waves = 1, .volume = 0.5f, .wave[0] = {sound, 1600, 1}}};
    if (open_with_event(&h, &frame, &p, work[0], sizeof work[0]) != 0 || start_renderer(h) != 0) return;
    while (next_frame(&frame) && update(h, &c) == 0) {}
}

EXPORT void nnMain(void) {
    u64 what = bogo_host_argument();
    make_tone();
    if (what == 1) { play_on(); return; }
    if (what == 2 ? in_silence() : plays(48000) && plays(32000) && again_and_several() && asks_later() && without_updates()) call_print((u64)"renderer: all right\n", 20, 0, 0);
}

HIDDEN int fixture_entry(void) { return 99; }
