// NVN as a game uses it: finds the functions by name, clears, and draws a textured, lit wall with a
// card in front of it. The command buffer gets its memory in small pieces, from a callback. Returns 0,
// or the number of the first test that failed.
//
// With 1 as the host's argument it goes on showing the picture, to look at. With 2 it only draws on the far plane, so
// that what bogo says about covered targets is about that. With 3 it ends a command buffer that is nowhere, for the report.
#define MEMORY_FUNCTIONS
#include "nvn.h"
#include "places.h"
#include "shaders.h"

#define SIDE 64
#define SECOND 1000000000ul
#define WINDOW_TEXTURES 2
// NVN keeps the first 256 for itself.
#define HANDLES 259
#define SLICES 8
#define SHEET 256
#define PIECES 1200
#define LARGEST 24

// What the GPU uses, all in one memory pool.
static struct __attribute__((aligned(4096))) {
    u8 code[0xC000], commands[0x4000], textures[0x40000];
    u8 texture_table[HANDLES * 32], sampler_table[HANDLES * 32];
    float vertices[8][8], camera[16], toward_light[4];
    u32 result[SIDE * SIDE], slices[SLICES][SLICES][SLICES];
    float slice_blue[SLICES][64];
    u8 pieces[PIECES][LARGEST * LARGEST], sheet[SHEET * SHEET];
    unsigned short indices[12];
    float triangle[6][3];
    u32 before[SIDE * SIDE];
} shared;
#define PLACE(member) ((u64)&shared.member - (u64)&shared)

static device the_device;
static pool memory;
static queue the_queue;
static program lit, corners, whole, halfway, unused_compare, own_target, slice_programs[4];
static table textures, samplers;
static texture targets[WINDOW_TEXTURES], depth, picture, volume;
static u64 handle, volume_handle, target_handle, texture_bytes;
static u64 control[64];
static u32 command_pieces, control_pieces, nested;

static void say(const char *text) {
    u64 n = 0;
    while (text[n]) n++;
    bogo_host_print(text, n);
}

