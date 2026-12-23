// A small island at sunset, drawn by the GPU: carry a light around and gather the others. The left
// stick or the arrow keys move it, a finger or the right stick turns the view, and A makes the
// crystal flash and ring. Every shape and texture is made here.
//
// The host's argument picks what happens: 0 plays, 1 and 2 follow the steps in tests/scene.py, 2 with
// a gamepad, and 3 draws fixed moments, prints their colours for tests/pictures.py and times frames.
#define MEMORY_FUNCTIONS
#define MARK_SCALE 2
#include "steps.h"
#include "box.h"
#include "gfx.h"
#include "shaders.h"

#define WIDTH 1280
#define HEIGHT 720
#define MIRROR_WIDTH 640
#define MIRROR_HEIGHT 360
#define BLOOM_WIDTH 320
#define BLOOM_HEIGHT 180
#define SHADOW_SIDE 1024
#define LIGHTS 6
#define LANTERNS 12
#define FIREFLIES 40
#define GLOWS (LIGHTS + LANTERNS + FIREFLIES)
#define THINGS (LANTERNS + 3)
// The program is at most two frames ahead, so a third is always free.
#define FRAMES 3
#define SECOND 1000000000ul

// Numbers

typedef struct { float x, y, z; } vec;

#define PI 3.14159265f
#define FULL_TURN 6.28318531f

static float root(float v) {
    float r;
    __asm__("fsqrt %s0, %s1" : "=w"(r) : "w"(v));
    return r;
}

static float floor_of(float v) {
    float r;
    __asm__("frintm %s0, %s1" : "=w"(r) : "w"(v));
    return r;
}

static float sin_of(float v) {
    v -= FULL_TURN * floor_of(v / FULL_TURN + 0.5f);
    if (v > PI / 2) v = PI - v;
    if (v < -PI / 2) v = -PI - v;
    float s = v * v;
    return v * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72))));
}

static float cos_of(float v) { return sin_of(v + PI / 2); }

static float smooth(float low, float high, float v) {
    v = clamp((v - low) / (high - low), 0, 1);
    return v * v * (3 - 2 * v);
}

