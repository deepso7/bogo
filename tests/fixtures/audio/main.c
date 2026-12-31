// The audio renderer and the Opus decoder as a game uses them, from `nnMain`. Without an argument it
// checks itself. 1 plays a tone until the app is closed, and says how it goes. 2 has a renderer whose
// result can't be found, and 3 three kinds that nobody can open; the log must say so.
#define MEMORY_FUNCTIONS
#include "renderer.h"
#undef SDK
#include "sdk_names.h"

HIDDEN void _init(void) {}

static u8 work[4][0x200000] __attribute__((aligned(0x1000)));
static const struct config quiet = {0, 0}, tone = {6000, 0}, tone_and_effect = {6000, 1};

static struct parameter usual(void) {
    return (struct parameter){.rate = 48000, .samples = 240, .channels = 24, .sub_mixes = 4, .voices = 96, .sinks = 1, .effects = 16, .revision = REVISION};
}

static u64 milliseconds(u64 since) { return (ticks() - since) / TICKS_PER_MILLISECOND; }

static int frame_within(struct event *e, u32 milliseconds) {
    u32 index;
    if (call_wait(&index, &e->reader, 1, milliseconds * MILLISECOND) != 0) return 0;
    call_reset_signal(e->reader, 0, 0, 0);
    return 1;
}
static int next_frame(struct event *e) { return frame_within(e, 2000); }

// As a service would have it: the program's own object is only used to wait.
static NOINLINE u32 open_from_stack(struct handle *h, struct event *mine, const struct parameter *p, void *memory, u64 size) {
    struct event e = {0};
    u32 result = open_with_event(h, &e, p, memory, size);
    *mine = e;
    memset(&e, 0xee, sizeof e);
    __asm__ volatile("" : : "r"(&e) : "memory");
    return result;
}

static int plays(void) {
    struct counts *n = sdk_counts();
    struct parameter p = usual();
    struct handle h;
    struct event frame;
    u64 size = renderer_size(&p);
    // What the system's own needs, not the megabyte of the stand-in for the main processor.
    CHECK(size > 0x20000 && size < 0x100000 && size % 0x1000 == 0);
    CHECK(open_from_stack(&h, &frame, &p, work[0], size) == 0 && h.renderer != 0 && renderer_state(h) == 1);
    CHECK(update(h, &quiet) == 0 && start_renderer(h) == 0 && renderer_state(h) == 0);

    // One frame each 5 ms, by the machine's own clock.
    for (int i = 0; i < 20; i++) CHECK(next_frame(&frame) && update(h, &tone) == 0);
    u64 start = ticks();
    u32 frames = load(&n->frames);
    for (int i = 0; i < 300; i++) CHECK(next_frame(&frame) && update(h, i % 10 ? &tone : &tone_and_effect) == 0);
    u64 took = milliseconds(start);
    frames = load(&n->frames) - frames;
    CHECK(took >= 1200 && took < 6000);
    CHECK(frames >= took / 5 * 8 / 10 && frames <= took / 5 * 12 / 10 + 50);
    CHECK(load(&n->forgotten) == 0 && load(&n->overlaps) == 0);

    // A program that was slow has a frame's signal waiting. After an update, only a frame that has it counts.
    for (int i = 0; i < 20; i++) {
        call_sleep(12 * MILLISECOND, 0, 0, 0);
        CHECK(update(h, &tone_and_effect) == 0);
        CHECK(next_frame(&frame) && load(&n->frames) > load(&n->frames_before));
    }
    CHECK(load(&n->forgotten) == 0);

    // An update neither renders nor waits, so one that asks again and again isn't held up.
    frames = load(&n->frames), start = ticks();
    for (int i = 0; i < 200; i++) CHECK(update(h, &tone) == 0);
    took = milliseconds(start);
    CHECK(took < 500 && load(&n->frames) - frames < 100 && load(&n->overlaps) == 0);

    // Nothing goes on while it is stopped, but for the frame in which it fades.
    stop_renderer(h);
    CHECK(renderer_state(h) == 1);
    call_reset_signal(frame.reader, 0, 0, 0);
    call_sleep(50 * MILLISECOND, 0, 0, 0);
    frames = load(&n->frames);
    CHECK(!frame_within(&frame, 100) && load(&n->frames) == frames);
    // Stopped and started at once, it goes on too.
    CHECK(start_renderer(h) == 0);
    stop_renderer(h);
    CHECK(start_renderer(h) == 0);
    for (int i = 0; i < 20; i++) CHECK(next_frame(&frame) && update(h, &tone) == 0);

    // Both kinds of sound at once.
    static s16 samples[2][2400 * 2];
    static u8 out[128] __attribute__((aligned(16)));
    static struct event played;
    struct sound_buffer buffers[2], *done;
    struct sound_parameter wanted;
    sound_defaults(&wanted);
    CHECK(open_sound(out, &played, &wanted) == 0 && sound_played(out) == 0 && start_output(out) == 0);
    for (u32 i = 0; i < 2; i++) {
        for (u32 k = 0; k < 2400; k++) samples[i][k * 2] = samples[i][k * 2 + 1] = (s16)(k % 120 < 60 ? 1500 : -1500);
        set_buffer(&buffers[i], samples[i], sizeof samples[i], sizeof samples[i]);
        CHECK(append(out, &buffers[i]) == 1);
    }
    start = ticks();
    u64 heard = 0;
    for (u32 count = 0; count < 20 && milliseconds(start) < 10000;) {
        CHECK(next_frame(&frame) && update(h, &tone) == 0);
        CHECK(sound_played(out) >= heard);
        heard = sound_played(out);
        while ((done = released(out))) {
            CHECK(done == &buffers[count % 2]);
            if (++count <= 18) CHECK(append(out, done) == 1);
        }
    }
    CHECK(sound_played(out) == 20 * 2400);
    // It takes a second, as it would alone.
    CHECK(milliseconds(start) >= 700 && milliseconds(start) < 5000);
    close_sound(out);

    start = ticks();
    close_renderer(h);
    CHECK(milliseconds(start) < 1000 && load(&n->threads) == 0 && load(&n->strangers) == 0);
    call_close(frame.reader, 0, 0, 0), call_close(frame.writer, 0, 0, 0);
    return 1;
}