static int finds_functions(void) {
    const char *missing = nvn_load(&the_device);
    if (missing) say(missing);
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

// `deep` is how many slices or layers it has, if `target` has any.
static int make_deep_texture(texture *t, int side, int target, int deep, int format) {
    builder b;
    nvnTextureBuilderSetDevice(&b, &the_device);
    nvnTextureBuilderSetDefaults(&b);
    nvnTextureBuilderSetSize2D(&b, side, side);
    if (deep) {
        nvnTextureBuilderSetTarget(&b, target);
        nvnTextureBuilderSetSize3D(&b, side, side, deep);
    }
    nvnTextureBuilderSetFormat(&b, format);
    u64 step = nvnTextureBuilderGetStorageAlignment(&b);
    texture_bytes = (texture_bytes + step - 1) / step * step;
    nvnTextureBuilderSetStorage(&b, &memory, PLACE(textures) + texture_bytes);
    texture_bytes += nvnTextureBuilderGetStorageSize(&b);
    CHECK(texture_bytes <= sizeof shared.textures);
    CHECK(nvnTextureInitialize(t, &b));
    return 1;
}

// `slices` is 0 for a flat one.
static int make_texture(texture *t, int side, int slices, int format) { return make_deep_texture(t, side, TARGET_3D, slices, format); }

// Four texels: red, green, blue and white, from the first row on.
static int makes_textures(void) {
    static const u32 texels[4] = {0xff0000ff, 0xff00ff00, 0xffff0000, 0xffffffff};
    builder b;
    sampler s;
    for (u32 i = 0; i < WINDOW_TEXTURES; i++) if (!make_texture(&targets[i], SIDE, 0, RGBA8)) return 0;
    if (!make_texture(&depth, SIDE, 0, D32F) || !make_texture(&picture, 2, 0, RGBA8) || !make_texture(&volume, SLICES, SLICES, R11G11B10F)) return 0;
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
    nvnTexturePoolRegisterTexture(&textures, 258, &targets[0], 0);
    target_handle = nvnDeviceGetTextureHandle(&the_device, 258, 256);
    nvnSamplerBuilderSetMinMagFilter(&b, LINEAR, LINEAR);
    nvnSamplerBuilderSetWrapMode(&b, REPEAT, REPEAT, CLAMP_TO_EDGE);
    CHECK(nvnSamplerInitialize(&s, &b));
    nvnTexturePoolRegisterTexture(&textures, 257, &volume, 0);
    nvnSamplerPoolRegisterSampler(&samplers, 257, &s);
    volume_handle = nvnDeviceGetTextureHandle(&the_device, 257, 257);
    return 1;
}

// Puts a shader where NVN's compiler would: 0x30 bytes of its own come first, and the constants last.
static struct shader_data put_shader(u8 *to, u32 *control_section, const void *words, u32 bytes, const void *constants, u32 constant_bytes) {
    u32 at = (0x30 + bytes + 255) / 256 * 256;
    __builtin_memcpy(to + 0x30, words, bytes);
    if (constant_bytes) __builtin_memcpy(to + at, constants, constant_bytes);
    control_section[0] = 0x98761234;
    control_section[0x700 / 4] = constant_bytes ? at : 0;
    control_section[0x704 / 4] = constant_bytes ? at + constant_bytes : 0x30 + bytes;
    return (struct shader_data){to, control_section};
}

static int makes_programs(void) {
    static u32 control_sections[12][0x800 / 4];
    static const float ambient[4] = {0.5f, 0.5f, 0.5f, 0};
    // A corner in the first two of four. The other number is a little under a quarter.
    static const float places[4][4] = {{-1, -1, 0x1.fffffcp-3f}, {1, -1}, {1, 1}, {-1, 1}};
    struct shader_data shaders[4] = {
        put_shader(shared.code, control_sections[0], lit_vert, sizeof lit_vert, 0, 0),
        put_shader(shared.code + 0x1000, control_sections[1], lit_frag, sizeof lit_frag, ambient, sizeof ambient),
        put_shader(shared.code + 0x2000, control_sections[2], corners_vert, sizeof corners_vert, places, sizeof places),
        put_shader(shared.code + 0x3000, control_sections[3], places_frag, sizeof places_frag, 0, 0),
    };
    CHECK(nvnProgramInitialize(&lit, &the_device) && nvnProgramInitialize(&corners, &the_device));
    CHECK(nvnProgramSetShaders(&lit, 2, shaders) && nvnProgramSetShaders(&corners, 2, shaders + 2));
    struct shader_data simple[2] = {put_shader(shared.code + 0x8000, control_sections[8], whole_vert, sizeof whole_vert, 0, 0), shaders[3]};
    CHECK(nvnProgramInitialize(&whole, &the_device) && nvnProgramSetShaders(&whole, 2, simple));
    simple[0] = put_shader(shared.code + 0xA000, control_sections[10], halfway_vert, sizeof halfway_vert, 0, 0);
    CHECK(nvnProgramInitialize(&halfway, &the_device) && nvnProgramSetShaders(&halfway, 2, simple));
    shaders[3] = put_shader(shared.code + 0x9000, control_sections[9], unused_compare_frag, sizeof unused_compare_frag, 0, 0);
    CHECK(nvnProgramInitialize(&unused_compare, &the_device) && nvnProgramSetShaders(&unused_compare, 2, shaders + 2));
    shaders[3] = put_shader(shared.code + 0xB000, control_sections[11], own_target_frag, sizeof own_target_frag, 0, 0);
    CHECK(nvnProgramInitialize(&own_target, &the_device) && nvnProgramSetShaders(&own_target, 2, shaders + 2));
    static const struct { const u32 *words; u32 bytes; } more[4] = {
        {one_slice_frag, sizeof one_slice_frag}, {slices_at_once_frag, sizeof slices_at_once_frag},
        {slices_from_a_loop_frag, sizeof slices_from_a_loop_frag}, {side_by_side_frag, sizeof side_by_side_frag},
    };
    for (u32 i = 0; i < 4; i++) {
        shaders[3] = put_shader(shared.code + 0x4000 + i * 0x1000, control_sections[4 + i], more[i].words, more[i].bytes, 0, 0);
        CHECK(nvnProgramInitialize(&slice_programs[i], &the_device) && nvnProgramSetShaders(&slice_programs[i], 2, shaders + 2));
    }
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

// A square whose corners a table holds, each pixel in the colour of its place. What is wrong is said,
// because it depends on the compiler in the GPU's driver.
static int knows_corners_and_places(void) {
    commands c;
    small_state polygon;
    const texture *colors[] = {&targets[0]};
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    u32 missing = 0, misplaced = 0;
    command_pieces = control_pieces = 0;
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    nvnCommandBufferInitialize(&c, &the_device);
    nvnCommandBufferSetMemoryCallback(&c, more_memory);
    nvnCommandBufferSetMemoryCallbackData(&c, &control);
    nvnCommandBufferBeginRecording(&c);
    nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, 0, 0);
    nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferClearColor(&c, 0, (float[4]){0, 0, 1, 1}, 15);
    nvnCommandBufferBindPolygonState(&c, &polygon);
    nvnCommandBufferBindProgram(&c, &corners, 31);
    nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
    nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
    u64 list = nvnCommandBufferEndRecording(&c);
    nvnQueueSubmitCommands(&the_queue, 1, &list);
    nvnQueueFinish(&the_queue);
    nvnCommandBufferFinalize(&c);
    put_shapes();
    for (u32 y = 0; y < SIDE; y++)
        for (u32 x = 0; x < SIDE; x++) {
            u32 got = shared.result[y * SIDE + x], want = 0xff000000 | (y * 4 + 2) << 8 | (x * 4 + 2);
            if (got == 0xffff0000) missing++;
            else if (!is_near(got, want)) misplaced++;
        }
    if (missing) say("nvn check: a corner is wrong\n");
    if (misplaced) say("nvn check: pixels don't know their place\n");
    if (!missing && !misplaced) say("nvn check: corners and places are right\n");
    CHECK(!missing && !misplaced);
    return 1;
}

// The parts of a R11G11B10F texel for n sixteenths, n from 1 to 127, and only to 63 for blue.
static u32 packed_sixteenths(u32 red, u32 green, u32 blue) {
    union { float f; u32 bits; } r = {red / 16.0f}, g = {green / 16.0f}, b = {blue / 16.0f};
    return ((r.bits >> 17) - (112 << 6)) | ((g.bits >> 17) - (112 << 6)) << 11 | ((b.bits >> 18) - (112 << 5)) << 22;
}

// Fills the slices of a volume by drawing to them: one by one, all at once, and all at once with colours
// that a loop put in private memory. The last shader takes denormals as 0: a driver that is asked for that
// can lose the pixel's place. Each time it reads them back, and then through a sampler. Every step says
// how it went before the test fails, because this is for finding what only one GPU does.
static int draws_slices(void) {
    static const char *const drawn[3][2] = {
        {"nvn check: slices drawn one by one are right\n", "nvn check: slices drawn one by one are WRONG\n"},
        {"nvn check: slices drawn at once are right\n", "nvn check: slices drawn at once are WRONG\n"},
        {"nvn check: slices from a loop that flushes denormals are right\n", "nvn check: slices from a loop that flushes denormals are WRONG\n"},
    };
    static const char *const sampled[2] = {"nvn check: and the volume is sampled right\n", "nvn check: and the volume is sampled WRONG\n"};
    const texture *screen[] = {&targets[0]}, *all[SLICES];
    texture_view views[SLICES];
    const void *seen[SLICES];
    small_state polygon;
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    u32 failures = 0;
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    for (u32 z = 0; z < SLICES; z++) {
        nvnTextureViewSetDefaults(&views[z]);
        nvnTextureViewSetLayers(&views[z], z, 1);
        all[z] = &volume, seen[z] = &views[z];
        shared.slice_blue[z][0] = (z * 2 + 1) / 16.0f;
    }
    for (u32 way = 0; way < 3; way++) {
        commands c;
        // What was there before isn't what must come.
        for (u32 z = 0; z < SLICES; z++) for (u32 k = 0; k < SLICES * SLICES; k++) shared.slices[z][k / SLICES][k % SLICES] = 0;
        nvnTextureWriteTexels(&volume, 0, &(struct region){.width = SLICES, .height = SLICES, .depth = SLICES}, shared.slices);
        command_pieces = control_pieces = 0;
        nvnCommandBufferInitialize(&c, &the_device);
        nvnCommandBufferSetMemoryCallback(&c, more_memory);
        nvnCommandBufferSetMemoryCallbackData(&c, &control);
        nvnCommandBufferBeginRecording(&c);
        nvnCommandBufferBindPolygonState(&c, &polygon);
        nvnCommandBufferSetTexturePool(&c, &textures);
        nvnCommandBufferSetSamplerPool(&c, &samplers);
        nvnCommandBufferSetViewport(&c, 0, 0, SLICES, SLICES);
        nvnCommandBufferSetScissor(&c, 0, 0, SLICES, SLICES);
        nvnCommandBufferBindProgram(&c, &slice_programs[way], 31);
        for (u32 z = 0; z < (way ? 1 : SLICES); z++) {
            nvnCommandBufferSetRenderTargets(&c, way ? SLICES : 1, all, seen + z, 0, 0);
            nvnCommandBufferBindUniformBuffer(&c, FRAGMENT, 0, at + PLACE(slice_blue) + z * sizeof shared.slice_blue[0], sizeof shared.slice_blue[0]);
            nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
        }
        nvnCommandBufferSetRenderTargets(&c, 1, screen, 0, 0, 0);
        nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferBindProgram(&c, &slice_programs[3], 31);
        nvnCommandBufferBindTexture(&c, FRAGMENT, 0, volume_handle);
        nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
        nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
        for (u32 z = 0; z < SLICES; z++)
            nvnCommandBufferCopyTextureToBuffer(&c, &volume, 0, &(struct region){.layer = z, .width = SLICES, .height = SLICES, .depth = 1}, at + PLACE(slices) + z * sizeof shared.slices[0], 0);
        u64 list = nvnCommandBufferEndRecording(&c);
        nvnQueueSubmitCommands(&the_queue, 1, &list);
        nvnQueueFinish(&the_queue);
        nvnCommandBufferFinalize(&c);
        u32 wrong = 0, misread = 0;
        for (u32 z = 0; z < SLICES; z++)
            for (u32 y = 0; y < SLICES; y++)
                for (u32 x = 0; x < SLICES; x++) wrong += shared.slices[z][y][x] != packed_sixteenths(x * 2 + 1, y * 2 + 1, z * 2 + 1);
        for (u32 y = 0; y < SIDE; y++)
            for (u32 x = 0; x < SIDE; x++)
                misread += !is_near(shared.result[y * SIDE + x], 0xff000000 | (x / 8 * 2 + 1) * 255 / 16 << 16 | (y % 8 * 2 + 1) * 255 / 16 << 8 | (x % 8 * 2 + 1) * 255 / 16);
        say(drawn[way][wrong != 0]);
        say(sampled[misread != 0]);
        failures += (wrong != 0) + (misread != 0);
    }
    put_shapes();
    CHECK(!failures);
    return 1;
}

// One large triangle over a texture, each pixel in the colour of its place. Another texture in the same memory
// has just been drawn to, so its contents would have to be moved there first. If the triangle covers every pixel,
// bogo leaves that out; `tests/common.sh` looks for its line about it. Where x + y isn't below `end`, no pixel is
// covered, and what was in the memory must show. `far` is where the long side ends, and `z` the corners' depth.
static int paints_over(const program *way, float far, float z, u32 end, u32 blue) {
    texture painted, older;
    const texture *colors[2][1] = {{&older}, {&painted}};
    small_state polygon, attribute;
    depth_state no_test;
    stream_state stream;
    u64 at = nvnMemoryPoolGetBufferAddress(&memory), place = texture_bytes;
    if (!make_texture(&painted, SIDE, 0, RGBA8)) return 0;
    texture_bytes = place;
    if (!make_texture(&older, SIDE, 0, R11G11B10F)) return 0;
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    nvnDepthStencilStateSetDefaults(&no_test);
    nvnVertexAttribStateSetDefaults(&attribute);
    nvnVertexAttribStateSetFormat(&attribute, RGB32F, 0);
    nvnVertexAttribStateSetStreamIndex(&attribute, 0);
    nvnVertexStreamStateSetDefaults(&stream);
    nvnVertexStreamStateSetStride(&stream, sizeof shared.triangle[0]);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    commands c;
    u32 wrong = 0, lost = 0;
    for (u32 i = 0; i < 3; i++) shared.triangle[i][0] = i == 1 ? far : -1, shared.triangle[i][1] = i == 2 ? far : -1, shared.triangle[i][2] = z;
    shared.slice_blue[0][0] = blue / 16.0f;
    command_pieces = control_pieces = 0;
    nvnCommandBufferInitialize(&c, &the_device);
    nvnCommandBufferSetMemoryCallback(&c, more_memory);
    nvnCommandBufferSetMemoryCallbackData(&c, &control);
    nvnCommandBufferBeginRecording(&c);
    nvnCommandBufferBindPolygonState(&c, &polygon);
    nvnCommandBufferBindDepthStencilState(&c, &no_test);
    nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferSetRenderTargets(&c, 1, colors[0], 0, 0, 0);
    nvnCommandBufferBindProgram(&c, &slice_programs[0], 31);
    nvnCommandBufferBindUniformBuffer(&c, FRAGMENT, 0, at + PLACE(slice_blue), sizeof shared.slice_blue[0]);
    nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
    nvnCommandBufferSetRenderTargets(&c, 1, colors[1], 0, 0, 0);
    nvnCommandBufferBindProgram(&c, way, 31);
    nvnCommandBufferBindVertexAttribState(&c, 1, &attribute);
    nvnCommandBufferBindVertexStreamState(&c, 1, &stream);
    nvnCommandBufferBindVertexBuffer(&c, 0, at + PLACE(triangle), sizeof shared.triangle);
    nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 3, at + PLACE(indices));
    nvnCommandBufferCopyTextureToBuffer(&c, &painted, 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
    u64 list = nvnCommandBufferEndRecording(&c);
    nvnQueueSubmitCommands(&the_queue, 1, &list);
    nvnQueueFinish(&the_queue);
    nvnCommandBufferFinalize(&c);
    for (u32 y = 0; y < SIDE; y++)
        for (u32 x = 0; x < SIDE; x++) {
            u32 got = shared.result[y * SIDE + x];
            if (x + y >= end) lost += got != packed_sixteenths(x * 2 + 1, y * 2 + 1, blue);
            else wrong += !is_near(got, 0xff000000 | (y * 4 + 2) << 8 | (x * 4 + 2));
        }
    if (wrong) say("nvn check: pixels of a triangle over another texture's memory are wrong\n");
    if (lost) say("nvn check: what such a triangle doesn't cover is lost\n");
    put_shapes();
    CHECK(!wrong && !lost);
    return 1;
}

// One triangle over everything, and one that looks the same but leaves ten pixels in a corner free.
static int covers_all_or_most(void) { return paints_over(&whole, 3, 0, 2 * SIDE, 5) && paints_over(&whole, 123.5f / 32 - 1, 0, 123, 9); }

// The first one's depth is (1 + 1) * 0.5, so it lies exactly on the far plane and covers everything. The second one
// lies just past it and covers nothing.
static int covers_on_the_far_plane(void) { return paints_over(&halfway, 3, 1, 2 * SIDE, 5) && paints_over(&halfway, 3, 0x1.001p0f, 0, 9); }

// One of two layers is cleared, right after another texture in the same memory was drawn to, both layers of it. What
// that one left need only be moved for the other layer, which must keep it. Then the same again, but the clear leaves
// out the last row: that must keep what it had as well. Other colours each time, so that nothing old looks right.
static int clears_one_layer(void) {
    texture layered, older;
    texture_view views[2];
    small_state polygon;
    u64 at = nvnMemoryPoolGetBufferAddress(&memory), place = texture_bytes;
    if (!make_deep_texture(&layered, SIDE, TARGET_2D_ARRAY, 2, RGBA8)) return 0;
    texture_bytes = place;
    if (!make_deep_texture(&older, SIDE, TARGET_2D_ARRAY, 2, R11G11B10F)) return 0;
    const texture *colors[2][1] = {{&older}, {&layered}};
    const u64 results[2] = {at + PLACE(result), at + PLACE(before)};
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    for (u32 i = 0; i < 2; i++) {
        nvnTextureViewSetDefaults(&views[i]);
        nvnTextureViewSetLayers(&views[i], (int)i, 1);
    }
    u32 uncleared = 0, lost = 0, rest = 0;
    for (u32 run = 0; run < 4; run++) {
        commands c;
        u32 layer = run & 1, rows = run < 2 ? SIDE : SIDE - 1;
        for (u32 i = 0; i < 2; i++) shared.slice_blue[i][0] = (run * 2 + i + 1) / 16.0f;
        command_pieces = control_pieces = 0;
        nvnCommandBufferInitialize(&c, &the_device);
        nvnCommandBufferSetMemoryCallback(&c, more_memory);
        nvnCommandBufferSetMemoryCallbackData(&c, &control);
        nvnCommandBufferBeginRecording(&c);
        nvnCommandBufferBindPolygonState(&c, &polygon);
        nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferBindProgram(&c, &slice_programs[0], 31);
        for (u32 i = 0; i < 2; i++) {
            const void *seen[] = {&views[i]};
            nvnCommandBufferSetRenderTargets(&c, 1, colors[0], seen, 0, 0);
            nvnCommandBufferBindUniformBuffer(&c, FRAGMENT, 0, at + PLACE(slice_blue) + i * sizeof shared.slice_blue[0], sizeof shared.slice_blue[0]);
            nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
        }
        const void *cleared[] = {&views[layer]};
        nvnCommandBufferSetRenderTargets(&c, 1, colors[1], cleared, 0, 0);
        nvnCommandBufferSetScissor(&c, 0, 0, SIDE, (int)rows);
        nvnCommandBufferClearColor(&c, 0, (float[4]){(float)(run & 1), 1, (float)(run >> 1), 1}, 15);
        for (u32 i = 0; i < 2; i++)
            nvnCommandBufferCopyTextureToBuffer(&c, &layered, 0, &(struct region){.layer = i, .width = SIDE, .height = SIDE, .depth = 1}, results[i], 0);
        u64 list = nvnCommandBufferEndRecording(&c);
        nvnQueueSubmitCommands(&the_queue, 1, &list);
        nvnQueueFinish(&the_queue);
        nvnCommandBufferFinalize(&c);
        u32 color = 0xff00ff00 | (run & 1) * 0xff | (run >> 1) * 0xff0000;
        for (u32 i = 0; i < 2; i++)
            for (u32 y = 0; y < SIDE; y++)
                for (u32 x = 0; x < SIDE; x++) {
                    u32 got = (i ? shared.before : shared.result)[y * SIDE + x], had = packed_sixteenths(x * 2 + 1, y * 2 + 1, run * 2 + i + 1);
                    if (i != layer) lost += got != had;
                    else if (y < rows) uncleared += got != color;
                    else rest += got != had;
                }
    }
    if (uncleared) say("nvn check: pixels of a cleared layer are wrong\n");
    if (lost) say("nvn check: what the layer beside a cleared one had is lost\n");
    if (rest) say("nvn check: what a clear left out of its layer is lost\n");
    put_shapes();
    CHECK(!uncleared && !lost && !rest);
    return 1;
}

// A shader that could compare with a texture's depth, but is told not to, as games leave their shadows off. There is
// a colour texture where the depth would be, which Vulkan doesn't allow, and yet every pixel must be drawn.
// `tests/common.sh` looks for the line that says what the shader gets instead.
static int leaves_out_comparing(void) {
    commands c;
    small_state polygon;
    const texture *colors[] = {&targets[0]};
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    u32 wrong = 0;
    command_pieces = control_pieces = 0;
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    shared.slice_blue[0][1] = 0;
    nvnCommandBufferInitialize(&c, &the_device);
    nvnCommandBufferSetMemoryCallback(&c, more_memory);
    nvnCommandBufferSetMemoryCallbackData(&c, &control);
    nvnCommandBufferBeginRecording(&c);
    nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, 0, 0);
    nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferClearColor(&c, 0, (float[4]){0, 0, 1, 1}, 15);
    nvnCommandBufferBindPolygonState(&c, &polygon);
    nvnCommandBufferSetTexturePool(&c, &textures);
    nvnCommandBufferSetSamplerPool(&c, &samplers);
    nvnCommandBufferBindProgram(&c, &unused_compare, 31);
    nvnCommandBufferBindUniformBuffer(&c, FRAGMENT, 0, at + PLACE(slice_blue), sizeof shared.slice_blue[0]);
    nvnCommandBufferBindTexture(&c, FRAGMENT, 0, handle);
    nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
    nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
    u64 list = nvnCommandBufferEndRecording(&c);
    nvnQueueSubmitCommands(&the_queue, 1, &list);
    nvnQueueFinish(&the_queue);
    nvnCommandBufferFinalize(&c);
    put_shapes();
    for (u32 y = 0; y < SIDE; y++)
        for (u32 x = 0; x < SIDE; x++) wrong += !is_near(shared.result[y * SIDE + x], 0xff000000 | (y * 4 + 2) << 8 | (x * 4 + 2));
    if (wrong) say("nvn check: a shader that could compare with a colour texture, but doesn't, draws wrong pixels\n");
    CHECK(!wrong);
    return 1;
}

