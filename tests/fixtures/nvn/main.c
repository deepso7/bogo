// NVN as a game uses it: finds the functions by name, clears, and draws a textured, lit wall with a
// card in front of it. The command buffer gets its memory in small pieces, from a callback. Returns 0,
// or the number of the first test that failed.
//
// With 1 as the host's argument it goes on showing the picture, to look at.
#define MEMORY_FUNCTIONS
#include "nvn.h"
#include "shaders.h"

#define SIDE 64
#define SECOND 1000000000ul
#define WINDOW_TEXTURES 2
// NVN keeps the first 256 for itself.
#define HANDLES 257

// What the GPU uses, all in one memory pool.
static struct __attribute__((aligned(4096))) {
    u8 code[0x2000], commands[0x4000], textures[0x20000];
    u8 texture_table[HANDLES * 32], sampler_table[HANDLES * 32];
    float vertices[8][8], camera[16], toward_light[4];
    u32 result[SIDE * SIDE];
    unsigned short indices[12];
} shared;
#define PLACE(member) ((u64)&shared.member - (u64)&shared)

static device the_device;
static pool memory;
static queue the_queue;
static program lit;
static table textures, samplers;
static texture targets[WINDOW_TEXTURES], depth, picture;
static u64 handle, texture_bytes;
static u64 control[64];
static u32 command_pieces, control_pieces, nested;

static int finds_functions(void) {
    const char *missing = nvn_load(&the_device);
    if (missing) {
        u64 n = 0;
        while (missing[n]) n++;
        bogo_host_print(missing, n);
    }
    CHECK(!missing);
    CHECK(nvnBootstrapLoader("nvnNobodyHasThis") == 0);
    return 1;
}

// A function that isn't supported can be called, and `tests/common.sh` looks for a single line about it.
static int calls_what_is_missing(void) {
    commands unused = {0};
    u64 (*draw_texture)(commands *) = (u64 (*)(commands *))nvnDeviceGetProcAddress(&the_device, "nvnCommandBufferDrawTexture");
    CHECK(draw_texture && draw_texture(&unused) == 0 && draw_texture(&unused) == 0);
    return 1;
}

static int starts(void) {
    builder b;
    int major = 0;
    nvnDeviceBuilderSetDefaults(&b);
    nvnDeviceBuilderSetFlags(&b, 0);
    CHECK(nvnDeviceInitialize(&the_device, &b));
    nvnDeviceGetInteger(&the_device, 0, &major);
    CHECK(major == 55);
    nvnMemoryPoolBuilderSetDefaults(&b);
    nvnMemoryPoolBuilderSetDevice(&b, &the_device);
    nvnMemoryPoolBuilderSetFlags(&b, POOL_CPU_UNCACHED | POOL_GPU_CACHED);
    nvnMemoryPoolBuilderSetStorage(&b, &shared, sizeof shared);
    CHECK(nvnMemoryPoolInitialize(&memory, &b));
    CHECK(nvnMemoryPoolMap(&memory) == &shared);
    nvnQueueBuilderSetDevice(&b, &the_device);
    nvnQueueBuilderSetDefaults(&b);
    CHECK(nvnQueueInitialize(&the_queue, &b));
    return 1;
}

static int make_texture(texture *t, int side, int format) {
    builder b;
    nvnTextureBuilderSetDevice(&b, &the_device);
    nvnTextureBuilderSetDefaults(&b);
    nvnTextureBuilderSetSize2D(&b, side, side);
    nvnTextureBuilderSetFormat(&b, format);
    u64 step = nvnTextureBuilderGetStorageAlignment(&b);
    texture_bytes = (texture_bytes + step - 1) / step * step;
    nvnTextureBuilderSetStorage(&b, &memory, PLACE(textures) + texture_bytes);
    texture_bytes += nvnTextureBuilderGetStorageSize(&b);
    CHECK(texture_bytes <= sizeof shared.textures);
    CHECK(nvnTextureInitialize(t, &b));
    return 1;
}

// Four texels: red, green, blue and white, from the first row on.
static int makes_textures(void) {
    static const u32 texels[4] = {0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff};
    builder b;
    sampler s;
    for (u32 i = 0; i < WINDOW_TEXTURES; i++) if (!make_texture(&targets[i], SIDE, RGBA8)) return 0;
    if (!make_texture(&depth, SIDE, D32F) || !make_texture(&picture, 2, RGBA8)) return 0;
    nvnTextureWriteTexels(&picture, 0, &(struct region){.width = 2, .height = 2, .depth = 1}, texels);
    nvnSamplerBuilderSetDevice(&b, &the_device);
    nvnSamplerBuilderSetDefaults(&b);
    nvnSamplerBuilderSetMinMagFilter(&b, NEAREST, NEAREST);
    nvnSamplerBuilderSetWrapMode(&b, CLAMP_TO_EDGE, CLAMP_TO_EDGE, CLAMP_TO_EDGE);
    nvnSamplerBuilderSetMaxAnisotropy(&b, 1);
    CHECK(nvnSamplerInitialize(&s, &b));
    CHECK(nvnTexturePoolInitialize(&textures, &memory, PLACE(texture_table), HANDLES));
    CHECK(nvnSamplerPoolInitialize(&samplers, &memory, PLACE(sampler_table), HANDLES));
    nvnTexturePoolRegisterTexture(&textures, 256, &picture, 0);
    nvnSamplerPoolRegisterSampler(&samplers, 256, &s);
    handle = nvnDeviceGetTextureHandle(&the_device, 256, 256);
    return 1;
}

