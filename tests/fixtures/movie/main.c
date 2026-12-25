// Plays two small movies as a game does, from `nnMain`, and compares every picture. Without an argument it checks
// everything. 1 plays them again and again until the app is closed, and 2 and 3 ask for video that isn't supported.
#define MEMORY_FUNCTIONS
#include "names.h"
#include "movie.h"

HIDDEN void _init(void) {}

struct movie { s32 kind; const u8 *packets; const u64 *sums; int count; };
static const struct movie vp9 = {VP9, vp9_packets, vp9_sums, 40}, vp8 = {VP8, vp8_packets, vp8_sums, 12};
// The packets of `vp9` at which a decoder can begin.
enum { SECOND_KEY = 16, THIRD_KEY = 32, FRAME = 33333 };

static struct event events[4];
static struct event *list[4] = {&events[0], &events[1], &events[2], &events[3]};
enum { INPUT, OUTPUT, FORMAT, ERROR };
static u8 picture[PICTURE + 16];

static void rest(void) { call_sleep(MILLISECOND, 0, 0, 0); }

static int open(struct decoder *d, const struct movie *m, int with_size) {
    static struct values v;
    memset(events, 0, sizeof events), memset(&v, 0, sizeof v);
    create(d, m->kind, NV12, IN_MEMORY, 16);
    if (with_size) set_number(&v, "width", WIDTH), set_number(&v, "height", HEIGHT);
    CHECK(set_events(d, list) == 0 && configure(d, &v) == 0);
    return 1;
}

static const u8 *packet(const struct movie *m, int n, s32 *size) {
    const u8 *at = m->packets;
    while (n--) at += 2 + at[0] + at[1] * 256;
    *size = at[0] + at[1] * 256;
    return at + 2;
}

// Waits up to ten seconds, which an emulator may need.
static int input(struct decoder *d, s32 *n) {
    s32 left;
    for (int i = 0; i < 10000; i++, rest()) if (take_input(d, n, &left) == 0) return *n >= 0 && *n < 4 && left >= 0 && left < 4;
    return 0;
}
static int fill(struct decoder *d, const struct movie *m, int n, s32 to, s64 time) {
    struct buffer b;
    s32 size;
    const u8 *from = packet(m, n, &size);
    CHECK(input_buffer(d, to, &b) == 0 && b.data != 0 && b.capacity >= (u64)size + 7);
    // Not from the start, as a reader of files may leave it.
    memcpy(b.data + 7, from, (u64)size);
    CHECK(send(d, to, 7, size, time + n * FRAME, 0) == 0);
    return 1;
}

// Takes the output that waits, and checks that it is picture `n`, or the end if `n` is -1.
static int output(struct decoder *d, const struct movie *m, int n, s64 time, s32 *which) {
    s64 when;
    u32 flags;
    s32 left;
    for (int i = 0; i < 10000; i++, rest()) if (take_output(d, which, &when, &flags, &left) == 0) break;
    CHECK(*which >= 0 && *which < 16 && left >= 0 && left < 16);
    struct buffer b;
    buffer_set(&b, picture + 8, PICTURE);
    memset(picture, 0x5a, sizeof picture);
    CHECK(output_buffer(d, *which, &b) == 0);
    if (n < 0) { CHECK(flags == THE_END && b.size == 0 && when == time); return 1; }
    CHECK(flags == 0 && when == time + n * FRAME && b.offset == 0 && b.size == PICTURE);
    u64 sum = 0xcbf29ce484222325;
    for (u32 i = 0; i < PICTURE; i++) sum = (sum ^ picture[8 + i]) * 0x100000001b3;
    CHECK(sum == m->sums[n]);
    for (int i = 0; i < 8; i++) CHECK(picture[i] == 0x5a && picture[8 + PICTURE + i] == 0x5a);
    return 1;
}

