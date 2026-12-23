// A small game for the app: carry a lantern over a lake at night and gather the lights. A finger, a
// gamepad or the arrow keys move it. Everything is drawn and played by this file.
//
// With 1 as the host's argument it checks itself instead, following the steps in tests/scene.py. It
// prints what it sees and returns 0, or the number of the step that went wrong.
#define MEMORY_FUNCTIONS
#define MARK_SCALE 1
#include "steps.h"

#define WIDTH 640
#define HEIGHT 360
#define SHORE 236
#define LIGHTS 9
#define STARS 110
#define SPARKS 48

static u32 picture[WIDTH * HEIGHT], sky[WIDTH * SHORE];

// Numbers

static u32 seed = 7;
static u32 any(u32 below) {
    seed = seed * 1664525 + 1013904223;
    return (seed >> 8) % below;
}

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
static u32 next_spark;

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

// The scene with marks that a screenshot can be checked against: a colour in each corner, and a dot
// for the lantern.
static void marked_frame(void) {
    static s32 time;
    lantern_x = (float)mark_x, lantern_y = (float)mark_y;
    draw(time++);
    block(0, 0, 24, color(255, 0, 0)), block(WIDTH - 24, 0, 24, color(0, 255, 0));
    block(0, HEIGHT - 24, 24, color(0, 0, 255)), block(WIDTH - 24, HEIGHT - 24, 24, color(255, 255, 255));
    block(mark_x - 6, mark_y - 6, 13, color(255, 0, 255));
    bogo_video_present(picture, WIDTH, HEIGHT);
    bogo_video_wait();
    bogo_input_state(&now);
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
    return follow_steps(mode == 2);
}