// Puts the shaders where NVN's compiler would: 0x30 bytes of its own come first, and the constants last.
static int makes_program(void) {
    static u32 control_sections[2][0x800 / 4];
    static const float ambient[4] = {0.5f, 0.5f, 0.5f, 0};
    u8 *vertex = shared.code, *fragment = shared.code + 0x1000;
    u32 constants = (0x30 + sizeof lit_frag + 255) / 256 * 256;
    __builtin_memcpy(vertex + 0x30, lit_vert, sizeof lit_vert);
    __builtin_memcpy(fragment + 0x30, lit_frag, sizeof lit_frag);
    __builtin_memcpy(fragment + constants, ambient, sizeof ambient);
    control_sections[0][0] = control_sections[1][0] = 0x98761234;
    control_sections[0][0x704 / 4] = 0x30 + sizeof lit_vert;
    control_sections[1][0x700 / 4] = constants;
    control_sections[1][0x704 / 4] = constants + sizeof ambient;
    CHECK(nvnProgramInitialize(&lit, &the_device));
    CHECK(nvnProgramSetShaders(&lit, 2, (struct shader_data[]){{vertex, control_sections[0]}, {fragment, control_sections[1]}}));
    return 1;
}

// A wall over the whole picture, lit from the front, and a card in the upper right quarter that the
// light doesn't reach. The wall is drawn last, so the depth test must hide it behind the card.
static void put_shapes(void) {
    static const float camera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1.2222222f, 1, 0, 0, -2.2222222f, 0};
    for (u32 i = 0; i < 16; i++) shared.camera[i] = camera[i];
    shared.toward_light[2] = -0.5f;
    for (u32 i = 0; i < 8; i++) {
        u32 right = i & 1, up = i >> 1 & 1, card = i < 4;
        float far = card ? 1.5f : 4, *v = shared.vertices[i];
        v[0] = right ? far : card ? 0 : -far;
        v[1] = up ? far : card ? 0 : -far;
        v[2] = far;
        v[3] = 0, v[4] = card ? 1 : 0, v[5] = card ? 0 : -1;
        v[6] = (float)right, v[7] = (float)up;
    }
    for (u32 i = 0; i < 12; i++) shared.indices[i] = (unsigned short)("\0\1\2\2\1\3"[i % 6] + i / 6 * 4);
}

static void more_memory(commands *c, int event, u64 at_least, void *data) {
    static u32 inside;
    nested |= inside++;
    // Enough for one or two commands at a time, or a list entry or two.
    if (event == OUT_OF_COMMAND_MEMORY) {
        u64 bytes = at_least > 48 ? at_least : 48;
        if (command_pieces * 256 + bytes <= sizeof shared.commands) nvnCommandBufferAddCommandMemory(c, &memory, PLACE(commands) + command_pieces++ * 256, bytes);
    } else if (event == OUT_OF_CONTROL_MEMORY && data == &control) {
        if ((control_pieces + 1) * 3 <= 64) nvnCommandBufferAddControlMemory(c, &control[control_pieces++ * 3], 24);
    }
    inside--;
}

// Records and submits the scene.
static void draw(texture *target) {
    commands c;
    small_state polygon, attributes[3];
    depth_state test;
    stream_state stream;
    const texture *colors[] = {target};
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    command_pieces = control_pieces = 0;
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, FACE_BACK);
    nvnDepthStencilStateSetDefaults(&test);
    nvnDepthStencilStateSetDepthTestEnable(&test, 1);
    for (u32 i = 0; i < 3; i++) {
        nvnVertexAttribStateSetDefaults(&attributes[i]);
        nvnVertexAttribStateSetFormat(&attributes[i], i == 2 ? RG32F : RGB32F, i * 12);
        nvnVertexAttribStateSetStreamIndex(&attributes[i], 0);
    }
    nvnVertexStreamStateSetDefaults(&stream);
    nvnVertexStreamStateSetStride(&stream, sizeof shared.vertices[0]);

    nvnCommandBufferInitialize(&c, &the_device);
    nvnCommandBufferSetMemoryCallback(&c, more_memory);
    nvnCommandBufferSetMemoryCallbackData(&c, &control);
    nvnCommandBufferBeginRecording(&c);
    nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, &depth, 0);
    nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferClearColor(&c, 0, (float[4]){0, 0, 0, 1}, 15);
    nvnCommandBufferClearDepthStencil(&c, 1, 1, 0, 0);
    nvnCommandBufferBindPolygonState(&c, &polygon);
    nvnCommandBufferBindDepthStencilState(&c, &test);
    nvnCommandBufferBindVertexAttribState(&c, 3, attributes);
    nvnCommandBufferBindVertexStreamState(&c, 1, &stream);
    nvnCommandBufferBindVertexBuffer(&c, 0, at + PLACE(vertices), sizeof shared.vertices);
    nvnCommandBufferSetTexturePool(&c, &textures);
    nvnCommandBufferSetSamplerPool(&c, &samplers);
    nvnCommandBufferBindProgram(&c, &lit, 31);
    nvnCommandBufferBindUniformBuffer(&c, VERTEX, 0, at + PLACE(camera), sizeof shared.camera);
    nvnCommandBufferBindUniformBuffer(&c, FRAGMENT, 0, at + PLACE(toward_light), sizeof shared.toward_light);
    nvnCommandBufferBindTexture(&c, FRAGMENT, 0, handle);
    nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 12, at + PLACE(indices));
    nvnCommandBufferCopyTextureToBuffer(&c, target, 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
    u64 list = nvnCommandBufferEndRecording(&c);
    nvnQueueSubmitCommands(&the_queue, 1, &list);
    nvnCommandBufferFinalize(&c);
}