// Plays packets `from` to `to` and their end, and holds up to `held` pictures as a player does.
static int play(struct decoder *d, const struct movie *m, int from, int to, s64 time, int held) {
    int sent = from, shown = from, released = from;
    s32 all[64], n, left;
    while (shown < to) {
        while (sent <= to && take_input(d, &n, &left) == 0) {
            if (sent < to) CHECK(fill(d, m, sent, n, time)); else CHECK(send(d, n, 0, 0, time + to * FRAME, THE_END) == 0);
            sent++;
        }
        CHECK(n == -1 || sent > to);
        // Before the end the decoder may need more packets for the next picture.
        if (sent - shown > 4 || sent > to) { CHECK(output(d, m, shown, time, &all[shown])); shown++; } else rest();
        if (shown - released > held) CHECK(release(d, all[released++]) == 0);
    }
    CHECK(output(d, m, -1, time + to * FRAME, &n) && release(d, n) == 0);
    CHECK(take_input(d, &n, &left) == NO_INPUT && n == -1 && left == 0);
    while (released < shown) CHECK(release(d, all[released++]) == 0);
    return 1;
}

static int is(const struct values *v, const char *name, s32 value) { s32 found = -1; return find_number(v, name, &found) && found == value; }

static int whole(const struct movie *m, int held, int with_size) {
    struct decoder d;
    static struct values v;
    s32 n = 5, left = 5, size, mode;
    CHECK(open(&d, m, with_size) && take_input(&d, &n, &left) == NO_INPUT && n == -1 && left == 0);
    CHECK(start(&d) == 0);
    for (int i = 0; i < 2000 && load(&events[INPUT].times) == 0; i++) rest();
    CHECK(load(&events[INPUT].times) > 0 && load(&events[OUTPUT].times) == 0);
    CHECK(play(&d, m, 0, m->count, 1000, held));
    CHECK(load(&events[OUTPUT].times) > 0 && load(&events[FORMAT].times) > 0 && load(&events[ERROR].times) == 0 && last_error(&d) == 0);
    memset(&v, 0, sizeof v);
    CHECK(output_format(&d, &v) == 0 && is(&v, "width", WIDTH) && is(&v, "height", HEIGHT) && is(&v, "stride", WIDTH) && is(&v, "nv12-uv-offset", WIDTH * HEIGHT) && is(&v, "nv12-colorspace", 0));
    CHECK(output_size(&d, &size, &mode) == 0 && size == PICTURE && mode == IN_MEMORY);
    CHECK(stop(&d) == 0);
    destroy(&d);
    return 1;
}

static int halfway(void) {
    struct decoder d;
    s32 n, held[3], left;
    s64 when;
    u32 flags;
    CHECK(open(&d, &vp9, 1));
    for (int round = 0; round < 5; round++) {
        CHECK(start(&d) == 0);
        // Pictures wait, are held and are being made when it stops.
        for (int i = 0; i < 9 + round; i++) CHECK(input(&d, &n) && fill(&d, &vp9, i, n, 0));
        for (int i = 0; i < round % 3; i++) CHECK(output(&d, &vp9, i, 0, &held[i]));
        CHECK((round == 4 ? reset(&d) : stop(&d)) == 0);
        // Nothing comes any more, and the events may go.
        memset(events, 0x77, sizeof events);
        CHECK(take_output(&d, &n, &when, &flags, &left) == NO_OUTPUT && n == -1 && left == 0 && take_input(&d, &n, &left) == NO_INPUT);
        for (int i = 0; i < 20; i++) rest();
        for (u32 i = 0; i < sizeof events; i++) CHECK(((u8 *)events)[i] == 0x77);
        memset(events, 0, sizeof events);
        // From another place, with other times.
        CHECK(start(&d) == 0 && play(&d, &vp9, SECOND_KEY, SECOND_KEY + 8, 5000000, 2) && stop(&d) == 0);
    }
    destroy(&d);
    return 1;
}

static int flushes(void) {
    struct decoder d;
    s32 n, held, kept;
    CHECK(open(&d, &vp9, 1) && start(&d) == 0);
    for (int round = 0; round < 10; round++) {
        for (int i = 0; i < 6 + round % 4; i++) CHECK(input(&d, &n) && fill(&d, &vp9, i, n, 0));
        if (round % 2) CHECK(output(&d, &vp9, 0, 0, &held));
        // One that the program still has, and sends after the flush.
        CHECK(input(&d, &kept) && flush(&d) == 0);
        if (round % 2) CHECK(release(&d, held) == 0);
        CHECK(fill(&d, &vp9, SECOND_KEY, kept, 700));
        CHECK(send(&d, kept, 0, 1, 0, 0) == BAD);
        for (int i = 1; i < 6; i++) CHECK(input(&d, &n) && fill(&d, &vp9, SECOND_KEY + i, n, 700));
        CHECK(output(&d, &vp9, SECOND_KEY, 700, &n) && release(&d, n) == 0);
        // After the end, too.
        CHECK(flush(&d) == 0 && play(&d, &vp9, THIRD_KEY, THIRD_KEY + 5, 900, 1) && flush(&d) == 0);
    }
    CHECK(load(&events[ERROR].times) == 0 && stop(&d) == 0);
    destroy(&d);
    return 1;
}

