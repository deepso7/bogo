// Our own small interface to the GPU, for fixtures. systems/switch/graphics provides it; its
// records.blood has the same structs.
//
// The GPU works through command lists in the order they are submitted, and state stays from one list
// to the next. It reads memory after the submission, so what a list uses may only change once its
// fence has been reached. Everything returns -1 for arguments that make no sense, or without a GPU.
#pragma once
#include "calls.h"

#define GFX_FAILED (-1ul)

enum {
    GFX_RGBA8, GFX_RGBA8_SRGB, GFX_RGBA16F, GFX_R8, GFX_R11G11B10F, GFX_BC1_SRGB, GFX_BC3_SRGB, GFX_D24S8, GFX_D32F,
    GFX_R32F, GFX_RG32F, GFX_RGB32F, GFX_RGBA32F, GFX_RGBA8_SNORM, GFX_RGBA8_UINT, GFX_RG16F,
};
enum { GFX_NEAREST, GFX_LINEAR };
enum { GFX_REPEAT, GFX_MIRROR, GFX_EDGE, GFX_BORDER };
enum { GFX_TRANSPARENT, GFX_BLACK, GFX_WHITE };
enum { GFX_NEVER, GFX_LESS, GFX_EQUAL, GFX_LESS_EQUAL, GFX_GREATER, GFX_NOT_EQUAL, GFX_GREATER_EQUAL, GFX_ALWAYS };
enum { GFX_VERTEX, GFX_FRAGMENT };
enum { GFX_POINTS, GFX_LINES, GFX_LINE_STRIP, GFX_TRIANGLES, GFX_TRIANGLE_STRIP, GFX_TRIANGLE_FAN };
enum { GFX_CULL_NONE, GFX_CULL_FRONT, GFX_CULL_BACK, GFX_CULL_BOTH };
enum { GFX_ADD, GFX_SUBTRACT, GFX_REVERSE_SUBTRACT, GFX_MIN, GFX_MAX };
enum { GFX_ZERO, GFX_ONE, GFX_SOURCE, GFX_ONE_MINUS_SOURCE, GFX_TARGET, GFX_ONE_MINUS_TARGET, GFX_SOURCE_ALPHA, GFX_ONE_MINUS_SOURCE_ALPHA };

// Rows `stride` bytes apart. Any other `layout` is block-linear: 0 to 5 for blocks of 1 to 32 GOBs.
#define GFX_LINEAR_ROWS(stride) (0x80000000u | (stride))

struct gfx_texture { void *at; u32 format, width, height, layers, levels, layout, level, layer; };
struct gfx_targets { u32 color_count, has_depth; struct gfx_texture colors[8], depth; };
// `height` can be negative, with `y` at the bottom, for clip space whose Y points up.
struct gfx_viewport { float x, y, width, height, near, far; };
struct gfx_scissor { u32 x, y, width, height; };
struct gfx_attribute { u32 location, buffer, offset, format; };
struct gfx_stream { u32 stride, per_instance; };
struct gfx_vertex_layout { u32 attribute_count, stream_count; struct gfx_attribute attributes[16]; struct gfx_stream streams[16]; };
struct gfx_vertex_buffer { const void *at; u64 size; u32 index, unused; };
struct gfx_index_buffer { const void *at; u64 size; u32 wide, unused; };
struct gfx_uniform { const void *at; u64 size; u32 stage, slot; };
// `compare` is 0, or 1 + GFX_LESS and so on for shadow samplers.
struct gfx_sampler { u32 shrink, grow, mix, wrap_x, wrap_y, border, compare; float bias, min_level, max_level, anisotropy; };
struct gfx_bound_texture { u32 stage, slot; struct gfx_texture texture; struct gfx_sampler sampler; u32 unused; };
struct gfx_blend { u32 on, source, target, mix, source_alpha, target_alpha, mix_alpha, write_mask; };
struct gfx_state {
    u32 cull, front_clockwise, depth_test, depth_write, depth_compare;
    float bias, slope_bias, bias_limit;
    // One for each target. Those without one don't blend.
    u32 blend_count;
    float blend_constant[4];
    u32 unused[3];
    struct gfx_blend blends[8];
};
struct gfx_clear { u32 target; float color[4]; };
struct gfx_draw { u32 shape, first, count, instances, first_instance; };
struct gfx_draw_indexed { u32 shape, first, count; s32 base; u32 instances, first_instance, restart; };
struct gfx_read { struct gfx_texture texture; void *to; u32 stride, unused; };