static int is_near(u32 a, u32 b) {
    for (u32 i = 0; i < 32; i += 8) {
        s32 difference = (s32)(a >> i & 255) - (s32)(b >> i & 255);
        if (difference < -2 || difference > 2) return 0;
    }
    return 1;
}

// `up` counts from the lowest row of the picture.
static int is_drawn(int top_first) {
    static const u32 bright[4] = {0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff}, dark[4] = {0xff000080, 0xff008000, 0xff800000, 0xff808080};
    for (u32 up = 0; up < SIDE; up++)
        for (u32 x = 0; x < SIDE; x++) {
            u32 card = x >= SIDE / 2 && up >= SIDE / 2;
            u32 want = card ? dark[(up >= 48) * 2 + (x >= 48)] : bright[(up >= SIDE / 2) * 2 + (x >= SIDE / 2)];
            if (!is_near(shared.result[(top_first ? SIDE - 1 - up : up) * SIDE + x], want)) return 0;
        }
    return 1;
}

static int draws(void) {
    sync done;
    put_shapes();
    draw(&targets[0]);
    CHECK(nvnSyncInitialize(&done, &the_device));
    nvnQueueFenceSync(&the_queue, &done, 0, 0);
    int waited = nvnSyncWait(&done, 60 * SECOND);
    CHECK(waited == ALREADY_SIGNALED || waited == CONDITION_SATISFIED);
    CHECK(is_drawn(0));
    // The program's memory was asked for, piece by piece, and never from inside such a question.
    CHECK(command_pieces > 5 && control_pieces > 2 && !nested);
    return 1;
}

// Without a window, showing a picture only waits its turn.
static int shows(void) {
    builder b;
    window w;
    sync ready;
    texture *all[WINDOW_TEXTURES] = {&targets[0], &targets[1]};
    nvnWindowBuilderSetDevice(&b, &the_device);
    nvnWindowBuilderSetDefaults(&b);
    nvnWindowBuilderSetTextures(&b, WINDOW_TEXTURES, all);
    CHECK(nvnWindowInitialize(&w, &b) && nvnSyncInitialize(&ready, &the_device));
    for (int i = 0; i < 10 || bogo_host_argument() == 1; i++) {
        int index = -1;
        CHECK(nvnWindowAcquireTexture(&w, &ready, &index) == 0 && index == i % WINDOW_TEXTURES);
        CHECK(nvnSyncWait(&ready, 60 * SECOND) <= CONDITION_SATISFIED);
        nvnQueueFinish(&the_queue);
        draw(all[index]);
        nvnQueuePresentTexture(&the_queue, &w, index);
    }
    nvnQueueFinish(&the_queue);
    nvnWindowFinalize(&w);
    CHECK(is_drawn(0));
    return 1;
}

// The other way up. A queue learns this when it's made.
static int turns_around(void) {
    builder b;
    nvnDeviceSetWindowOriginMode(&the_device, ORIGIN_UPPER_LEFT);
    nvnQueueBuilderSetDevice(&b, &the_device);
    nvnQueueBuilderSetDefaults(&b);
    CHECK(nvnQueueInitialize(&the_queue, &b));
    draw(&targets[0]);
    nvnQueueFinish(&the_queue);
    CHECK(is_drawn(1));
    nvnMemoryPoolFinalize(&memory);
    nvnDeviceFinalize(&the_device);
    return 1;
}

HIDDEN int fixture_entry(void) {
    int (*const tests[])(void) = {finds_functions, calls_what_is_missing, starts, makes_textures, makes_program, draws, shows, turns_around};
    for (u32 i = 0; i < sizeof tests / sizeof tests[0]; i++) if (!tests[i]()) return (int)i + 1;
    return 0;
}