static int again_and_several(void) {
    struct counts *n = sdk_counts();
    struct parameter p = usual(), slow = usual();
    slow.rate = 32000, slow.samples = 160, slow.channels = 6;
    struct handle h[5];
    struct event frame[2];
    for (int i = 0; i < 8; i++) {
        CHECK(open_from_stack(&h[0], &frame[0], &p, work[0], renderer_size(&p)) == 0 && start_renderer(h[0]) == 0);
        for (int k = 0; k < i * 2; k++) CHECK(next_frame(&frame[0]) && update(h[0], &tone) == 0);
        close_renderer(h[0]);
        CHECK(load(&n->threads) == 0);
        call_close(frame[0].reader, 0, 0, 0), call_close(frame[0].writer, 0, 0, 0);
    }
    // Two at once, one of them at the lower rate, and one that nobody waits for.
    CHECK(open_from_stack(&h[0], &frame[0], &p, work[0], sizeof work[0]) == 0 && open_from_stack(&h[1], &frame[1], &slow, work[1], sizeof work[1]) == 0);
    CHECK(open_renderer(&h[2], &p, work[2], sizeof work[2]) == 0 && open_renderer(&h[3], &p, work[3], sizeof work[3]) == 0);
    CHECK(open_renderer(&h[4], &p, work[3], sizeof work[3]) != 0);
    for (int i = 0; i < 4; i++) CHECK(start_renderer(h[i]) == 0);
    for (int i = 0; i < 100; i++) for (int k = 0; k < 2; k++) CHECK(next_frame(&frame[k]) && update(h[k], &tone) == 0);
    close_renderer(h[2]), close_renderer(h[0]);
    for (int i = 0; i < 20; i++) CHECK(next_frame(&frame[1]) && update(h[1], &tone) == 0);
    close_renderer(h[1]), close_renderer(h[3]);
    CHECK(load(&n->threads) == 0 && load(&n->strangers) == 0 && load(&n->overlaps) == 0);
    return 1;
}

static int is_free(const void *at) {
    struct memory_info info;
    return call_query(&info, (u64)at) == 0 && info.type == 0;
}