static float mix(float a, float b, float part) { return a + (b - a) * part; }
static vec add(vec a, vec b) { return (vec){a.x + b.x, a.y + b.y, a.z + b.z}; }
static vec scaled(vec a, float by) { return (vec){a.x * by, a.y * by, a.z * by}; }
static float dot(vec a, vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static vec cross(vec a, vec b) { return (vec){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static vec unit(vec a) { return scaled(a, 1 / root(dot(a, a) + 1e-12f)); }

static u32 seed = 7;
static u32 any(u32 below) {
    seed = seed * 1664525 + 1013904223;
    return (seed >> 8) % below;
}

static float random_at(s32 x, s32 y, u32 salt) {
    u32 h = (u32)x * 374761393u + (u32)y * 668265263u + salt * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return (float)((h ^ h >> 16) & 0xffff) / 65535.0f;
}

// Smooth noise from 0 to 1 that repeats after `period`.
static float noise(float x, float y, s32 period, u32 salt) {
    float fx = floor_of(x), fy = floor_of(y), u = smooth(0, 1, x - fx), v = smooth(0, 1, y - fy);
    s32 x0 = ((s32)fx % period + period) % period, y0 = ((s32)fy % period + period) % period;
    s32 x1 = (x0 + 1) % period, y1 = (y0 + 1) % period;
    return mix(mix(random_at(x0, y0, salt), random_at(x1, y0, salt), u), mix(random_at(x0, y1, salt), random_at(x1, y1, salt), u), v);
}

// Matrices, by columns.
typedef struct { float m[16]; } matrix;

static matrix product(matrix a, matrix b) {
    matrix out;
    for (u32 c = 0; c < 4; c++)
        for (u32 r = 0; r < 4; r++)
            out.m[c * 4 + r] = a.m[r] * b.m[c * 4] + a.m[4 + r] * b.m[c * 4 + 1] + a.m[8 + r] * b.m[c * 4 + 2] + a.m[12 + r] * b.m[c * 4 + 3];
    return out;
}

// Turned around Y, scaled and moved.
static matrix placed(vec at, float turn, float size) {
    float c = cos_of(turn) * size, s = sin_of(turn) * size;
    return (matrix){{c, 0, -s, 0, 0, size, 0, 0, s, 0, c, 0, at.x, at.y, at.z, 1}};
}

// GPU memory

static u8 *memory;
static u64 memory_used;
#define MEMORY_SIZE 0x4000000ul

static void *take(u64 size) {
    u8 *out = memory + memory_used;
    memory_used += (size + 4095) & ~4095ul;
    return out;
}

// Block-linear textures

#define BLOCK_GOBS 4

// Small levels use lower blocks: less than twice what they need.
static u32 gobs_for(u32 rows) {
    u32 g = BLOCK_GOBS;
    while (g && rows <= 8u << (g - 1)) g--;
    return g;
}

static u64 level_size(u32 row_bytes, u32 rows) {
    u32 block = 8u << gobs_for(rows);
    return (u64)((row_bytes + 63) / 64 * 64) * ((rows + block - 1) / block * block);
}

// Copies plain rows to a level: 64 bytes by 8 rows make a GOB, GOBs are stacked into blocks, and
// blocks go from left to right and then down.
static void tile(u8 *to, const u8 *from, u32 row_bytes, u32 rows) {
    u32 g = gobs_for(rows), blocks = (row_bytes + 63) / 64;
    for (u32 y = 0; y < rows; y++)
        for (u32 x = 0; x < row_bytes; x++) {
            u32 gob = (y / (8u << g) * blocks + x / 64) * (1u << g) + y % (8u << g) / 8;
            u32 within = x % 64 / 32 * 256 + y % 8 / 2 * 64 + x % 32 / 16 * 32 + y % 2 * 16 + x % 16;
            to[(u64)gob * 512 + within] = from[y * row_bytes + x];
        }
}

static struct gfx_texture new_texture(u32 format, u32 pixel_bytes, u32 width, u32 height, u32 levels) {
    u64 size = 0;
    for (u32 l = 0; l < levels; l++) size += level_size((width >> l) * pixel_bytes, height >> l);
    return (struct gfx_texture){.at = take(size), .format = format, .width = width, .height = height, .layers = 1, .levels = levels, .layout = BLOCK_GOBS};
}

#define DETAIL_SIDE 256
#define DETAIL_LEVELS 9
#define HEIGHTS_SIDE 128

static u8 plain[DETAIL_SIDE * DETAIL_SIDE * 4];
static struct gfx_texture detail, heights, shadow, mirror, mirror_depth, view, view_depth, bloom[2], final;

static u8 to_byte(float v) { return (u8)(clamp(v, 0, 1) * 255.0f + 0.5f); }

// Large stones in rows, with dark gaps.
static float masonry(u32 x, u32 y) {
    u32 row = y / 32, along = (x + row % 2 * 32) % DETAIL_SIDE, stone = along / 64;
    u32 dx = along % 64, dy = y % 32;
    u32 edge = dx < 64 - dx ? dx : 64 - dx, other = dy < 32 - dy ? dy : 32 - dy;
    float gap = smooth(0, 3.5f, (float)(edge < other ? edge : other));
    return gap * (0.55f + 0.25f * random_at((s32)stone, (s32)row, 3) + 0.2f * noise((float)x / 6, (float)y / 6, 43, 5));
}

// Four patterns in one texture, which repeats: grass, masonry, foliage, and broad noise.
static void make_detail(void) {
    for (u32 y = 0; y < DETAIL_SIDE; y++)
        for (u32 x = 0; x < DETAIL_SIDE; x++) {
            float fx = (float)x / DETAIL_SIDE, fy = (float)y / DETAIL_SIDE, broad = 0, part = 0.5f;
            for (s32 o = 4; o <= 128; o *= 2, part /= 2) broad += part * noise(fx * (float)o, fy * (float)o, o, (u32)o);
            u8 *p = &plain[(y * DETAIL_SIDE + x) * 4];
            p[0] = to_byte(0.35f + 0.3f * noise(fx * 128, fy * 32, 128, 1) + 0.35f * noise(fx * 64, fy * 64, 64, 2));
            p[1] = to_byte(masonry(x, y));
            p[2] = to_byte(0.3f + 0.4f * noise(fx * 128, fy * 128, 128, 7) + 0.4f * smooth(0.3f, 0.7f, noise(fx * 64, fy * 64, 64, 8)));
            p[3] = to_byte((broad - 0.5f) * 1.6f + 0.5f);
        }
    detail = new_texture(GFX_RGBA8, 4, DETAIL_SIDE, DETAIL_SIDE, DETAIL_LEVELS);
    u8 *to = detail.at;
    for (u32 side = DETAIL_SIDE;; side /= 2) {
        tile(to, plain, side * 4, side);
        to += level_size(side * 4, side);
        if (side == 1) break;
        // Each pixel of the next level is the middle of four.
        for (u32 y = 0; y < side / 2; y++)
            for (u32 x = 0; x < side / 2; x++)
                for (u32 c = 0; c < 4; c++) {
                    u32 i = (y * 2 * side + x * 2) * 4 + c;
                    plain[(y * side / 2 + x) * 4 + c] = (u8)((plain[i] + plain[i + 4] + plain[i + side * 4] + plain[i + side * 4 + 4] + 2) / 4);
                }
    }
}

// The island

static float ground(float x, float z) {
    float far = root(x * x + z * z) + 2.6f * (noise(x * 0.35f + 40, z * 0.35f + 40, 997, 11) - 0.5f);
    float h = -1.4f + 2.5f * smooth(12.5f, 5.0f, far) + 0.9f * (noise(x * 0.5f + 80, z * 0.5f + 80, 997, 12) - 0.4f) * smooth(13, 8, far);
    float dx = x + 6.2f, dz = z + 3.4f;
    h += 2.0f * smooth(4.2f, 0, root(dx * dx + dz * dz));
    // Level where the ruins stand.
    return mix(1.0f, h, smooth(4.6f, 6.4f, root(x * x + z * z)));
}

struct corner { float x, y, z; signed char normal[4]; float u, v; u32 paint; };
#define MAX_CORNERS 60000
#define MAX_INDICES 260000
static struct corner *corners;
static u32 *indices, corner_count, index_count;

enum { GRASS, STONE, LEAVES };

static u32 paint_of(float r, float g, float b, u32 kind) { return to_byte(r) | (u32)to_byte(g) << 8 | (u32)to_byte(b) << 16 | kind << 24; }

static u32 add_corner(vec p, vec n, float u, float v, u32 paint) {
    if (corner_count == MAX_CORNERS) return 0;
    n = unit(n);
    corners[corner_count] = (struct corner){p.x, p.y, p.z, {(signed char)(n.x * 127), (signed char)(n.y * 127), (signed char)(n.z * 127), 0}, u, v, paint};
    return corner_count++;
}

static void add_triangle(u32 a, u32 b, u32 c) {
    if (index_count + 3 > MAX_INDICES) return;
    indices[index_count++] = a, indices[index_count++] = b, indices[index_count++] = c;
}

static void add_quad(vec a, vec b, vec c, vec d, float u, float v, u32 paint) {
    vec n = cross(add(b, scaled(a, -1)), add(d, scaled(a, -1)));
    u32 i = add_corner(a, n, 0, 0, paint);
    add_corner(b, n, u, 0, paint), add_corner(c, n, u, v, paint), add_corner(d, n, 0, v, paint);
    add_triangle(i, i + 1, i + 2), add_triangle(i, i + 2, i + 3);
}

// A box that stands on `at`, turned around Y.
static void add_box(vec at, vec size, float turn, u32 paint) {
    vec x = scaled((vec){cos_of(turn), 0, -sin_of(turn)}, size.x / 2), z = scaled((vec){sin_of(turn), 0, cos_of(turn)}, size.z / 2), y = {0, size.y, 0};
    vec p[4] = {add(at, add(scaled(x, -1), scaled(z, -1))), add(at, add(x, scaled(z, -1))), add(at, add(x, z)), add(at, add(scaled(x, -1), z))};
    for (u32 i = 0; i < 4; i++) {
        vec a = p[(i + 1) % 4], b = p[i];
        add_quad(a, b, add(b, y), add(a, y), (i % 2 ? size.z : size.x) * 0.5f, size.y * 0.5f, paint);
    }
    add_quad(add(p[3], y), add(p[2], y), add(p[1], y), add(p[0], y), size.x * 0.5f, size.z * 0.5f, paint);
    add_quad(p[0], p[1], p[2], p[3], size.x * 0.5f, size.z * 0.5f, paint);
}

// A round side from `low` to `high` around a line, closed at the top.
static void add_tube(vec low, vec high, float low_width, float high_width, u32 sides, u32 paint) {
    u32 first = corner_count;
    float tall = high.y - low.y;
    for (u32 i = 0; i <= sides; i++) {
        float turn = FULL_TURN * (float)i / (float)sides, u = (float)i / (float)sides * floor_of(low_width * 4 + 1);
        vec out = {cos_of(turn), (low_width - high_width) / (tall + 0.001f), sin_of(turn)};
        vec flat = {out.x, 0, out.z};
        add_corner(add(low, scaled(flat, low_width)), out, u, 0, paint);
        add_corner(add(high, scaled(flat, high_width)), out, u, tall * 0.5f, paint);
    }
    for (u32 i = 0; i < sides; i++) {
        u32 a = first + i * 2;
        add_triangle(a, a + 1, a + 3), add_triangle(a, a + 3, a + 2);
    }
    u32 middle = add_corner(high, (vec){0, 1, 0}, 0, 0, paint), rim = corner_count;
    for (u32 i = 0; i <= sides; i++) {
        float turn = FULL_TURN * (float)i / (float)sides;
        vec flat = {cos_of(turn) * high_width, 0, sin_of(turn) * high_width};
        add_corner(add(high, flat), (vec){0, 1, 0}, flat.x * 0.5f, flat.z * 0.5f, paint);
    }
    for (u32 i = 0; i < sides; i++) add_triangle(middle, rim + i + 1, rim + i);
}

// A ball with bumps.
static void add_ball(vec at, vec size, float bumps, u32 rings, u32 salt, u32 paint) {
    u32 first = corner_count, sides = rings * 2;
    for (u32 j = 0; j <= rings; j++)
        for (u32 i = 0; i <= sides; i++) {
            float up = PI * (float)j / (float)rings, turn = FULL_TURN * (float)i / (float)sides;
            vec d = {sin_of(up) * cos_of(turn), cos_of(up), sin_of(up) * sin_of(turn)};
            // The poles and the seam must meet.
            float bump = 1 + bumps * (noise(d.x * 2.2f + 9, d.y * 2.2f + d.z * 2.9f + 9, 997, salt) - 0.5f);
            vec p = {d.x * size.x * bump, d.y * size.y * bump, d.z * size.z * bump};
            add_corner(add(at, p), (vec){d.x / size.x, d.y / size.y, d.z / size.z}, turn * size.x * 0.5f, up * size.y * 0.5f, paint);
        }
    for (u32 j = 0; j < rings; j++)
        for (u32 i = 0; i < sides; i++) {
            u32 a = first + j * (sides + 1) + i, b = a + sides + 1;
            add_triangle(a, a + 1, b + 1), add_triangle(a, b + 1, b);
        }
}

#define GRID 112
#define GRID_SIZE 30.0f

static u32 ground_paint(float x, float z, float h, vec n) {
    float change = noise(x * 0.8f + 60, z * 0.8f + 60, 997, 21), sand = smooth(0.42f, 0.16f, h + 0.12f * change), rock = smooth(0.86f, 0.70f, n.y);
    vec c = {mix(0.40f, 0.62f, change), mix(0.56f, 0.60f, change), 0.26f};
    c = add(scaled(c, 1 - rock), scaled((vec){0.60f, 0.54f, 0.52f}, rock));
    c = add(scaled(c, 1 - sand), scaled((vec){0.93f, 0.78f, 0.58f}, sand));
    return paint_of(c.x, c.y, c.z, GRASS);
}

static void add_ground(void) {
    u32 first = corner_count;
    for (u32 j = 0; j <= GRID; j++)
        for (u32 i = 0; i <= GRID; i++) {
            float x = ((float)i / GRID - 0.5f) * GRID_SIZE, z = ((float)j / GRID - 0.5f) * GRID_SIZE, h = ground(x, z);
            vec n = unit((vec){ground(x - 0.1f, z) - ground(x + 0.1f, z), 0.2f, ground(x, z - 0.1f) - ground(x, z + 0.1f)});
            add_corner((vec){x, h, z}, n, x * 0.4f, z * 0.4f, ground_paint(x, z, h, n));
        }
    for (u32 j = 0; j < GRID; j++)
        for (u32 i = 0; i < GRID; i++) {
            u32 a = first + j * (GRID + 1) + i, b = a + GRID + 1;
            // Nobody sees the bottom of the lake.
            if (corners[a].y < -1.2f && corners[b + 1].y < -1.2f) continue;
            add_triangle(a, b, b + 1), add_triangle(a, b + 1, a + 1);
        }
}

static void add_pillar(float x, float z, float tall, u32 salt) {
    u32 paint = paint_of(0.90f, 0.82f, 0.74f, STONE);
    vec at = {x, 1.38f, z}, top = {x, 1.38f + tall, z};
    add_box(at, (vec){0.95f, 0.2f, 0.95f}, 0.3f * (float)salt, paint);
    add_tube(add(at, (vec){0, 0.2f, 0}), top, 0.36f, 0.30f, 20, paint);
    if (tall > 2.5f) add_box(top, (vec){0.9f, 0.22f, 0.9f}, 0.3f * (float)salt, paint);
}

#define PILLARS 9
static vec pillar_at(u32 i) {
    float turn = FULL_TURN * ((float)i + 0.5f) / PILLARS;
    return (vec){cos_of(turn) * 3.45f, 0, sin_of(turn) * 3.45f};
}

static void add_ruins(void) {
    static const float tall[PILLARS] = {2.9f, 2.9f, 2.9f, 1.3f, 2.9f, 2.9f, 0.7f, 2.9f, 1.9f};
    u32 paint = paint_of(0.84f, 0.76f, 0.70f, STONE);
    add_tube((vec){0, 0.2f, 0}, (vec){0, 1.12f, 0}, 4.75f, 4.7f, 48, paint);
    add_tube((vec){0, 1.12f, 0}, (vec){0, 1.25f, 0}, 4.4f, 4.35f, 48, paint);
    add_tube((vec){0, 1.25f, 0}, (vec){0, 1.38f, 0}, 4.05f, 4.0f, 48, paint);
    add_tube((vec){0, 1.38f, 0}, (vec){0, 1.62f, 0}, 1.2f, 1.1f, 32, paint);
    add_tube((vec){0, 1.62f, 0}, (vec){0, 2.0f, 0}, 0.62f, 0.8f, 24, paint);
    for (u32 i = 0; i < PILLARS; i++) {
        vec a = pillar_at(i), b = pillar_at((i + 1) % PILLARS);
        add_pillar(a.x, a.z, tall[i], i);
        if (tall[i] < 2.5f || tall[(i + 1) % PILLARS] < 2.5f) continue;
        vec between = scaled(add(a, b), 0.5f), along = add(b, scaled(a, -1));
        between.y = 1.38f + 2.9f + 0.22f;
        // A turn around Y moves X towards -Z.
        float far = root(dot(along, along)), turn = (FULL_TURN * (float)(i + 1) / PILLARS) + PI / 2;
        add_box(between, (vec){far + 0.8f, 0.34f, 0.72f}, -turn, paint);
    }
    // A fallen pillar's drums.
    for (u32 i = 0; i < 3; i++) add_ball((vec){5.2f + 0.5f * (float)i, 1.0f, 2.0f + 0.9f * (float)i}, (vec){0.46f, 0.36f, 0.42f}, 0.5f, 8, i + 60, paint_of(0.80f, 0.74f, 0.70f, GRASS));
}

static void add_tree(float x, float z, float size, u32 salt) {
    static const vec leaves[4] = {{0.92f, 0.34f, 0.30f}, {0.95f, 0.52f, 0.28f}, {0.86f, 0.36f, 0.46f}, {0.96f, 0.66f, 0.36f}};
    float h = ground(x, z) - 0.1f, lean = (random_at((s32)salt, 1, 30) - 0.5f) * 0.7f;
    vec foot = {x, h, z}, fork = {x + lean * size, h + 1.5f * size, z + 0.2f * size};
    u32 bark = paint_of(0.46f, 0.34f, 0.32f, LEAVES);
    add_tube(foot, fork, 0.17f * size, 0.09f * size, 9, bark);
    vec c = leaves[salt % 4];
    for (u32 i = 0; i < 6; i++) {
        float turn = FULL_TURN * ((float)i / 5 + random_at((s32)salt, (s32)i, 31) * 0.1f), wide = i == 5 ? 0 : 0.62f;
        float shade = 0.88f + 0.16f * random_at((s32)salt, (s32)i, 32);
        vec at = add(fork, scaled((vec){cos_of(turn) * wide, (i == 5 ? 0.75f : 0.18f + 0.22f * random_at((s32)salt, (s32)i, 33)), sin_of(turn) * wide}, size));
        add_ball(at, scaled((vec){0.66f, 0.50f, 0.66f}, size), 0.55f, 9, salt * 7 + i, paint_of(c.x * shade, c.y * shade, c.z * shade, LEAVES));
    }
}

// The six-sided crystal, with flat sides.
static void add_crystal(void) {
    for (u32 i = 0; i < 6; i++) {
        float a = FULL_TURN * (float)i / 6, b = FULL_TURN * (float)(i + 1) / 6;
        vec p = {cos_of(a) * 0.62f, 0.25f, sin_of(a) * 0.62f}, q = {cos_of(b) * 0.62f, 0.25f, sin_of(b) * 0.62f};
        vec ends[2] = {{0, 1.35f, 0}, {0, -1.25f, 0}};
        for (u32 e = 0; e < 2; e++) {
            vec first = e ? p : q, second = e ? q : p, n = cross(add(second, scaled(first, -1)), add(ends[e], scaled(first, -1)));
            if (dot(n, add(p, q)) < 0) n = scaled(n, -1);
            u32 at = add_corner(first, n, (float)i * 0.3f, 0, 0);
            add_corner(second, n, (float)i * 0.3f + 0.3f, 0, 0), add_corner(ends[e], n, (float)i * 0.3f + 0.15f, 0.6f, 0);
            add_triangle(at, at + 1, at + 2);
        }
    }
}

static struct mesh { u32 first, count; } island, crystal, lantern, orb;

static struct mesh mesh_since(u32 first) { return (struct mesh){first, index_count - first}; }

static void make_shapes(void) {
    corners = take(MAX_CORNERS * sizeof *corners);
    indices = take(MAX_INDICES * sizeof *indices);
    add_ground();
    add_ruins();
    static const float trees[][3] = {
        {-6.6f, -3.6f, 1.5f}, {-8.0f, -1.6f, 1.1f}, {-4.9f, -5.7f, 1.2f}, {-7.6f, -5.4f, 0.95f}, {6.9f, -3.9f, 1.25f},
        {7.6f, -1.7f, 0.9f}, {-2.0f, 7.4f, 1.15f}, {-4.4f, 6.4f, 0.9f}, {2.3f, -7.6f, 1.05f}, {8.8f, 3.2f, 1.0f},
    };
    for (u32 i = 0; i < sizeof trees / sizeof trees[0]; i++) add_tree(trees[i][0], trees[i][1], trees[i][2], i);
    for (u32 i = 0; i < 16; i++) {
        float turn = (float)i * 2.4f, far = 8.6f + 3.4f * random_at((s32)i, 2, 40), size = 0.25f + 0.55f * random_at((s32)i, 3, 40);
        float x = cos_of(turn) * far, z = sin_of(turn) * far;
        add_ball((vec){x, ground(x, z), z}, (vec){size * 1.3f, size, size}, 0.8f, 8, i + 70, paint_of(0.56f, 0.52f, 0.54f, GRASS));
    }
    island = mesh_since(0);
    add_crystal();
    crystal = mesh_since(island.count);
    u32 first = index_count;
    add_box((vec){0, -0.04f, 0}, (vec){0.44f, 0.06f, 0.44f}, 0, paint_of(0.3f, 0.2f, 0.16f, STONE));
    add_box((vec){0, 0.02f, 0}, (vec){0.34f, 0.36f, 0.34f}, 0, paint_of(1, 0.75f, 0.45f, LEAVES));
    lantern = mesh_since(first);
    first = index_count;
    add_ball((vec){0, 0, 0}, (vec){0.13f, 0.13f, 0.13f}, 0, 8, 1, paint_of(1, 1, 1, LEAVES));
    orb = mesh_since(first);
}

static void make_heights(void) {
    for (u32 y = 0; y < HEIGHTS_SIDE; y++)
        for (u32 x = 0; x < HEIGHTS_SIDE; x++)
            plain[y * HEIGHTS_SIDE + x] = to_byte((ground(((float)x + 0.5f) / HEIGHTS_SIDE * 32 - 16, ((float)y + 0.5f) / HEIGHTS_SIDE * 32 - 16) + 1.5f) / 5);
    heights = new_texture(GFX_R8, 1, HEIGHTS_SIDE, HEIGHTS_SIDE, 1);
    tile(heights.at, plain, HEIGHTS_SIDE, HEIGHTS_SIDE);
}

// What the shaders read. The first is `Frame` in shaders/frame.glsl.
struct view {
    matrix view, shadow;
    float eye[4], sun[4], sun_color[4], above[4], below[4], fog[4], right[4], up[4], forward[4], light[LIGHTS][4], light_color[LIGHTS][4];
} __attribute__((aligned(256)));
struct thing { matrix model; float tint[4]; } __attribute__((aligned(256)));
struct step { float values[4]; } __attribute__((aligned(256)));
struct glow { float x, y, z, size, r, g, b, core; };
struct mark { float box[4], color[4]; } __attribute__((aligned(256)));

static struct frame {
    struct view seen, mirrored;
    struct thing things[THINGS];
    struct step steps[3];
    struct glow glows[GLOWS];
    struct mark marks[5];
} *frames;
static u64 frame_fences[FRAMES];
static u32 frame_count;
static float *square;

// The game

static vec firefly_home[FIREFLIES];
static vec wisp = {4.6f, 2.2f, 5.0f}, wisp_speed;
static float yaw = 0.62f, pitch = 0.13f, turning, flash;
static s32 last_x, last_y, held;
static int steered;

static void place_firefly(u32 i) {
    float turn = FULL_TURN * (float)any(1000) / 1000, far = 4.5f + (float)any(500) / 100;
    float x = cos_of(turn) * far, z = sin_of(turn) * far, h = ground(x, z);
    firefly_home[i] = (vec){x, (h > 0 ? h : 0) + 0.7f + (float)any(170) / 100, z};
}

static vec firefly_at(u32 i, float time) {
    float p = (float)i * 1.7f;
    return add(firefly_home[i], (vec){0.7f * sin_of(time * 0.5f + p), 0.25f * sin_of(time * 0.9f + p * 2), 0.7f * cos_of(time * 0.4f + p * 3)});
}

static vec crystal_at(float time) { return (vec){0, 5.6f + 0.16f * sin_of(time * 0.9f), 0}; }

static void move(const struct input *in, float time, float passed) {
    float x = (float)in->left_x / 32767, z = (float)in->left_y / 32767;
    if (in->buttons & BUTTON_LEFT) x = -1;
    if (in->buttons & BUTTON_RIGHT) x = 1;
    if (in->buttons & BUTTON_UP) z = 1;
    if (in->buttons & BUTTON_DOWN) z = -1;
    if (x * x + z * z > 0.02f) steered = 1;
    if (steered) {
        vec ahead = {-sin_of(yaw), 0, -cos_of(yaw)}, right = {-ahead.z, 0, ahead.x};
        vec want = scaled(add(scaled(right, x), scaled(ahead, z)), 6.5f);
        wisp_speed = add(wisp_speed, scaled(add(want, scaled(wisp_speed, -1)), clamp(passed * 5, 0, 1)));
        wisp = add(wisp, scaled(wisp_speed, passed));
        float far = root(wisp.x * wisp.x + wisp.z * wisp.z);
        if (far > 13) wisp.x *= 13 / far, wisp.z *= 13 / far;
    } else {
        wisp.x = cos_of(time * 0.35f + 0.9f) * 6.4f, wisp.z = sin_of(time * 0.35f + 0.9f) * 6.4f;
    }
    float h = ground(wisp.x, wisp.z);
    if (wisp.x * wisp.x + wisp.z * wisp.z < 20) h = 1.4f;
    wisp.y += ((h > 0 ? h : 0) + 1.15f + 0.15f * sin_of(time * 2) - wisp.y) * clamp(passed * 4, 0, 1);

    // A finger drags the view around, and lets it glide on.
    if (in->touch_count) {
        if (held) turning = -(float)(in->touches[0].x - last_x) * 0.005f / clamp(passed, 0.005f, 0.1f), pitch += (float)(in->touches[0].y - last_y) * 0.003f;
        last_x = in->touches[0].x, last_y = in->touches[0].y;
    } else {
        turning += (0.045f - turning) * clamp(passed * 2, 0, 1);
    }
    held = in->touch_count != 0;
    yaw += (turning - (float)in->right_x / 32767 * 2) * passed;
    pitch = clamp(pitch + (float)in->right_y / 32767 * passed, 0.05f, 1.1f);

    static u32 pressed;
    if (in->buttons & BUTTON_A) flash = 1;
    if (in->buttons & ~pressed & BUTTON_A) store(&struck, struck + 1);
    pressed = in->buttons;
    flash -= flash * clamp(passed * 1.5f, 0, 1);
    for (u32 i = 0; i < FIREFLIES; i++) {
        vec d = add(firefly_at(i, time), scaled(wisp, -1));
        if (dot(d, d) > 0.8f) continue;
        place_firefly(i);
        store(&gathered, gathered + 1);
        flash = flash < 0.35f ? 0.35f : flash;
    }
}

// Filling in a frame

#define PUT(to, ...) do { float v_[] = {__VA_ARGS__}; for (u32 k_ = 0; k_ < sizeof v_ / 4; k_++) (to)[k_] = v_[k_]; } while (0)

static void set_light(struct view *v, struct glow *g, u32 i, vec at, float strength, vec color, float size) {
    PUT(v->light[i], at.x, at.y, at.z, strength);
    PUT(v->light_color[i], color.x, color.y, color.z, 0);
    g[i] = (struct glow){at.x, at.y, at.z, size, color.x * 0.5f * strength / 3, color.y * 0.5f * strength / 3, color.z * 0.5f * strength / 3, 1.6f};
}

static vec sun_place(void) { return unit((vec){-0.52f, 0.19f, -0.83f}); }

static matrix shadow_matrix(vec sun) {
    vec right = unit(cross((vec){0, 1, 0}, sun)), up = cross(sun, right);
    const float size = 27, deep = 60;
    return (matrix){{right.x / size, -up.x / size, -sun.x / deep, 0, right.y / size, -up.y / size, -sun.y / deep, 0,
                     right.z / size, -up.z / size, -sun.z / deep, 0, 0.5f, 0.5f, 0.5f, 1}};
}

static void set_camera(struct view *v, int mirrored) {
    const float tall = 0.42f, wide = tall * WIDTH / HEIGHT, near = 0.5f, far = 700;
    vec aim = {0, 2.7f, 0}, out = {sin_of(yaw) * cos_of(pitch), sin_of(pitch), cos_of(yaw) * cos_of(pitch)}, eye = add(aim, scaled(out, 16.5f));
    vec forward = scaled(out, -1), right = unit(cross(forward, (vec){0, 1, 0})), up = cross(right, forward);
    matrix look = {{right.x, up.x, -forward.x, 0, right.y, up.y, -forward.y, 0, right.z, up.z, -forward.z, 0, -dot(right, eye), -dot(up, eye), dot(forward, eye), 1}};
    matrix lens = {{1 / wide, 0, 0, 0, 0, 1 / tall, 0, 0, 0, 0, far / (near - far), -1, 0, 0, near * far / (near - far), 0}};
    v->view = product(lens, look);
    // The world upside down, seen by the same camera.
    float side = mirrored ? -1 : 1;
    if (mirrored) v->view = product(v->view, (matrix){{1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}});
    PUT(v->eye, eye.x, eye.y * side, eye.z);
    PUT(v->right, right.x * wide, right.y * wide * side, right.z * wide, 0);
    PUT(v->up, up.x * tall, up.y * tall * side, up.z * tall, 0);
    PUT(v->forward, forward.x, forward.y * side, forward.z, 0);
}

static vec lantern_at(u32 i, float time) {
    float turn = (float)i * 2.399f + time * 0.012f, far = 11.6f + 6.5f * random_at((s32)i, 5, 50);
    return (vec){cos_of(turn) * far, 0.05f + 0.03f * sin_of(time * 1.4f + (float)i), sin_of(turn) * far};
}

static void fill_frame(struct frame *f, float time) {
    struct view *v = &f->seen;
    vec sun = sun_place(), c = crystal_at(time);
    set_camera(v, 0);
    v->shadow = shadow_matrix(sun);
    v->eye[3] = time;
    PUT(v->sun, sun.x, sun.y, sun.z, -100);
    PUT(v->sun_color, 3.3f, 1.65f, 0.80f, 0);
    PUT(v->above, 0.20f, 0.22f, 0.44f, 0);
    PUT(v->below, 0.11f, 0.075f, 0.10f, 0);
    PUT(v->fog, 0.92f, 0.92f, 1.0f, 0.0060f);

    vec warm = {1.0f, 0.55f, 0.22f}, cool = {0.35f, 0.75f, 1.0f};
    set_light(v, f->glows, 0, wisp, 4.0f + 1.5f * flash, (vec){0.55f, 1.0f, 0.75f}, 0.95f);
    set_light(v, f->glows, 1, c, 3.6f + 14 * flash, cool, 2.6f + 1.5f * flash);
    for (u32 i = 2; i < LIGHTS; i++) {
        vec at = pillar_at(i * 2);
        float flicker = 0.9f + 0.1f * sin_of(time * 9 + (float)i * 4) * sin_of(time * 5.3f + (float)i);
        set_light(v, f->glows, i, (vec){at.x * 1.22f, 1.75f, at.z * 1.22f}, 2.4f * flicker, warm, 0.8f);
    }
    for (u32 i = 0; i < LANTERNS; i++) {
        vec at = lantern_at(i, time);
        f->things[i] = (struct thing){placed(at, (float)i + time * 0.1f, 1), {1.5f, 0.62f, 0.2f, 0}};
        f->glows[LIGHTS + i] = (struct glow){at.x, at.y + 0.25f, at.z, 0.9f, 0.55f, 0.25f, 0.08f, 0.2f};
    }
    for (u32 i = 0; i < FIREFLIES; i++) {
        vec at = firefly_at(i, time);
        float bright = 0.75f + 0.25f * sin_of(time * 3 + (float)i * 2.3f);
        f->glows[LIGHTS + LANTERNS + i] = (struct glow){at.x, at.y, at.z, 0.24f, 0.9f * bright, 0.75f * bright, 0.25f * bright, 3};
    }
    f->things[LANTERNS] = (struct thing){placed((vec){0, 0, 0}, 0, 1), {0}};
    f->things[LANTERNS + 1] = (struct thing){placed(c, time * 0.5f, 1.45f), {0.22f + flash, 0.62f + flash, 1.0f + flash, 0}};
    f->things[LANTERNS + 2] = (struct thing){placed(wisp, 0, 1), {1.6f, 3.0f, 2.2f, 0}};

    f->mirrored = *v;
    set_camera(&f->mirrored, 1);
    f->mirrored.eye[3] = time;
    f->mirrored.sun[3] = 0.0f;
    PUT(f->steps[0].values, 1.0f / WIDTH, 1.0f / HEIGHT, 0, 0);
    PUT(f->steps[1].values, 1.0f / BLOOM_WIDTH, 0, 0, 0);
    PUT(f->steps[2].values, 0, 1.0f / BLOOM_HEIGHT, 0, 0);
}

// Recording

enum { WORLD, SHADOW, SKY, WATER, CRYSTAL, GLOW, BRIGHT, BLUR, FINISH, MARK, PROGRAMS };
static u32 programs[PROGRAMS];
// Whether every command so far was taken.
static u64 trouble;

static void begin_pass(u64 list, const struct gfx_texture *color, const struct gfx_texture *depth) {
    const struct gfx_texture *t = color ? color : depth;
    struct { u64 align; struct gfx_targets of; } targets = {0};
    if (color) targets.of.color_count = 1, targets.of.colors[0] = *color;
    if (depth) targets.of.has_depth = 1, targets.of.depth = *depth;
    trouble |= bogo_gfx_targets(list, &targets.of);
    trouble |= GFX(viewport, list, .y = (float)t->height, .width = (float)t->width, .height = -(float)t->height, .far = 1);
    trouble |= GFX(scissor, list, .width = t->width, .height = t->height);
}

enum { FULL_SCREEN, FLAT, SOLID, SOLID_MIRRORED, SHADOWS, WATERY, CRYSTAL_BACK, CRYSTAL_FRONT, SHINING };

static void set_state(u64 list, u32 kind) {
    struct { u64 align; struct gfx_state of; } s = {.of = {.front_clockwise = 0, .depth_compare = GFX_LESS_EQUAL, .blend_count = 1, .blends = {{.source = GFX_ONE, .source_alpha = GFX_ONE, .write_mask = 15}}}};
    struct gfx_blend *b = &s.of.blends[0];
    if (kind != FULL_SCREEN && kind != FLAT) s.of.depth_test = 1;
    if (kind == SOLID || kind == SOLID_MIRRORED || kind == SHADOWS) s.of.depth_write = 1, s.of.cull = GFX_CULL_BACK;
    if (kind == SOLID_MIRRORED) s.of.front_clockwise = 1;
    if (kind == SHADOWS) s.of.slope_bias = 1.5f, s.of.bias = 2, s.of.blend_count = 0;
    if (kind == WATERY || kind == CRYSTAL_BACK || kind == CRYSTAL_FRONT) b->on = 1, b->source = GFX_SOURCE_ALPHA, b->target = b->target_alpha = GFX_ONE_MINUS_SOURCE_ALPHA;
    if (kind == CRYSTAL_BACK) s.of.cull = GFX_CULL_FRONT;
    if (kind == CRYSTAL_FRONT) s.of.cull = GFX_CULL_BACK;
    if (kind == SHINING) b->on = 1, b->target = b->target_alpha = GFX_ONE;
    trouble |= bogo_gfx_state(list, &s.of);
}

static void use_shapes(u64 list) {
    trouble |= GFX(vertex_layout, list, .attribute_count = 4, .stream_count = 1, .streams = {{.stride = sizeof(struct corner)}},
        .attributes = {{0, 0, 0, GFX_RGB32F}, {1, 0, 12, GFX_RGBA8_SNORM}, {2, 0, 16, GFX_RG32F}, {3, 0, 24, GFX_RGBA8}});
    trouble |= GFX(vertex_buffer, list, .at = corners, .size = corner_count * sizeof *corners);
    trouble |= GFX(index_buffer, list, .at = indices, .size = index_count * 4ul, .wide = 1);
}

static void use_square(u64 list) {
    trouble |= GFX(vertex_layout, list, .attribute_count = 1, .stream_count = 1, .streams = {{.stride = 8}}, .attributes = {{.format = GFX_RG32F}});
    trouble |= GFX(vertex_buffer, list, .at = square, .size = 48);
}

static void bind(u64 list, u32 slot, const void *at, u64 size) {
    for (u32 stage = GFX_VERTEX; stage <= GFX_FRAGMENT; stage++) trouble |= GFX(uniform, list, .at = at, .size = size, .stage = stage, .slot = slot + 1);
}

enum { TILED, SMOOTH, DEPTH };

static void bind_texture(u64 list, u32 slot, const struct gfx_texture *t, u32 how) {
    u32 wrap = how == TILED ? GFX_REPEAT : GFX_EDGE;
    trouble |= GFX(texture, list, .stage = GFX_FRAGMENT, .slot = slot + 8, .texture = *t, .sampler = {
        .shrink = GFX_LINEAR, .grow = GFX_LINEAR, .mix = GFX_LINEAR, .wrap_x = wrap, .wrap_y = wrap,
        .compare = how == DEPTH ? 1 + GFX_LESS_EQUAL : 0, .max_level = 15, .anisotropy = 1});
}

static void draw_mesh(u64 list, struct mesh m, const struct thing *t) {
    bind(list, 1, t, sizeof(matrix) + 16);
    trouble |= GFX(draw_indexed, list, .shape = GFX_TRIANGLES, .first = m.first, .count = m.count, .instances = 1);
}

static void draw_square(u64 list, u32 program, u32 instances) {
    trouble |= gfx_use_program(list, programs[program]);
    trouble |= GFX(draw, list, .shape = GFX_TRIANGLES, .count = 6, .instances = instances);
}

static void draw_glows(u64 list, const struct frame *f) {
    set_state(list, SHINING);
    trouble |= GFX(vertex_layout, list, .attribute_count = 3, .stream_count = 2, .streams = {{.stride = 8}, {.stride = sizeof(struct glow), .per_instance = 1}},
        .attributes = {{0, 0, 0, GFX_RG32F}, {1, 1, 0, GFX_RGBA32F}, {2, 1, 16, GFX_RGBA32F}});
    trouble |= GFX(vertex_buffer, list, .at = f->glows, .size = sizeof f->glows, .index = 1);
    draw_square(list, GLOW, GLOWS);
}

// The sky and everything that isn't transparent.
static void draw_world(u64 list, const struct frame *f, const struct view *v, u32 state) {
    bind(list, 0, v, sizeof(struct view));
    bind_texture(list, 0, &detail, TILED);
    set_state(list, FULL_SCREEN);
    use_square(list);
    draw_square(list, SKY, 1);
    set_state(list, state);
    use_shapes(list);
    trouble |= gfx_use_program(list, programs[WORLD]);
    bind_texture(list, 1, &shadow, DEPTH);
    draw_mesh(list, island, &f->things[LANTERNS]);
    for (u32 i = 0; i < LANTERNS; i++) draw_mesh(list, lantern, &f->things[i]);
    draw_mesh(list, orb, &f->things[LANTERNS + 2]);
}

static void draw_crystal(u64 list, const struct frame *f) {
    use_shapes(list);
    trouble |= gfx_use_program(list, programs[CRYSTAL]);
    for (u32 state = CRYSTAL_BACK; state <= CRYSTAL_FRONT; state++) {
        set_state(list, state);
        draw_mesh(list, crystal, &f->things[LANTERNS + 1]);
    }
}

static void copy_pass(u64 list, u32 program, const struct gfx_texture *from, const struct gfx_texture *to, const struct step *s) {
    begin_pass(list, to, 0);
    bind_texture(list, 0, from, SMOOTH);
    bind(list, 1, s, 16);
    draw_square(list, program, 1);
}

static void record_frame(u64 list, const struct frame *f) {
    begin_pass(list, 0, &shadow);
    trouble |= gfx_clear_depth(list, 1);
    set_state(list, SHADOWS);
    use_shapes(list);
    bind(list, 0, &f->seen, sizeof(struct view));
    trouble |= gfx_use_program(list, programs[SHADOW]);
    draw_mesh(list, island, &f->things[LANTERNS]);
    draw_mesh(list, crystal, &f->things[LANTERNS + 1]);

    begin_pass(list, &mirror, &mirror_depth);
    trouble |= gfx_clear_depth(list, 1);
    draw_world(list, f, &f->mirrored, SOLID_MIRRORED);
    draw_crystal(list, f);
    use_square(list);
    draw_glows(list, f);

    begin_pass(list, &view, &view_depth);
    trouble |= gfx_clear_depth(list, 1);
    draw_world(list, f, &f->seen, SOLID);
    set_state(list, WATERY);
    use_square(list);
    bind_texture(list, 1, &mirror, SMOOTH);
    bind_texture(list, 2, &heights, SMOOTH);
    draw_square(list, WATER, 1);
    draw_crystal(list, f);
    use_square(list);
    draw_glows(list, f);

    set_state(list, FLAT);
    use_square(list);
    copy_pass(list, BRIGHT, &view, &bloom[0], &f->steps[0]);
    copy_pass(list, BLUR, &bloom[0], &bloom[1], &f->steps[1]);
    copy_pass(list, BLUR, &bloom[1], &bloom[0], &f->steps[2]);
    bind_texture(list, 1, &bloom[0], SMOOTH);
    copy_pass(list, FINISH, &view, &final, &f->steps[0]);
}

// `extra` adds commands at the end. Answers the frame's fence.
static u64 draw_frame(float time, void (*extra)(u64 list, struct frame *f)) {
    u32 slot = frame_count++ % FRAMES;
    bogo_gfx_wait(frame_fences[slot], 60 * SECOND);
    struct frame *f = &frames[slot];
    fill_frame(f, time);
    u64 list = bogo_gfx_begin();
    record_frame(list, f);
    if (extra) extra(list, f);
    return frame_fences[slot] = bogo_gfx_submit(list);
}

static int prepare(void) {
#define PROGRAM(vertex, fragment) (u32)bogo_gfx_program(vertex, sizeof vertex, fragment, sizeof fragment)
    programs[WORLD] = PROGRAM(world_vert, world_frag);
    programs[SHADOW] = (u32)bogo_gfx_program(shadow_vert, sizeof shadow_vert, 0, 0);
    programs[SKY] = PROGRAM(sky_vert, sky_frag);
    programs[WATER] = PROGRAM(water_vert, water_frag);
    programs[CRYSTAL] = PROGRAM(crystal_vert, crystal_frag);
    programs[GLOW] = PROGRAM(glow_vert, glow_frag);
    programs[BRIGHT] = PROGRAM(bright_vert, bright_frag);
    programs[BLUR] = PROGRAM(blur_vert, blur_frag);
    programs[FINISH] = PROGRAM(finish_vert, finish_frag);
    programs[MARK] = PROGRAM(box_vertex, box_fragment);
    if (programs[WORLD] == (u32)GFX_FAILED) return 0;
    u64 at;
    if (call_set_heap(MEMORY_SIZE, &at) != 0 || bogo_gfx_memory((void *)at, MEMORY_SIZE) != 0) return 0;
    memory = (u8 *)at;
    make_detail();
    make_shapes();
    make_heights();
    square = take(48);
    PUT(square, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 1);
    frames = take(FRAMES * sizeof *frames);
    shadow = new_texture(GFX_D32F, 4, SHADOW_SIDE, SHADOW_SIDE, 1);
    mirror = new_texture(GFX_RGBA16F, 8, MIRROR_WIDTH, MIRROR_HEIGHT, 1);
    mirror_depth = new_texture(GFX_D24S8, 4, MIRROR_WIDTH, MIRROR_HEIGHT, 1);
    view = new_texture(GFX_RGBA16F, 8, WIDTH, HEIGHT, 1);
    view_depth = new_texture(GFX_D24S8, 4, WIDTH, HEIGHT, 1);
    for (u32 i = 0; i < 2; i++) bloom[i] = new_texture(GFX_R11G11B10F, 4, BLOOM_WIDTH, BLOOM_HEIGHT, 1);
    final = new_texture(GFX_RGBA8, 4, WIDTH, HEIGHT, 1);
    for (u32 i = 0; i < FIREFLIES; i++) place_firefly(i);
    return corner_count < MAX_CORNERS && index_count < MAX_INDICES && memory_used + WIDTH * HEIGHT * 4 <= MEMORY_SIZE;
}

static float seconds_since(u64 start) { return (float)((ticks() - start) / 192) / 100000.0f; }

static int run_game(void) {
    struct input in;
    u64 start = ticks();
    float last = 0;
    for (;;) {
        float time = seconds_since(start), passed = clamp(time - last, 0, 0.1f);
        last = time;
        bogo_input_state(&in);
        move(&in, time, passed);
        draw_frame(time, 0);
        bogo_gfx_present(&final);
    }
}

// Checking

static void draw_marks(u64 list, struct frame *f) {
    static const float colors[5][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}, {1, 0, 1}};
    float places[5][3] = {{0, 0, 24}, {616, 0, 24}, {0, 336, 24}, {616, 336, 24}, {(float)mark_x - 6, (float)mark_y - 6, 13}};
    trouble |= GFX(viewport, list, .width = WIDTH, .height = HEIGHT, .far = 1);
    for (u32 i = 0; i < 5; i++) {
        PUT(f->marks[i].box, places[i][0] / 320 - 1, places[i][1] / 180 - 1, places[i][2] / 320, places[i][2] / 180);
        PUT(f->marks[i].color, colors[i][0], colors[i][1], colors[i][2], 1);
        bind(list, 0, &f->marks[i], 32);
        draw_square(list, MARK, 1);
    }
}

static void marked_frame(void) {
    static u64 start;
    if (!start) start = ticks();
    draw_frame(seconds_since(start), draw_marks);
    bogo_gfx_present(&final);
    bogo_input_state(&now);
}

static u32 *rows;

static void read_back(u64 list, struct frame *f) {
    (void)f;
    trouble |= GFX(read_texture, list, .texture = final, .to = rows, .stride = WIDTH * 4);
}

#define CELLS_X 16
#define CELLS_Y 9

// Draws the scene as it is at `time`, and prints the average colour of each cell of a grid.
static int check_picture(u32 time) {
    float begin = (float)time;
    yaw = 0.62f + begin * 0.045f, pitch = 0.13f;
    struct input none = {0};
    move(&none, begin, 1);
    CHECK(bogo_gfx_wait(draw_frame(begin, read_back), 120 * SECOND) == 0);
    CHECK(trouble == 0);
    used = 0;
    put("scene3d: picture "), put_number(time), put(" ");
    static char text[32 + CELLS_X * CELLS_Y * 6];
    u32 n = 0;
    for (; n < used; n++) text[n] = line[n];
    const u32 side = WIDTH / CELLS_X;
    for (u32 cell = 0; cell < CELLS_X * CELLS_Y; cell++) {
        u32 sums[3] = {0};
        for (u32 y = 0; y < side; y++)
            for (u32 x = 0; x < side; x++)
                for (u32 c = 0; c < 3; c++) sums[c] += rows[(cell / CELLS_X * side + y) * WIDTH + cell % CELLS_X * side + x] >> c * 8 & 255;
        for (u32 c = 0; c < 3; c++) {
            u32 v = sums[c] / (side * side);
            text[n++] = "0123456789abcdef"[v >> 4], text[n++] = "0123456789abcdef"[v & 15];
        }
    }
    text[n++] = '\n';
    bogo_host_print(text, n);
    return 1;
}

static int check_pictures(void) {
    static const u32 times[3] = {0, 12, 60};
    u64 start = ticks();
    rows = take(WIDTH * HEIGHT * 4);
    CHECK(bogo_gfx_wait(draw_frame(0, 0), 120 * SECOND) == 0);
    say("microseconds for the first frame", (s64)((ticks() - start) * 1000 / TICKS_PER_MILLISECOND), 0);
    for (u32 i = 0; i < 3; i++) if (!check_picture(times[i])) return 0;
    start = ticks();
    for (u32 i = 0; i < 30; i++) draw_frame((float)i / 30, 0), bogo_gfx_present(&final);
    CHECK(bogo_gfx_wait(frame_fences[(frame_count - 1) % FRAMES], 120 * SECOND) == 0);
    say("microseconds for each frame", (s64)((ticks() - start) * 1000 / TICKS_PER_MILLISECOND / 30), 0);
    return 1;
}

HIDDEN int fixture_entry(void) {
    u64 mode = bogo_host_argument();
    if (!prepare()) {
        static const char text[] = "scene3d: skipped, there is no GPU\n";
        bogo_host_print(text, sizeof text - 1);
        return programs[WORLD] == (u32)GFX_FAILED ? 0 : 1;
    }
    if (mode == 3) return check_pictures() ? 0 : 8;
    if (!start_sound()) return 7;
    if (mode == 0) return run_game();
    return follow_steps(mode == 2);
}