// Two draws, one right after the other, that read the texture they draw to, as a camera's filters do. Each must see
// all of what was there before it: it takes the pixel's mirror image and moves its colours on by one part. So after
// one draw red is 0, green the mirrored x and blue y. After both, red is y, green 0 and blue x.
static int reads_its_own_target(void) {
    commands c;
    small_state polygon;
    const texture *colors[] = {&targets[0]};
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    u32 first = 0, neither = 0;
    command_pieces = control_pieces = 0;
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    nvnCommandBufferInitialize(&c, &the_device);
    nvnCommandBufferSetMemoryCallback(&c, more_memory);
    nvnCommandBufferSetMemoryCallbackData(&c, &control);
    nvnCommandBufferBeginRecording(&c);
    nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, 0, 0);
    nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
    nvnCommandBufferBindPolygonState(&c, &polygon);
    nvnCommandBufferSetTexturePool(&c, &textures);
    nvnCommandBufferSetSamplerPool(&c, &samplers);
    // Red is x and green is y.
    nvnCommandBufferBindProgram(&c, &corners, 31);
    nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
    nvnCommandBufferBindProgram(&c, &own_target, 31);
    nvnCommandBufferBindTexture(&c, FRAGMENT, 0, target_handle);
    for (u32 i = 0; i < 2; i++) nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
    nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
    u64 list = nvnCommandBufferEndRecording(&c);
    nvnQueueSubmitCommands(&the_queue, 1, &list);
    nvnQueueFinish(&the_queue);
    nvnCommandBufferFinalize(&c);
    put_shapes();
    for (u32 y = 0; y < SIDE; y++)
        for (u32 x = 0; x < SIDE; x++) {
            u32 got = shared.result[y * SIDE + x];
            if (is_near(got, 0xff000000 | (x * 4 + 2) << 16 | (y * 4 + 2))) continue;
            if (is_near(got, 0xff000000 | (y * 4 + 2) << 16 | ((SIDE - 1 - x) * 4 + 2) << 8)) first++; else neither++;
        }
    if (first) say("nvn check: pixels are as only one of two draws that read their own target leaves them\n");
    if (neither) say("nvn check: pixels of draws that read their own target are wrong\n");
    CHECK(!first && !neither);
    return 1;
}

