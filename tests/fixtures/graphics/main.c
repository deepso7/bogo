// The GPU interface in gfx.h: arguments, pictures, fences, four threads at once on 4 KB stacks, a
// refused shader and a refused target. Returns 0, or the number of the first test that failed.
//
// With 1 or 2 as the host's argument it does what an app must survive, for tests/scene.py: 1 shows a
// picture and then sleeps for ever, and 2 goes on showing pictures until another thread crashes.
#define MEMORY_FUNCTIONS
#include "gfx.h"
#include "box.h"

#define THREADS 4
#define ROUNDS 25
#define SIDE 64
#define SMALL_STACK 4096
#define SECOND 1000000000ul

// What one thread draws with. Everything the GPU uses is in whole pages.
struct area {
    u8 target[SIDE * SIDE * 4];
    u32 result[SIDE * SIDE];
    float box[1024];
};
static struct area areas[THREADS] __attribute__((aligned(4096)));
static float corners[1024] __attribute__((aligned(4096))) = {0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 1};
static u8 stacks[THREADS][SMALL_STACK] __attribute__((aligned(4096)));
static u32 program, wrong;

static struct gfx_texture target_of(struct area *a) {
    return (struct gfx_texture){.at = a->target, .format = GFX_RGBA8, .width = SIDE, .height = SIDE, .layers = 1, .levels = 1, .layout = 2};
}

// Draws the right half of the target in a shade of grey. State is shared by all lists, so each sets
// everything.
static NOINLINE u64 add_picture(u64 list, struct area *a, u32 shade) {
    u64 bad = 0;
    float v = (float)shade / 255.0f, box[8] = {0, -1, 1, 2, v, v, v, 1};
    for (u32 i = 0; i < 8; i++) a->box[i] = box[i];
    bad |= GFX(targets, list, .color_count = 1, .colors = {target_of(a)});
    bad |= GFX(viewport, list, .width = SIDE, .height = SIDE, .far = 1);
    bad |= GFX(scissor, list, .width = SIDE, .height = SIDE);
    bad |= GFX(state, list, .depth_compare = GFX_ALWAYS);
    bad |= GFX(vertex_layout, list, .attribute_count = 1, .stream_count = 1, .attributes = {{.format = GFX_RG32F}}, .streams = {{.stride = 8}});
    bad |= GFX(vertex_buffer, list, .at = corners, .size = 48);
    bad |= GFX(uniform, list, .at = a->box, .size = 32, .stage = GFX_VERTEX, .slot = 1);
    bad |= gfx_use_program(list, program);
    bad |= GFX(clear_color, list, .color = {0, 0, 0, 1});
    return bad | GFX(draw, list, .shape = GFX_TRIANGLES, .count = 6, .instances = 1);
}

static NOINLINE u64 add_result(u64 list, struct area *a) {
    return GFX(read_texture, list, .texture = target_of(a), .to = a->result, .stride = SIDE * 4);
}

// Answers the fence.
static u64 paint(struct area *a, u32 shade) {
    u64 list = bogo_gfx_begin(), bad = list == GFX_FAILED;
    bad |= add_picture(list, a, shade);
    bad |= add_result(list, a);
    return bad ? GFX_FAILED : bogo_gfx_submit(list);
}

static int is_painted(const struct area *a, u32 shade) {
    u32 right = shade | shade << 8 | shade << 16 | 0xff000000;
    for (u32 i = 0; i < SIDE * SIDE; i++)
        if (a->result[i] != (i % SIDE < SIDE / 2 ? 0xff000000 : right)) return 0;
    return 1;
}