// A third of a second of other sound waits already, when a renderer opens.
static int after_other_sound(void) {
    static s16 samples[16000 * 2], silence[240 * 2];
    static u8 out[128] __attribute__((aligned(16)));
    static struct event played;
    struct sound_buffer buffer, last;
    struct sound_parameter wanted;
    struct parameter p = usual();
    struct handle h;
    struct event frame;
    sound_defaults(&wanted);
    CHECK(open_sound(out, &played, &wanted) == 0 && start_output(out) == 0);
    // What the renderers before this one left has to run out, or there is no room. A short silence behind it comes back
    // once both were played, however busy the machine is.
    set_buffer(&last, silence, sizeof silence, sizeof silence);
    for (u64 since = ticks(); append(out, &last) != 1; call_sleep(2 * MILLISECOND, 0, 0, 0)) CHECK(milliseconds(since) < 20000);
    for (u64 since = ticks(); released(out) != &last; call_sleep(2 * MILLISECOND, 0, 0, 0)) CHECK(milliseconds(since) < 20000);
    set_buffer(&buffer, samples, sizeof samples, sizeof samples);
    CHECK(append(out, &buffer) == 1);
    CHECK(open_from_stack(&h, &frame, &p, work[0], sizeof work[0]) == 0 && start_renderer(h) == 0);
    u64 start = ticks();
    for (int i = 0; i < 20; i++) CHECK(frame_within(&frame, 200) && update(h, &tone) == 0);
    CHECK(milliseconds(start) < 300);
    CHECK(!is_free(h.renderer));
    close_renderer(h), close_sound(out);
    // The SDK's memory is gone with it.
    CHECK(is_free(h.renderer));
    call_close(frame.reader, 0, 0, 0), call_close(frame.writer, 0, 0, 0);
    return 1;
}

// With no handle left, nothing that needs an event may seem to work.
static int without_handles(void) {
    static u32 ends[4096][2];
    static struct event e;
    static u8 out[128] __attribute__((aligned(16)));
    struct sound_parameter wanted;
    struct parameter p = usual();
    struct handle h;
    u32 count = 0;
    sound_defaults(&wanted);
    while (count < 4096 && call_create_event(&ends[count][0], &ends[count][1]) == 0) count++;
    CHECK(count > 100 && count < 4096);
    u32 opened = open_with_event(&h, &e, &p, work[0], sizeof work[0]), watched = watch_devices(&e), played = open_sound(out, &e, &wanted);
    while (count-- > 0) call_close(ends[count][0], 0, 0, 0), call_close(ends[count][1], 0, 0, 0);
    CHECK(opened != 0 && watched != 0 && played != 0);
    // It took no place: all four are free.
    struct handle four[4];
    for (int i = 0; i < 4; i++) CHECK(open_renderer(&four[i], &p, work[i], sizeof work[i]) == 0);
    for (int i = 0; i < 4; i++) close_renderer(four[i]);
    return 1;
}

static int wrong_use(void) {
    struct parameter p = usual();
    struct handle h;
    CHECK(open_renderer(NOWHERE, &p, work[0], sizeof work[0]) != 0 && open_renderer(&h, NOWHERE, work[0], sizeof work[0]) != 0);
    CHECK(open_with_event(&h, NOWHERE, &p, work[0], sizeof work[0]) != 0);
    // It still opens without usable memory, and is silent.
    CHECK(open_renderer(&h, &p, NOWHERE, 0x1000) == 0 && update(h, &tone) == 0 && update(h, &tone) == 0);
    close_renderer(h);
    // Nor does it leave a program waiting, even one that has nothing to pass.
    struct event frame;
    CHECK(open_from_stack(&h, &frame, &p, NOWHERE, 0x1000) == 0 && start_renderer(h) == 0);
    u64 start = ticks();
    for (int i = 0; i < 100; i++) CHECK(next_frame(&frame) && (i % 2 || update(h, &tone) == 0));
    CHECK(milliseconds(start) >= 400);
    stop_renderer(h), call_sleep(20 * MILLISECOND, 0, 0, 0), call_reset_signal(frame.reader, 0, 0, 0);
    CHECK(!frame_within(&frame, 50));
    close_renderer(h);
    CHECK(load(&sdk_counts()->threads) == 0);

    static char names[4][256];
    CHECK(list_devices(names, 4) == 3 && list_devices(names, 1) == 1 && list_devices(names, -1) == 0 && list_devices(NOWHERE, 1) == 0);
    active_device(names[3]), active_device(NOWHERE);
    CHECK(names[3][0] == 'A' && names[3][5] == 'T' && active_channels() == 2);
    CHECK(device_volume(names[3]) == 1.0f && device_volume("Other") == 1.0f && device_volume(NOWHERE) == 1.0f);
    set_device_volume(names[3], 0.5f), set_device_volume(NOWHERE, 0.1f);
    CHECK(device_volume(names[3]) == 0.5f);
    set_device_volume(names[3], 1.0f);
    static struct event change;
    u32 index;
    CHECK(watch_devices(NOWHERE) != 0 && watch_devices(&change) == 0 && watch_devices(&change) != 0 && call_wait(&index, &change.reader, 1, 0) == TIMED_OUT);
    return 1;
}