// Two triangles, and the near one on one side of a diagonal only draws depth, so the other one, over everything,
// must stop at it. The texture was blue before. First a copy between the two ends the pass, so that nothing in it
// writes the colours that are bound: `tests/common.sh` looks for bogo's line about it, and the copy must be blue.
// Then both are in one pass.
static int draws_depth_first(void) {
    const texture *colors[] = {&targets[0]};
    small_state polygon, attribute, masks[2];
    depth_state nearer;
    stream_state stream;
    const struct region all = {.width = SIDE, .height = SIDE, .depth = 1};
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    nvnDepthStencilStateSetDefaults(&nearer);
    nvnDepthStencilStateSetDepthTestEnable(&nearer, 1);
    for (u32 i = 0; i < 2; i++) nvnChannelMaskStateSetDefaults(&masks[i]);
    nvnChannelMaskStateSetChannelMask(&masks[0], 0, 0, 0, 0, 0);
    nvnVertexAttribStateSetDefaults(&attribute);
    nvnVertexAttribStateSetFormat(&attribute, RGB32F, 0);
    nvnVertexAttribStateSetStreamIndex(&attribute, 0);
    nvnVertexStreamStateSetDefaults(&stream);
    nvnVertexStreamStateSetStride(&stream, sizeof shared.triangle[0]);
    for (u32 i = 0; i < 6; i++) {
        // The near one's long side goes just past the pixels whose x and y make 63.
        float far = i < 3 ? 64.5f / 32 - 1 : 3;
        shared.indices[i] = (unsigned short)i;
        shared.triangle[i][0] = i % 3 == 1 ? far : -1, shared.triangle[i][1] = i % 3 == 2 ? far : -1, shared.triangle[i][2] = i < 3 ? -0.5f : 0;
    }
    for (u32 together = 0; together < 2; together++) {
        commands c;
        u32 changed = 0, wrong = 0;
        command_pieces = control_pieces = 0;
        nvnCommandBufferInitialize(&c, &the_device);
        nvnCommandBufferSetMemoryCallback(&c, more_memory);
        nvnCommandBufferSetMemoryCallbackData(&c, &control);
        nvnCommandBufferBeginRecording(&c);
        nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, 0, 0);
        nvnCommandBufferClearColor(&c, 0, (float[4]){0, 0, 1, 1}, 15);
        nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &all, at + PLACE(before), 0);
        nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, &depth, 0);
        nvnCommandBufferClearDepthStencil(&c, 1, 1, 0, 0);
        nvnCommandBufferBindPolygonState(&c, &polygon);
        nvnCommandBufferBindDepthStencilState(&c, &nearer);
        nvnCommandBufferBindProgram(&c, &whole, 31);
        nvnCommandBufferBindVertexAttribState(&c, 1, &attribute);
        nvnCommandBufferBindVertexStreamState(&c, 1, &stream);
        nvnCommandBufferBindVertexBuffer(&c, 0, at + PLACE(triangle), sizeof shared.triangle);
        nvnCommandBufferBindChannelMaskState(&c, &masks[0]);
        nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 3, at + PLACE(indices));
        if (!together) nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &all, at + PLACE(before), 0);
        nvnCommandBufferBindChannelMaskState(&c, &masks[1]);
        nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 3, at + PLACE(indices[3]));
        nvnCommandBufferCopyTextureToBuffer(&c, &targets[0], 0, &all, at + PLACE(result), 0);
        u64 list = nvnCommandBufferEndRecording(&c);
        nvnQueueSubmitCommands(&the_queue, 1, &list);
        nvnQueueFinish(&the_queue);
        nvnCommandBufferFinalize(&c);
        for (u32 y = 0; y < SIDE; y++)
            for (u32 x = 0; x < SIDE; x++) {
                changed += shared.before[y * SIDE + x] != 0xffff0000;
                wrong += !is_near(shared.result[y * SIDE + x], x + y < SIDE ? 0xffff0000 : 0xff000000 | (y * 4 + 2) << 8 | (x * 4 + 2));
            }
        if (changed) say("nvn check: a draw of depth alone changed the colours\n");
        if (wrong) say(together ? "nvn check: pixels drawn after depth in the same pass are wrong\n" : "nvn check: pixels drawn after a pass for depth are wrong\n");
        CHECK(!changed && !wrong);
    }
    put_shapes();
    return 1;
}