static int bad_arguments(void) {
    u64 list = bogo_gfx_begin();
    CHECK(list != GFX_FAILED);
    CHECK(bogo_gfx_memory((u8 *)areas + 8, 4096) == GFX_FAILED && bogo_gfx_memory(areas, 100) == GFX_FAILED);
    CHECK(bogo_gfx_memory(0, 4096) == GFX_FAILED && bogo_gfx_memory((void *)-4096ul, 8192) == GFX_FAILED);
    // Code.
    CHECK(bogo_gfx_memory((void *)((u64)box_vertex & ~4095ul), 4096) == GFX_FAILED);
    // Memory it already has.
    CHECK(bogo_gfx_memory(areas, 4096) == 0);
    CHECK(call_set_permission((u64)areas, 4096, 0, 0) != 0);
    CHECK(bogo_gfx_program(0, 100, 0, 0) == GFX_FAILED && bogo_gfx_program(box_vertex, 0, 0, 0) == GFX_FAILED);
    CHECK(bogo_gfx_program(box_vertex, -1ul, 0, 0) == GFX_FAILED);
    CHECK(bogo_gfx_draw(list, 0) == GFX_FAILED && bogo_gfx_draw(list, (void *)4) == GFX_FAILED);
    CHECK(GFX(draw, list, .shape = 6) == GFX_FAILED && GFX(draw, list + 1) == GFX_FAILED && GFX(draw, -1ul) == GFX_FAILED);
    CHECK(GFX(targets, list, .color_count = 9) == GFX_FAILED);
    CHECK(bogo_gfx_submit(list) != GFX_FAILED && bogo_gfx_submit(list) == GFX_FAILED && GFX(draw, list) == GFX_FAILED);
    CHECK(bogo_gfx_wait(-2ul, 0) == GFX_FAILED && bogo_gfx_wait(0, 0) == 0);
    CHECK(bogo_gfx_present(0) == GFX_FAILED && bogo_gfx_present(&(struct gfx_texture){.format = 99}) == GFX_FAILED);
    return 1;
}

static int draws(void) {
    u64 fence = paint(&areas[0], 200);
    CHECK(fence != GFX_FAILED);
    CHECK(bogo_gfx_wait(fence, 60 * SECOND) == 0);
    CHECK(is_painted(&areas[0], 200));
    return 1;
}

// Without a window, showing a picture only waits its turn.
static int presents(void) {
    struct gfx_texture t = target_of(&areas[0]);
    u64 last = 0;
    for (u32 i = 0; i < 10; i++) {
        u64 fence = bogo_gfx_present(&t);
        CHECK(fence != GFX_FAILED && fence > last);
        last = fence;
    }
    CHECK(bogo_gfx_wait(last, 60 * SECOND) == 0);
    return 1;
}

static void paints(void *argument) {
    u32 me = (u32)(u64)argument;
    for (u32 round = 0; round < ROUNDS; round++) {
        u32 shade = me * 60 + round;
        u64 fence = paint(&areas[me], shade);
        if (fence == GFX_FAILED || bogo_gfx_wait(fence, 60 * SECOND) != 0 || !is_painted(&areas[me], shade)) add_to(&wrong, 1);
    }
    call_exit_thread(0, 0, 0, 0);
}

static int many_threads(void) {
    u32 handles[THREADS], index;
    for (u64 i = 0; i < THREADS; i++) {
        CHECK(call_create_thread(&handles[i], paints, (void *)i, stacks[i] + SMALL_STACK, 44, (s32)i) == 0);
        CHECK(call_start_thread(handles[i], 0, 0, 0) == 0);
    }
    for (u32 i = 0; i < THREADS; i++) CHECK(call_wait(&index, &handles[i], 1, -1) == 0);
    CHECK(wrong == 0);
    return 1;
}

// Its draws are left out, and the rest of the list still runs.
static int refused_shader(void) {
    static u32 broken[58];
    for (u32 i = 0; i < 58; i++) broken[i] = i < 22 ? box_vertex[i] : 0xffffffff;
    u32 good = program;
    program = (u32)bogo_gfx_program(broken, sizeof broken, box_fragment, sizeof box_fragment);
    u64 fence = paint(&areas[0], 90);
    program = good;
    CHECK(bogo_gfx_wait(fence, 60 * SECOND) == 0);
    CHECK(is_painted(&areas[0], 0));
    return draws();
}