// A program that holds every picture gets sixteen, and then goes on.
static int all_held(void) {
    struct decoder d;
    s32 n, all[17], sent = 0, left;
    s64 when;
    u32 flags;
    CHECK(open(&d, &vp9, 1) && start(&d) == 0);
    for (int i = 0; i < 16; i++) {
        while (sent < 40 && take_input(&d, &n, &left) == 0) { CHECK(fill(&d, &vp9, sent, n, 0)); sent++; }
        CHECK(output(&d, &vp9, i, 0, &all[i]));
        for (int k = 0; k < i; k++) CHECK(all[k] != all[i]);
    }
    for (int i = 0; i < 50; i++) rest();
    CHECK(take_output(&d, &n, &when, &flags, &left) == NO_OUTPUT);
    CHECK(release(&d, all[3]) == 0 && output(&d, &vp9, 16, 0, &all[16]) && all[16] == all[3]);
    // It goes while it holds them.
    destroy(&d);
    return 1;
}

static int wrong_use(void) {
    struct decoder d;
    struct buffer b;
    static struct values v;
    s32 n, left;
    u32 flags;
    memset(&v, 0, sizeof v);
    CHECK(open(&d, &vp9, 1) && configure(&d, 0) == BAD && send(&d, 0, 0, 1, 0, 0) == BAD && start(&d) == 0);
    CHECK(take_input(&d, (s32 *)0x10, &left) == BAD && take_output(&d, &n, (s64 *)0x10, &flags, &left) == BAD);
    CHECK(input_buffer(&d, 4, &b) == BAD && input_buffer(&d, 0, 0) == BAD && output_buffer(&d, -1, &b) == BAD && buffer_format(&d, 16, &v) == BAD && output_format(&d, 0) == BAD);
    CHECK(input(&d, &n) && send(&d, n, 0, 0x400001, 0, 0) == BAD && send(&d, n, -1, 1, 0, 0) == BAD && send(&d, n, 0, -1, 0, 0) == BAD && fill(&d, &vp9, 0, n, 0));
    for (int i = 1; i < 6; i++) CHECK(input(&d, &n) && fill(&d, &vp9, i, n, 0));
    CHECK(output(&d, &vp9, 0, 0, &n));
    // Too small, and memory that isn't the program's.
    buffer_set(&b, picture, PICTURE - 1);
    CHECK(output_buffer(&d, n, &b) == BAD);
    buffer_set(&b, (void *)0x10, PICTURE);
    CHECK(output_buffer(&d, n, &b) == BAD);
    buffer_set(&b, picture, PICTURE);
    CHECK(output_with_format(&d, n, &b, &v) == 0 && b.size == PICTURE && is(&v, "width", WIDTH));
    CHECK(release(&d, n) == 0 && release(&d, n) == 0 && release(&d, 99) == BAD);
    // A list of events that is gone.
    CHECK(set_events(&d, (void *)0x10) == 0 && input(&d, &n) && fill(&d, &vp9, 6, n, 0) && output(&d, &vp9, 1, 0, &n));
    destroy(&d);
    return 1;
}

