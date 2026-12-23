// A small game for the app: carry a lantern over a lake at night and gather the lights. A finger, a
// gamepad or the arrow keys move it. Everything is drawn and played by this file.
//
// With 1 as the host's argument it checks itself instead, following the steps in tests/run.sh. It
// prints what it sees and returns 0, or the number of the step that went wrong.
#define MEMORY_FUNCTIONS
#include "app.h"

#define WIDTH 640
#define HEIGHT 360
#define SHORE 236
#define LIGHTS 9
#define STARS 110
#define SPARKS 48

static u32 picture[WIDTH * HEIGHT], sky[WIDTH * SHORE];

static char line[160];
static u32 used;

// Numbers

static u32 seed = 7;
static u32 any(u32 below) {
    seed = seed * 1664525 + 1013904223;
    return (seed >> 8) % below;
}

// One turn is 1024 steps.
static float sine(s32 at) {
    at &= 1023;
    float sign = at < 512 ? 1.0f : -1.0f, x = (float)(at & 511) / 512.0f;
    // Close enough to a sine for waves of water and sound.
    float y = 4.0f * x * (1.0f - x);
    return sign * (0.775f * y + 0.225f * y * y);
}

static float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

static float root(float v) {
    float r;
    __asm__("fsqrt %s0, %s1" : "=w"(r) : "w"(v));
    return r;
}

// Drawing

static u32 color(u32 r, u32 g, u32 b) { return r | g << 8 | b << 16 | 0xff000000; }

static u32 mix(u32 a, u32 b, u32 part) {
    u32 rb = ((a & 0xff00ff) * (256 - part) + (b & 0xff00ff) * part) >> 8 & 0xff00ff;
    u32 g = ((a & 0xff00) * (256 - part) + (b & 0xff00) * part) >> 8 & 0xff00;
    return rb | g | 0xff000000;
}

static void add_light(s32 x, s32 y, u32 r, u32 g, u32 b, u32 part) {
    if (x < 0 || x >= WIDTH || y < 0 || y >= SHORE) return;
    u32 *p = &picture[y * WIDTH + x], v = *p;
    u32 nr = (v & 255) + (r * part >> 8), ng = (v >> 8 & 255) + (g * part >> 8), nb = (v >> 16 & 255) + (b * part >> 8);
    *p = color(nr > 255 ? 255 : nr, ng > 255 ? 255 : ng, nb > 255 ? 255 : nb);
}

// A soft round light with a bright middle.
static void glow(float x, float y, float radius, u32 r, u32 g, u32 b, float strength) {
    s32 reach = (s32)radius;
    for (s32 dy = -reach; dy <= reach; dy++)
        for (s32 dx = -reach; dx <= reach; dx++) {
            float far = (float)(dx * dx + dy * dy) / (radius * radius);
            if (far >= 1.0f) continue;
            float near = 1.0f - far;
            add_light((s32)x + dx, (s32)y + dy, r, g, b, (u32)(near * near * near * strength * 256.0f));
        }
}

static void block(s32 x, s32 y, s32 size, u32 value) {
    for (s32 j = y; j < y + size; j++)
        for (s32 i = x; i < x + size; i++)
            if (i >= 0 && i < WIDTH && j >= 0 && j < HEIGHT) picture[j * WIDTH + i] = value;
}

static void paint_sky(void) {
    static const u32 stops[4] = {0xff2a1408, 0xff5a2c1c, 0xff8a4a5c, 0xff7a86e8};
    for (s32 y = 0; y < SHORE; y++) {
        u32 at = (u32)y * 767 / SHORE, i = at >> 8;
        u32 line = mix(stops[i], stops[i + 1], at & 255);
        for (s32 x = 0; x < WIDTH; x++) {
            // Breaks up the bands of a slow gradient.
            u32 grain = any(3);
            sky[y * WIDTH + x] = line + (grain | grain << 8 | grain << 16);
        }
    }
    for (s32 y = -30; y <= 30; y++)
        for (s32 x = -30; x <= 30; x++) {
            float d = root((float)(x * x + y * y));
            if (d > 27.5f) continue;
            float crater = sine(x * 23 + 100) * sine(y * 31 + 300);
            u32 dim = crater > 0.45f ? 24 : 0;
            sky[(74 + y) * WIDTH + 488 + x] = mix(sky[(74 + y) * WIDTH + 488 + x], color(255 - dim, 246 - dim, 222 - dim), (u32)(clamp(27.5f - d, 0, 1) * 256));
        }
}

static struct { s32 x, y, phase; } stars[STARS];