// What was meant for it is left out, however much that is, and the pictures before and after it are whole.
static int refused_target(void) {
    u64 list = bogo_gfx_begin();
    CHECK(list != GFX_FAILED);
    CHECK(add_picture(list, &areas[0], 120) == 0);
    // Memory that the GPU wasn't given.
    struct gfx_texture outside = target_of(&areas[0]);
    outside.at = stacks;
    CHECK(GFX(targets, list, .color_count = 1, .colors = {outside}) == 0);
    CHECK(GFX(clear_color, list, .color = {1, 1, 1, 1}) == 0);
    for (u32 i = 0; i < 20; i++) CHECK(GFX(draw, list, .shape = GFX_TRIANGLES, .count = 6, .instances = 1) == 0);
    CHECK(add_picture(list, &areas[1], 150) == 0);
    // Only now, to see whether anything landed in the first one later.
    CHECK(add_result(list, &areas[0]) == 0 && add_result(list, &areas[1]) == 0);
    u64 fence = bogo_gfx_submit(list);
    CHECK(fence != GFX_FAILED && bogo_gfx_wait(fence, 60 * SECOND) == 0);
    CHECK(is_painted(&areas[0], 120));
    CHECK(is_painted(&areas[1], 150));
    return 1;
}

static u64 add_filler(u64 list) { return GFX(uniform, list, .at = areas[2].box, .size = 32, .stage = GFX_VERTEX, .slot = 1); }

// A list that takes no more still runs. Then a picture that comes last in a list which is nearly full, and one in a
// short list right after it.
static int full_lists(void) {
    u64 list = bogo_gfx_begin(), most = 0;
    CHECK(list != GFX_FAILED);
    CHECK(add_picture(list, &areas[0], 70) == 0 && add_result(list, &areas[0]) == 0);
    while (add_filler(list) != GFX_FAILED) most++;
    CHECK(most > 1000 && add_picture(list, &areas[1], 10) != 0);
    u64 fence = bogo_gfx_submit(list);
    CHECK(fence != GFX_FAILED && bogo_gfx_wait(fence, 60 * SECOND) == 0);
    CHECK(is_painted(&areas[0], 70));
    list = bogo_gfx_begin();
    CHECK(list != GFX_FAILED);
    for (u64 i = 0; i < most - 100; i++) CHECK(add_filler(list) == 0);
    CHECK(add_picture(list, &areas[1], 90) == 0 && add_result(list, &areas[1]) == 0);
    CHECK(bogo_gfx_submit(list) != GFX_FAILED);
    fence = paint(&areas[0], 110);
    CHECK(fence != GFX_FAILED && bogo_gfx_wait(fence, 60 * SECOND) == 0);
    CHECK(is_painted(&areas[1], 90) && is_painted(&areas[0], 110));
    return 1;
}

static void show(void) {
    struct gfx_texture t = target_of(&areas[0]);
    paint(&areas[0], 200);
    bogo_gfx_present(&t);
}

// Never calls the host, so nothing stops it when the app pauses.
static void crashes(void *argument) {
    (void)argument;
    for (volatile u64 i = 0; i < 2000000000ul; i++) {}
    *(volatile u32 *)8 = 0;
}

static int be_difficult(u64 how) {
    static const char text[] = "graphics: showing\n";
    show();
    bogo_host_print(text, sizeof text - 1);
    u32 handle;
    if (how == 2 && (call_create_thread(&handle, crashes, 0, stacks[0] + SMALL_STACK, 44, 1) != 0 || call_start_thread(handle, 0, 0, 0) != 0)) return 9;
    for (;;) {
        if (how == 1) call_sleep(1000 * SECOND, 0, 0, 0);
        else show();
    }
}

HIDDEN int fixture_entry(void) {
    program = (u32)bogo_gfx_program(box_vertex, sizeof box_vertex, box_fragment, sizeof box_fragment);
    if (program == (u32)GFX_FAILED) {
        static const char text[] = "graphics: skipped, there is no GPU\n";
        bogo_host_print(text, sizeof text - 1);
        return 0;
    }
    if (bogo_gfx_memory(areas, sizeof areas) != 0 || bogo_gfx_memory(corners, sizeof corners) != 0) return 1;
    if (bogo_host_argument() != 0) return be_difficult(bogo_host_argument());
    int (*const tests[])(void) = {bad_arguments, draws, presents, many_threads, refused_shader, refused_target, full_lists};
    for (u32 i = 0; i < sizeof tests / sizeof tests[0]; i++) if (!tests[i]()) return (int)i + 2;
    return 0;
}