// Nothing may be left behind, however far they came. A device has few decoders.
static int again(void) {
    struct counts *c = sdk_counts();
    struct decoder d, several[3];
    s32 n;
    for (int i = 0; i < 40; i++) {
        CHECK(open(&d, i % 2 ? &vp8 : &vp9, i % 3 != 0));
        if (i % 4 != 0) CHECK(start(&d) == 0);
        for (int k = 0; k < i % 4 * 3 - 2; k++) CHECK(input(&d, &n) && fill(&d, i % 2 ? &vp8 : &vp9, k, n, 0));
        if (i % 5 != 0) CHECK(stop(&d) == 0);
        destroy(&d);
        CHECK(load(&c->threads) == 0 && load(&c->memory) == 0);
    }
    // One whose memory is used again although nobody ended it.
    CHECK(open(&d, &vp9, 1) && start(&d) == 0 && input(&d, &n) && fill(&d, &vp9, 0, n, 0));
    void *there = d.implementation;
    delete_memory(there);
    CHECK(open(&d, &vp9, 1) && d.implementation == there && start(&d) == 0 && play(&d, &vp9, 0, 12, 0, 1));
    destroy(&d);
    CHECK(load(&c->threads) == 0 && load(&c->memory) == 0);
    for (int i = 0; i < 3; i++) CHECK(open(&several[i], &vp9, 1) && start(&several[i]) == 0);
    CHECK(load(&c->threads) == 3 && play(&several[1], &vp9, 0, 20, 0, 3) && play(&several[0], &vp9, 0, 5, 0, 1) && play(&several[2], &vp9, SECOND_KEY, 40, 0, 1));
    for (int i = 0; i < 3; i++) destroy(&several[i]);
    CHECK(load(&c->threads) == 0 && load(&c->memory) == 0);
    return 1;
}

// One thread sends and takes what it can, whatever the other one does with the decoder meanwhile.
static u32 finished;
static void meddle(void *decoder) {
    static u8 other[PICTURE];
    s32 n, left, size;
    s64 when;
    u32 flags;
    for (int i = 0; load(&finished) == 0; i++) {
        struct buffer b;
        if (take_input(decoder, &n, &left) == 0 && input_buffer(decoder, n, &b) == 0) {
            const u8 *from = packet(&vp9, i % 40, &size);
            memcpy(b.data, from, (u64)size), send(decoder, n, 0, size, i, i % 50 == 49 ? THE_END : 0);
        }
        // Outputs that it doesn't have, too.
        if (take_output(decoder, &n, &when, &flags, &left) != 0) n = i % 16;
        buffer_set(&b, other, PICTURE), output_buffer(decoder, n, &b), release(decoder, n);
        if (i % 16 == 0) rest();
    }
}
static int at_once(void) {
    static u8 stack[0x4000] __attribute__((aligned(0x1000)));
    static u64 thread[16];
    struct decoder d;
    CHECK(open(&d, &vp9, 0) && create_thread(thread, meddle, &d, stack, sizeof stack, 16) == 0);
    start_thread(thread);
    for (int i = 0; i < 60; i++) {
        CHECK(start(&d) == 0);
        for (int k = 0; k < i % 7; k++) rest();
        CHECK(flush(&d) == 0);
        for (int k = 0; k < i % 5; k++) rest();
        if (i % 3 == 0) CHECK(stop(&d) == 0);
    }
    add_to(&finished, 1), wait_thread(thread), destroy_thread(thread);
    // And then as if nothing had been.
    CHECK(stop(&d) == 0 && start(&d) == 0 && play(&d, &vp9, 0, 40, 0, 2));
    destroy(&d);
    CHECK(load(&sdk_counts()->threads) == 0 && load(&sdk_counts()->memory) == 0 && load(&sdk_counts()->strangers) == 0);
    return 1;
}

// The library still does what it can by itself, and at the address where one of ours was, too.
static int sound(void) {
    struct counts *c = sdk_counts();
    struct decoder d;
    s32 a, b;
    u32 before = load(&c->passed);
    create(&d, VORBIS, PCM, IN_MEMORY, 16);
    CHECK(start(&d) >= 100 && take_input(&d, &a, &b) >= 100 && stop(&d) >= 100);
    destroy(&d);
    CHECK(load(&c->passed) == before + 5 && load(&c->strangers) == 0);
    return 1;
}

EXPORT void nnMain(void) {
    u64 what = bogo_host_argument();
    struct decoder d;
    if (what == 2) create(&d, H264, NV12, IN_MEMORY, 16);
    if (what == 3) create(&d, VP9, NV12, IN_TEXTURE, 16);
    while (what == 1) {
        if (!whole(&vp9, 8, 1) || !whole(&vp8, 2, 1)) return;
        call_print((u64)"movie: once more\n", 17, 0, 0);
    }
    if (sound() && whole(&vp9, 0, 1) && whole(&vp9, 11, 0) && whole(&vp8, 3, 1) && halfway() && flushes() && all_held() && wrong_use() && again() && at_once() && sound())
        call_print((u64)"movie: all right\n", 17, 0, 0);
}

HIDDEN int fixture_entry(void) { return 99; }