static void draw_sky(s32 time) {
    for (u32 i = 0; i < WIDTH * SHORE; i++) picture[i] = sky[i];
    glow(488, 74, 90, 120, 110, 130, 0.45f);
    for (u32 i = 0; i < STARS; i++) {
        u32 bright = (u32)(150.0f + 100.0f * sine(time / 2 + stars[i].phase));
        add_light(stars[i].x, stars[i].y, 255, 250, 235, bright);
        if (i % 9 == 0) {
            add_light(stars[i].x + 1, stars[i].y, 255, 250, 235, bright / 3), add_light(stars[i].x - 1, stars[i].y, 255, 250, 235, bright / 3);
            add_light(stars[i].x, stars[i].y + 1, 255, 250, 235, bright / 3), add_light(stars[i].x, stars[i].y - 1, 255, 250, 235, bright / 3);
        }
    }
}

// Hills further back move less when the lantern moves.
static void draw_hills(float look) {
    static const struct { s32 base, high, wide; u32 value; float depth; } layers[3] = {
        {176, 34, 3, 0xff6a4452, 0.05f}, {200, 26, 5, 0xff462c30, 0.12f}, {222, 15, 9, 0xff241614, 0.25f}};
    for (u32 n = 0; n < 3; n++)
        for (s32 x = 0; x < WIDTH; x++) {
            s32 at = x + (s32)(look * layers[n].depth) + 4000 * (s32)n;
            float shape = 0.6f * sine(at * layers[n].wide / 2) + 0.3f * sine(at * layers[n].wide + 200) + 0.1f * sine(at * layers[n].wide * 4);
            s32 top = layers[n].base - (s32)(shape * (float)layers[n].high);
            // Fir trees on the nearest one.
            if (n == 2) {
                s32 tree = (at % 23 + 23) % 23 - 11, tall = 8 + (s32)(6.0f * sine(at / 23 * 211));
                s32 width = tree < 0 ? -tree : tree;
                if (width * 3 < tall) top -= tall - width * 3;
            }
            for (s32 y = top; y < SHORE; y++) picture[y * WIDTH + x] = mix(layers[n].value, 0xff8a6a70, y > top + 40 ? 40 : (u32)(y - top));
        }
}

// The lake shows everything above it, darker and wavy.
static void draw_lake(s32 time) {
    for (s32 y = SHORE; y < HEIGHT; y++) {
        s32 depth = y - SHORE;
        s32 from = SHORE - 1 - depth * (SHORE - 20) / (HEIGHT - SHORE);
        float wave = sine(depth * depth / 5 + 6000 / (depth + 8) - time * 3) * (1.0f + (float)depth * 0.07f);
        s32 shift = (s32)wave;
        u32 dark = 90 + (u32)depth / 2 + (wave > 0 ? 10 : 0);
        for (s32 x = 0; x < WIDTH; x++) {
            s32 i = x + shift;
            i = i < 0 ? 0 : i >= WIDTH ? WIDTH - 1 : i;
            picture[y * WIDTH + x] = mix(picture[from * WIDTH + i], 0xff301808, dark);
        }
    }
}

// The game

static struct { float x, y; s32 phase; } lights[LIGHTS];
static struct { float x, y, dx, dy, life; } sparks[SPARKS];
static float lantern_x = 200, lantern_y = 150, speed_x, speed_y;
static u32 gathered, next_spark;

static void place_light(u32 i) {
    lights[i].x = 30.0f + (float)any(WIDTH - 60);
    lights[i].y = 24.0f + (float)any(150);
    lights[i].phase = (s32)any(1024);
}

static void spark(float x, float y, float push) {
    sparks[next_spark].x = x, sparks[next_spark].y = y, sparks[next_spark].life = 1;
    s32 turn = (s32)any(1024);
    sparks[next_spark].dx = push * sine(turn), sparks[next_spark].dy = push * sine(turn + 256);
    next_spark = (next_spark + 1) % SPARKS;
}

// Sound

#define RATE 48000
static short sound[1024 * 2];
static u32 sound_time, chimed, chime_left, chime_note;
static float voices[4];

static float note(u32 n) {
    // A pentatonic scale from A3 up.
    static const float steps[5] = {220.0f, 246.94f, 277.18f, 329.63f, 369.99f};
    float f = steps[n % 5];
    for (n /= 5; n; n--) f *= 2;
    return f;
}

static float play_voice(u32 i, float frequency) {
    voices[i] += frequency * 1024.0f / RATE;
    if (voices[i] >= 1024.0f) voices[i] -= 1024.0f;
    return sine((s32)voices[i]);
}