// Lets the GPU use whole pages of memory. They can't be unmapped or protected afterwards.
u64 bogo_gfx_memory(void *at, u64 size);
// Maxwell shaders with their headers, which are copied. The program's number.
u64 bogo_gfx_program(const void *vertex, u64 vertex_size, const void *fragment, u64 fragment_size);
// A new command list. At most 32 can be open.
u64 bogo_gfx_begin(void);
// The fence that the GPU reaches after the list, which can't be used any more.
u64 bogo_gfx_submit(u64 list);
// 0 once the GPU has reached the fence, or 1 if it takes longer.
u64 bogo_gfx_wait(u64 fence, u64 nanoseconds);
// Shows a texture in the app's window. Waits while the program is two frames ahead. Its fence.
u64 bogo_gfx_present(const struct gfx_texture *);

// Commands. Pointers must be multiples of 8.
u64 bogo_gfx_targets(u64 list, const struct gfx_targets *);
u64 bogo_gfx_viewport(u64 list, const struct gfx_viewport *);
u64 bogo_gfx_scissor(u64 list, const struct gfx_scissor *);
u64 bogo_gfx_use_program(u64 list, const u32 *number);
u64 bogo_gfx_vertex_layout(u64 list, const struct gfx_vertex_layout *);
u64 bogo_gfx_vertex_buffer(u64 list, const struct gfx_vertex_buffer *);
u64 bogo_gfx_index_buffer(u64 list, const struct gfx_index_buffer *);
u64 bogo_gfx_uniform(u64 list, const struct gfx_uniform *);
u64 bogo_gfx_texture(u64 list, const struct gfx_bound_texture *);
u64 bogo_gfx_state(u64 list, const struct gfx_state *);
u64 bogo_gfx_clear_color(u64 list, const struct gfx_clear *);
u64 bogo_gfx_clear_depth(u64 list, const float *depth);
u64 bogo_gfx_draw(u64 list, const struct gfx_draw *);
u64 bogo_gfx_draw_indexed(u64 list, const struct gfx_draw_indexed *);
u64 bogo_gfx_read_texture(u64 list, const struct gfx_read *);

// Fills in the arguments where they are used: GFX(draw, list, .shape = GFX_TRIANGLES, .count = 3).
#define GFX(name, list, ...) bogo_gfx_##name(list, &(union { u64 align; struct GFX_##name of; }){.of = {__VA_ARGS__}}.of)
#define GFX_targets gfx_targets
#define GFX_viewport gfx_viewport
#define GFX_scissor gfx_scissor
#define GFX_vertex_layout gfx_vertex_layout
#define GFX_vertex_buffer gfx_vertex_buffer
#define GFX_index_buffer gfx_index_buffer
#define GFX_uniform gfx_uniform
#define GFX_texture gfx_bound_texture
#define GFX_state gfx_state
#define GFX_clear_color gfx_clear
#define GFX_draw gfx_draw
#define GFX_draw_indexed gfx_draw_indexed
#define GFX_read_texture gfx_read

static inline u64 gfx_use_program(u64 list, u64 number) {
    union { u64 align; u32 number; } n = {.number = (u32)number};
    return bogo_gfx_use_program(list, &n.number);
}
static inline u64 gfx_clear_depth(u64 list, float depth) {
    union { u64 align; float depth; } d = {.depth = depth};
    return bogo_gfx_clear_depth(list, &d.depth);
}