static int decodes(void) {
    struct counts *n = sdk_counts();
    static u64 decoders[66][2];
    static u8 memory[0x10000] __attribute__((aligned(16)));
    static s16 out[960 * 2];
    const u8 packet[12] = {0, 0, 0, 4, 0, 0, 0, 0, 1, 2, 3, 42};
    u64 used = 0, size = hardware_size(48000, 2, 0);
    s32 samples = 0;
    CHECK(size > 0 && size <= sizeof memory);
    CHECK(hardware_decode(decoders[0], &used, &samples, out, sizeof out, packet, sizeof packet) != 0);
    CHECK(hardware_start(decoders[0], 48000, 2, memory, 16, 0) != 0 && hardware_rate(decoders[0]) == 0 && hardware_start(NOWHERE, 48000, 2, memory, size, 0) != 0);
    CHECK(hardware_start(decoders[0], 48000, 2, memory, size, 0) == 0 && hardware_start(decoders[1], 24000, 1, memory, size, 0) == 0);
    CHECK(hardware_rate(decoders[0]) == 48000 && hardware_channels(decoders[0]) == 2 && hardware_rate(decoders[1]) == 24000 && hardware_channels(decoders[1]) == 1);
    CHECK(hardware_decode(decoders[0], &used, &samples, out, sizeof out, packet, sizeof packet) == 0 && used == sizeof packet && samples == 960 && out[1919] == 42);
    hardware_reset(decoders[0]);
    CHECK(hardware_decode(decoders[0], &used, &samples, out, sizeof out, packet, sizeof packet) == 0 && out[0] == 43);
    CHECK(hardware_decode(decoders[0], &used, &samples, out, 100, packet, sizeof packet) != 0);
    // Nothing of the program's object was touched.
    CHECK(decoders[0][0] == 0 && decoders[0][1] == 0);
    // One over again, as a program may that has forgotten it, and too many.
    CHECK(hardware_start(decoders[1], 48000, 1, memory, size, 0) == 0 && hardware_rate(decoders[1]) == 48000);
    for (int i = 2; i < 66; i++) CHECK((hardware_start(decoders[i], 48000, 1, memory, size, 0) == 0) == (i < 64));
    for (int i = 0; i < 66; i++) hardware_end(decoders[i]);
    hardware_end(NOWHERE), hardware_reset(NOWHERE);
    CHECK(load(&n->decoders) == 0 && load(&n->strangers) == 0 && hardware_channels(decoders[5]) == 0);
    return 1;
}

static void say_number(const char *text, u64 v) {
    char out[96];
    u32 n = 0;
    for (; *text; text++) out[n++] = *text;
    for (u64 digit = 1000000; digit; digit /= 10) out[n++] = (char)('0' + v / digit % 10);
    out[n++] = '\n';
    call_print((u64)out, n, 0, 0);
}

static void play_on(void) {
    struct parameter p = usual();
    struct handle h;
    struct event frame;
    if (open_from_stack(&h, &frame, &p, work[0], renderer_size(&p)) != 0 || start_renderer(h) != 0) return;
    for (;;) {
        u64 start = ticks();
        for (int i = 0; i < 200; i++) if (!next_frame(&frame)) say_number("no frame for two seconds ", 0); else update(h, &tone);
        say_number("milliseconds for 200 frames ", milliseconds(start));
    }
}

// What the program gets must work, even if it is silent.
static int in_silence(struct parameter p) {
    struct handle h;
    struct event frame;
    CHECK(open_from_stack(&h, &frame, &p, work[0], sizeof work[0]) == 0 && start_renderer(h) == 0 && renderer_state(h) == 0);
    u64 start = ticks();
    for (int i = 0; i < 1100; i++) CHECK(next_frame(&frame) && update(h, &tone) == 0);
    CHECK(milliseconds(start) >= 4500);
    stop_renderer(h);
    CHECK(renderer_state(h) == 1);
    close_renderer(h);
    CHECK(load(&sdk_counts()->threads) == 0 && load(&sdk_counts()->strangers) == 0);
    return 1;
}

static int refusals(void) {
    struct parameter unknown = usual(), refused = usual(), newer = usual();
    unknown.revision = 5, refused.effects = 99, newer.processor = 7;
    return in_silence(unknown) && in_silence(refused) && in_silence(newer);
}

EXPORT void nnMain(void) {
    u64 what = bogo_host_argument();
    struct parameter hidden = usual();
    hidden.performance = 77;
    if (what == 1) { play_on(); return; }
    if (what == 2 ? in_silence(hidden) : what == 3 ? refusals() : plays() && again_and_several() && after_other_sound() && without_handles() && wrong_use() && decodes()) call_print((u64)"sound: all right\n", 17, 0, 0);
}

HIDDEN int fixture_entry(void) { return 99; }