static u32 random_below(u32 end) {
    static u32 state = 1;
    state = state * 1664525 + 1013904223;
    return (state >> 16) % end;
}

// Many small copies into one texture, as when text needs new letters: next to each other, over each
// other, in one list and across several, with the texture read now and then. Every pixel must be the
// last one written there.
static int copies_pieces(void) {
    static u8 want[SHEET * SHEET];
    static u8 list_memory[0x10000] __attribute__((aligned(4096)));
    static u64 list_control[0x1000 / 8];
    texture sheet;
    builder b;
    pool lists;
    commands c;
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    if (!make_texture(&sheet, SHEET, 0, R8)) return 0;
    nvnMemoryPoolBuilderSetDefaults(&b);
    nvnMemoryPoolBuilderSetDevice(&b, &the_device);
    nvnMemoryPoolBuilderSetFlags(&b, POOL_CPU_UNCACHED | POOL_GPU_CACHED);
    nvnMemoryPoolBuilderSetStorage(&b, list_memory, sizeof list_memory);
    CHECK(nvnMemoryPoolInitialize(&lists, &b));
    nvnTextureWriteTexels(&sheet, 0, &(struct region){.width = SHEET, .height = SHEET, .depth = 1}, want);
    nvnCommandBufferInitialize(&c, &the_device);
    u32 x = 0, y = 0, row = 0;
    for (u32 i = 0; i < PIECES;) {
        nvnCommandBufferAddCommandMemory(&c, &lists, 0, sizeof list_memory);
        nvnCommandBufferAddControlMemory(&c, list_control, sizeof list_control);
        nvnCommandBufferBeginRecording(&c);
        for (u32 end = i + 1 + random_below(60); i < end && i < PIECES; i++) {
            u32 width = 1 + random_below(LARGEST), height = 1 + random_below(LARGEST), left, top;
            if (i % 3) {
                // The next free place in the row.
                if (x + width > SHEET) x = 0, y += row, row = 0;
                if (y + LARGEST > SHEET) y = 0;
                left = x, top = y;
                x += width;
                if (height > row) row = height;
            } else {
                left = random_below(SHEET - width + 1), top = random_below(SHEET - height + 1);
            }
            for (u32 k = 0; k < width * height; k++) {
                shared.pieces[i][k] = (u8)(1 + random_below(255));
                want[(top + k / width) * SHEET + left + k % width] = shared.pieces[i][k];
            }
            nvnCommandBufferCopyBufferToTexture(&c, at + PLACE(pieces) + i * sizeof shared.pieces[0], &sheet, 0, &(struct region){left, top, 0, width, height, 1}, 0);
        }
        nvnCommandBufferCopyTextureToBuffer(&c, &sheet, 0, &(struct region){.width = SHEET, .height = SHEET, .depth = 1}, at + PLACE(sheet), 0);
        u64 list = nvnCommandBufferEndRecording(&c);
        nvnQueueSubmitCommands(&the_queue, 1, &list);
        nvnQueueFinish(&the_queue);
        for (u32 k = 0; k < SHEET * SHEET; k++) CHECK(shared.sheet[k] == want[k]);
    }
    nvnCommandBufferFinalize(&c);
    nvnMemoryPoolFinalize(&lists);
    return 1;
}