// Slow notes over a low one, and a chime for each light. Runs on its own thread, so that slow
// drawing doesn't interrupt it, and keeps a tenth of a second ready.
static void plays(void *unused) {
    (void)unused;
    static const u8 tune[16] = {0, 2, 4, 5, 7, 5, 4, 2, 1, 3, 5, 6, 8, 6, 5, 3};
    for (;;) {
        if (bogo_audio_queued() >= RATE / 10) {
            call_sleep(5 * MILLISECOND, 0, 0, 0);
            continue;
        }
        u32 gather_now = load(&gathered);
        if (gather_now != chimed) chimed = gather_now, chime_note = 10 + chimed % 5, chime_left = RATE;
        for (u32 i = 0; i < 1024; i++) {
            u32 at = sound_time + i, beat = at / (RATE / 3), within = at % (RATE / 3);
            float fade = 1.0f - (float)within / (RATE / 3), begin = clamp((float)within / 400.0f, 0, 1);
            float v = 0.16f * play_voice(0, note(tune[beat % 16])) * fade * fade * begin;
            v += 0.07f * play_voice(1, note(tune[beat / 8 * 8 % 16]) / 2);
            if (chime_left) {
                float left = (float)chime_left / RATE;
                v += 0.2f * left * left * (play_voice(2, note(chime_note)) + 0.4f * play_voice(3, note(chime_note) * 3));
                chime_left--;
            }
            float side = 0.15f * sine((s32)(at / 256));
            sound[i * 2] = (short)(v * (1 - side) * 30000), sound[i * 2 + 1] = (short)(v * (1 + side) * 30000);
        }
        bogo_audio_play(sound, 1024);
        store(&sound_time, sound_time + 1024);
    }
}

static u8 sound_stack[16384] __attribute__((aligned(16)));

static int start_sound(void) {
    u32 thread;
    return call_create_thread(&thread, plays, 0, sound_stack + sizeof sound_stack, 40, 1) == 0 && call_start_thread(thread, 0, 0, 0) == 0;
}

static void move(const struct input *in) {
    float want_x = (float)in->left_x / 32767.0f, want_y = -(float)in->left_y / 32767.0f;
    if (in->buttons & BUTTON_LEFT) want_x = -1;
    if (in->buttons & BUTTON_RIGHT) want_x = 1;
    if (in->buttons & BUTTON_UP) want_y = -1;
    if (in->buttons & BUTTON_DOWN) want_y = 1;
    if (in->touch_count) {
        want_x = clamp(((float)in->touches[0].x - lantern_x) / 40.0f, -1.6f, 1.6f);
        want_y = clamp(((float)in->touches[0].y - lantern_y) / 40.0f, -1.6f, 1.6f);
    }
    speed_x += (want_x * 5.0f - speed_x) * 0.18f, speed_y += (want_y * 5.0f - speed_y) * 0.18f;
    lantern_x = clamp(lantern_x + speed_x, 10, WIDTH - 10), lantern_y = clamp(lantern_y + speed_y, 14, SHORE - 14);
}

static void gather(void) {
    for (u32 i = 0; i < LIGHTS; i++) {
        float dx = lights[i].x - lantern_x, dy = lights[i].y - lantern_y;
        if (dx * dx + dy * dy > 22 * 22) continue;
        for (u32 n = 0; n < 14; n++) spark(lights[i].x, lights[i].y, 2.6f);
        store(&gathered, gathered + 1);
        place_light(i);
    }
}

static void draw(s32 time) {
    draw_sky(time);
    draw_hills(lantern_x);
    for (u32 i = 0; i < LIGHTS; i++) {
        float y = lights[i].y + 5.0f * sine(time * 4 + lights[i].phase);
        float pulse = 0.75f + 0.2f * sine(time * 7 + lights[i].phase);
        glow(lights[i].x, y, 17, 90, 220, 255, 0.55f * pulse);
        glow(lights[i].x, y, 5, 220, 255, 255, pulse);
    }
    for (u32 i = 0; i < SPARKS; i++) {
        if (sparks[i].life <= 0) continue;
        glow(sparks[i].x, sparks[i].y, 4, 255, 190, 110, sparks[i].life);
        sparks[i].x += sparks[i].dx, sparks[i].y += sparks[i].dy, sparks[i].dy += 0.04f, sparks[i].life -= 0.03f;
    }
    float flicker = 0.92f + 0.08f * sine(time * 31);
    glow(lantern_x, lantern_y, 62, 255, 140, 50, 0.5f * flicker);
    glow(lantern_x, lantern_y, 13, 255, 225, 160, 1.3f);
    draw_lake(time);
    for (u32 i = 0; i < gathered && i < 40; i++) block(14 + (s32)i * 9, 12, 5, 0xffc8f0ff);
}

static void prepare(void) {
    paint_sky();
    for (u32 i = 0; i < STARS; i++) stars[i].x = (s32)any(WIDTH), stars[i].y = (s32)any(170), stars[i].phase = (s32)any(1024);
    for (u32 i = 0; i < LIGHTS; i++) place_light(i);
}

static void frame(s32 time) {
    draw(time);
    bogo_video_present(picture, WIDTH, HEIGHT);
    bogo_video_wait();
}

static int run_game(void) {
    struct input in;
    for (s32 time = 0;; time++) {
        bogo_input_state(&in);
        move(&in);
        gather();
        if (time % 3 == 0) spark(lantern_x, lantern_y + 6, 0.5f);
        frame(time);
    }
}

// Checking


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

static struct input now;

// The scene with marks that a screenshot can be checked against: a colour in each corner, and a dot
// for the lantern.
static void marked_frame(void) {
    static s32 time;
    draw(time++);
    block(0, 0, 24, color(255, 0, 0)), block(WIDTH - 24, 0, 24, color(0, 255, 0));
    block(0, HEIGHT - 24, 24, color(0, 0, 255)), block(WIDTH - 24, HEIGHT - 24, 24, color(255, 255, 255));
    block((s32)lantern_x - 6, (s32)lantern_y - 6, 13, color(255, 0, 255));
    bogo_video_present(picture, WIDTH, HEIGHT);
    bogo_video_wait();
    bogo_input_state(&now);
}

// Moves the lantern, and says so once that can be seen.
static void go_to(const char *what, s32 x, s32 y) {
    lantern_x = (float)x, lantern_y = (float)y;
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
    go_to("touch", now.touches[0].x, now.touches[0].y);
    while (now.touch_count != 0 && ticks() - start < MINUTE) marked_frame();
    CHECK(now.touch_count == 0);
    return 1;
}

// Everything a gamepad has, held at once by the test's virtual one.
static int check_gamepad(void) {
    const u32 all = BUTTON_B | BUTTON_X | BUTTON_Y | BUTTON_L1 | BUTTON_R1 | BUTTON_R2 | BUTTON_SELECT | BUTTON_LEFT_STICK | BUTTON_RIGHT_STICK | BUTTON_LEFT | BUTTON_UP;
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
    // Only that drawing goes on: a busy machine is slow.
    CHECK(frames > 3);
    CHECK(played > RATE * 9 / 10 && played < RATE * 11 / 10);
    return 1;
}

// Pauses until START. Time outside goes on, but not here.
static int check_pauses(void) {
    u64 pauses = 0;
    for (;;) {
        u64 inside = ticks(), outside = bogo_host_time();
        marked_frame();
        inside = (ticks() - inside) / TICKS_PER_MILLISECOND, outside = (bogo_host_time() - outside) / 1000000;
        if (outside > 1200) {
            say("paused, and saw", (s64)outside, (s64)inside);
            CHECK(inside < 700);
            pauses++;
        }
        if (now.buttons & BUTTON_START) break;
    }
    say("pauses, and position", (s64)pauses, (s64)lantern_x);
    return 1;
}

static int bad_arguments(void) {
    CHECK(bogo_video_present(0, WIDTH, HEIGHT) == -1ul);
    CHECK(bogo_video_present(picture, 0, HEIGHT) == -1ul && bogo_video_present(picture, 5000, 1) == -1ul);
    CHECK(bogo_video_present(picture, 4096, 4096) == -1ul);
    CHECK(bogo_input_state(0) == -1ul && bogo_input_state((struct input *)((u8 *)&now + 1)) == -1ul);
    CHECK(bogo_audio_play((const short *)8, 10) == -1 && bogo_audio_play((const short *)line, 0) == 0);
    return 1;
}

HIDDEN int fixture_entry(void) {
    prepare();
    if (!start_sound()) return 7;
    u64 mode = bogo_host_argument();
    if (mode == 0) return run_game();
    if (!bad_arguments()) return 1;
    go_to("ready", 220, 180);
    if (!check_input()) return 2;
    if (mode == 2 && !check_gamepad()) return 3;
    if (!check_rates()) return 4;
    say("ready to pause", 0, 0);
    if (!check_pauses()) return 5;
    if (!check_rates()) return 6;
    return 0;
}