// So many commands at once that bogo needs several of its own lists for them. Each pixel is drawn by itself, with a
// scissor and a uniform buffer of its own, so whatever is lost between two lists is missing in the picture. Then
// again with other colours.
static int fills_lists(void) {
    static u8 list_memory[0x100000] __attribute__((aligned(4096)));
    static u64 list_control[0x1000 / 8];
    texture painted;
    const texture *colors[] = {&painted};
    builder b;
    pool lists;
    small_state polygon;
    u64 at = nvnMemoryPoolGetBufferAddress(&memory);
    if (!make_texture(&painted, SIDE, 0, R11G11B10F)) return 0;
    nvnMemoryPoolBuilderSetDefaults(&b);
    nvnMemoryPoolBuilderSetDevice(&b, &the_device);
    nvnMemoryPoolBuilderSetFlags(&b, POOL_CPU_UNCACHED | POOL_GPU_CACHED);
    nvnMemoryPoolBuilderSetStorage(&b, list_memory, sizeof list_memory);
    CHECK(nvnMemoryPoolInitialize(&lists, &b));
    nvnPolygonStateSetDefaults(&polygon);
    nvnPolygonStateSetCullFace(&polygon, 0);
    for (u32 i = 0; i < 6; i++) shared.indices[i] = (unsigned short)"\0\1\2\2\3\0"[i];
    u32 wrong = 0;
    for (u32 round = 0; round < 2; round++) {
        commands c;
        for (u32 z = 0; z < SLICES; z++) shared.slice_blue[z][0] = (round * SLICES + z + 1) / 16.0f;
        nvnCommandBufferInitialize(&c, &the_device);
        nvnCommandBufferAddCommandMemory(&c, &lists, 0, sizeof list_memory);
        nvnCommandBufferAddControlMemory(&c, list_control, sizeof list_control);
        nvnCommandBufferBeginRecording(&c);
        nvnCommandBufferBindPolygonState(&c, &polygon);
        nvnCommandBufferSetViewport(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferSetScissor(&c, 0, 0, SIDE, SIDE);
        nvnCommandBufferSetRenderTargets(&c, 1, colors, 0, 0, 0);
        nvnCommandBufferClearColor(&c, 0, (float[4]){0, 0, 0, 1}, 15);
        nvnCommandBufferBindProgram(&c, &slice_programs[0], 31);
        for (u32 i = 0; i < SIDE * SIDE; i++) {
            nvnCommandBufferSetScissor(&c, (int)(i % SIDE), (int)(i / SIDE), 1, 1);
            // The draw hides these. They are there for their size: each takes a few hundred bytes in bogo's list.
            for (u32 k = 0; k < 8; k++) nvnCommandBufferClearColor(&c, 0, (float[4]){(float)k, 1, 1, 1}, 15);
            nvnCommandBufferBindUniformBuffer(&c, FRAGMENT, 0, at + PLACE(slice_blue) + i % 7 * sizeof shared.slice_blue[0], sizeof shared.slice_blue[0]);
            nvnCommandBufferDrawElements(&c, TRIANGLES, INDEX_SHORT, 6, at + PLACE(indices));
        }
        nvnCommandBufferCopyTextureToBuffer(&c, &painted, 0, &(struct region){.width = SIDE, .height = SIDE, .depth = 1}, at + PLACE(result), 0);
        u64 list = nvnCommandBufferEndRecording(&c);
        nvnQueueSubmitCommands(&the_queue, 1, &list);
        nvnQueueFinish(&the_queue);
        nvnCommandBufferFinalize(&c);
        for (u32 i = 0; i < SIDE * SIDE; i++) wrong += shared.result[i] != packed_sixteenths(i % SIDE * 2 + 1, i / SIDE * 2 + 1, round * SLICES + i % 7 + 1);
    }
    nvnMemoryPoolFinalize(&lists);
    put_shapes();
    if (wrong) say("nvn check: pixels of a submission that needs several lists are wrong\n");
    CHECK(!wrong);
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
    int (*const tests[])(void) = {finds_functions, calls_what_is_missing, starts, makes_textures, makes_programs, draws, knows_corners_and_places, draws_slices, covers_all_or_most, clears_one_layer, leaves_out_comparing, reads_its_own_target, draws_depth_first, copies_pieces, fills_lists, shows, turns_around};
    int (*const far_plane[])(void) = {finds_functions, starts, makes_textures, makes_programs, covers_on_the_far_plane};
    if (bogo_host_argument() == 3) {
        commands c = {0};
        if (!finds_functions()) return 1;
        nvnCommandBufferBeginRecording(&c);
        nvnCommandBufferFinalize(&c);
        nvnCommandBufferEndRecording(0);
        return 2;
    }
    if (bogo_host_argument() == 2) {
        for (u32 i = 0; i < sizeof far_plane / sizeof far_plane[0]; i++) if (!far_plane[i]()) return (int)i + 1;
        return 0;
    }
    for (u32 i = 0; i < sizeof tests / sizeof tests[0]; i++) if (!tests[i]()) return (int)i + 1;
    return 0;
}
