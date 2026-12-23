// A program that brings Vulkan, as games made with the Switch's SDK can: it starts at `nnMain`, its
// shaders are SPIR-V, and it shows its pictures through a swapchain. It carries a lantern over the sea,
// which the left stick or the arrow keys move and A lets flare up, and it saves where it left it.
//
// The host's argument is 0 to play, 1 or 2 to follow the steps in tests/scene.py, 3 to check pixels
// and threads, and 4 to measure.
#define MEMORY_FUNCTIONS
#define MARK_SCALE 3
#include "setup.h"

HIDDEN void _init(void) {}

// Checking

// Draws the texture into a small picture and reads it back. The depth bias decides whether the
// triangle is in front of what the depth buffer was cleared to.
static int drawn_with_bias(float bias, u32 *pixels) {
    struct image color, depth;
    struct buffer to;
    VkRenderPass small;
    VkPipeline plain;
    VkFramebuffer target;
    if (!make_image(&color, VK_FORMAT_R8G8B8A8_UNORM, SIDE, SIDE, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return 0;
    if (!make_image(&depth, VK_FORMAT_D16_UNORM, SIDE, SIDE, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT)) return 0;
    if (!make_pass(&small, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 1) || !make_pipeline(&plain, small, plain_code, sizeof plain_code, 1)) return 0;
    VkImageView views[2] = {color.view, depth.view};
    if (!make_target(&target, small, views, 2, SIDE, SIDE) || !make_buffer(&to, SIDE * SIDE * 4)) return 0;
    VkCommandBuffer commands = begin_once();
    VkClearValue clears[2] = {{{{0, 0, 1, 1}}}, {.depthStencil = {0.5f, 0}}};
    VkRenderPassBeginInfo start = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, 0, small, target, {{0, 0}, {SIDE, SIDE}}, 2, clears};
    vkCmdBeginRenderPass(commands, &start, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, plain);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, 0);
    VkViewport view = {0, 0, SIDE, SIDE, 0, 1};
    VkRect2D all = {{0, 0}, {SIDE, SIDE}};
    vkCmdSetViewport(commands, 0, 1, &view), vkCmdSetScissor(commands, 0, 1, &all), vkCmdSetDepthBias(commands, bias, 0, 0);
    struct push push = {0, 0, 0, 0, 0.5f};
    vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
    draw(commands, 3, 1, 0, 0);
    vkCmdEndRenderPass(commands);
    VkBufferImageCopy part = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {SIDE, SIDE, 1}};
    vkCmdCopyImageToBuffer(commands, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.buffer, 1, &part);
    if (!end_once()) return 0;
    for (u32 i = 0; i < SIDE * SIDE; i++) pixels[i] = ((u32 *)to.bytes)[i];
    free_buffer(&to), vkDestroyFramebuffer(device, target, 0), vkDestroyPipeline(device, plain, 0), vkDestroyRenderPass(device, small, 0);
    free_image(&color), free_image(&depth);
    return 1;
}

static int check_pixels(void) {
    static u32 pixels[SIDE * SIDE];
    if (!drawn_with_bias(-1000, pixels)) return 0;
    CHECK(pixels[0] == 0x6c6c6548 && pixels[4] == 0x2e726564 && pixels[5] == 0xff000000 && pixels[255] == 0xff000000);
    if (!drawn_with_bias(1000, pixels)) return 0;
    CHECK(pixels[0] == 0xffff0000 && pixels[255] == 0xffff0000);
    return 1;
}

// Another thread with a small stack compiles shaders and uses the queue while frames are shown.
static u32 worker_state;
static u8 worker_stack[4096] __attribute__((aligned(16)));

static void works(void *unused) {
    (void)unused;
    u32 result = 2;
    for (u32 i = 0; i < 6 && result == 2; i++) {
        VkPipeline made;
        if (!make_pipeline(&made, pass, night_code, sizeof night_code, 0)) result = 3;
        else vkDestroyPipeline(device, made, 0);
        for (u32 k = 0; k < 20; k++) {
            take_queue();
            if (vkQueueSubmit(queue, 0, 0, 0) != VK_SUCCESS) result = 3;
            leave_queue();
        }
    }
    store(&worker_state, result);
    call_exit_thread(0, 0, 0, 0);
}

static int check_threads(void) {
    u32 thread;
    store(&worker_state, 1);
    CHECK(call_create_thread(&thread, works, 0, worker_stack + sizeof worker_stack, 44, 2) == 0 && call_start_thread(thread, 0, 0, 0) == 0);
    u32 shown_frames = 0;
    for (; load(&worker_state) == 1 || shown_frames < 6; shown_frames++) if (!show_frame((struct push){0.5f, 0.3f, (float)shown_frames, 1, 0}, 0)) return 0;
    CHECK(load(&worker_state) == 2);
    return 1;
}

static int check_images(void) {
    // An image is only free again once it is presented, and the swapchain can be made anew at any time.
    u32 n[IMAGES + 1], one = 9;
    VkFenceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence;
    CHECK(vkCreateFence(device, &info, 0, &fence) == VK_SUCCESS);
    for (u32 i = 0; i < shown_count; i++) {
        CHECK(vkAcquireNextImageKHR(device, swapchain, ~0ul, 0, fence, &n[i]) == VK_SUCCESS && (i == 0 || n[i] != n[i - 1]));
        CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, ~0ul) == VK_SUCCESS && vkResetFences(device, 1, &fence) == VK_SUCCESS);
    }
    CHECK(vkAcquireNextImageKHR(device, swapchain, 0, 0, fence, &one) == VK_NOT_READY && one == 9);
    CHECK(vkAcquireNextImageKHR(device, swapchain, 3 * MILLISECOND, 0, fence, &one) == VK_TIMEOUT);
    vkDestroyFence(device, fence, 0);
    CHECK(vkAcquireNextImageKHR(device, (VkSwapchainKHR)77, 0, 0, 0, &one) == VK_ERROR_OUT_OF_DATE_KHR);
    free_swapchain();
    if (!make_swapchain()) return 0;
    return show_frame((struct push){0.5f, 0.3f, 0, 1, 0}, 0);
}

// Copies of a few pixels out of and into buffers with very long rows, which some drivers get wrong.
// Prints what went wrong for each length; only tests/run.sh knows whether that matters here.
#define LONGEST_ROW 262144u

struct wide_test {
    struct image image;
    struct buffer wide, narrow;
    u32 pixel;
};

// How many bytes are wrong after copies with rows of `row` pixels, into the image and out of it.
// -1 if the device is lost.
static int copy_rows(struct wide_test *t, u64 row, u32 *wrong_in, u32 *wrong_out) {
    u32 size = SIDE * t->pixel;
    u8 *wide = t->wide.bytes, *narrow = t->narrow.bytes;
    VkImage image = t->image.image;
    VkBufferImageCopy long_rows = {0, (u32)row, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {SIDE, 4, 1}}, short_rows = long_rows;
    short_rows.bufferRowLength = 0;
    *wrong_in = *wrong_out = 0;

    for (u32 y = 0; y < 4; y++) for (u32 i = 0; i < size; i++) wide[y * row * t->pixel + i] = (u8)(7 + y * 61 + i * 3);
    VkCommandBuffer commands = begin_once();
    change_layout(commands, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdCopyBufferToImage(commands, t->wide.buffer, image, VK_IMAGE_LAYOUT_GENERAL, 1, &long_rows);
    change_layout(commands, image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_GENERAL, t->narrow.buffer, 1, &short_rows);
    if (!end_once()) return -1;
    for (u32 y = 0; y < 4; y++) for (u32 i = 0; i < size; i++) *wrong_in += narrow[y * size + i] != (u8)(7 + y * 61 + i * 3);

    // Back again, from an image that is surely right.
    for (u32 y = 0; y < 4; y++) for (u32 i = 0; i < size; i++) narrow[y * size + i] = (u8)(99 + y * 61 + i * 3), wide[y * row * t->pixel + i] = 0;
    commands = begin_once();
    change_layout(commands, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdCopyBufferToImage(commands, t->narrow.buffer, image, VK_IMAGE_LAYOUT_GENERAL, 1, &short_rows);
    change_layout(commands, image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_GENERAL, t->wide.buffer, 1, &long_rows);
    if (!end_once()) return -1;
    for (u32 y = 0; y < 4; y++) for (u32 i = 0; i < size; i++) *wrong_out += wide[y * row * t->pixel + i] != (u8)(99 + y * 61 + i * 3);
    return 0;
}

// The shortest row that goes wrong, if `good` pixels go well and `bad` don't.
static int find_shortest(struct wide_test *t, u64 good, u64 bad) {
    while (bad - good > 1) {
        u64 middle = (good + bad) / 2;
        u32 in, out;
        if (copy_rows(t, middle, &in, &out)) return 0;
        if (in || out) bad = middle; else good = middle;
    }
    say("the shortest row that goes wrong, in pixels and bytes", (s64)bad, (s64)(bad * t->pixel));
    return 1;
}

static int check_rows(void) {
    static const struct { VkFormat format; u32 bytes; } kinds[3] = {{VK_FORMAT_R8_UNORM, 1}, {VK_FORMAT_R8G8B8A8_UNORM, 4}, {VK_FORMAT_R32G32B32A32_UINT, 16}};
    struct wide_test t;
    if (!make_buffer(&t.wide, (u64)LONGEST_ROW * 16 * 4) || !make_buffer(&t.narrow, SIDE * 4 * 16)) return 0;
    u32 all_wrong = 0;
    for (u32 k = 0; k < 3; k++) {
        u32 found = 0;
        t.pixel = kinds[k].bytes;
        if (!make_image(&t.image, kinds[k].format, SIDE, 4, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return 0;
        for (u64 row = 1024; row <= LONGEST_ROW; row *= 2) {
            u32 in, out;
            if (copy_rows(&t, row, &in, &out)) return 0;
            if (!in && !out) continue;
            say("wrong bytes for rows of this many pixels, and bytes in a pixel", (s64)row, t.pixel), say("into the image, and out of it", in, out);
            if (!found && !find_shortest(&t, row / 2, row)) return 0;
            found = 1, all_wrong += in + out;
        }
        free_image(&t.image);
    }
    free_buffer(&t.wide), free_buffer(&t.narrow);
    say("bytes that long rows got wrong", all_wrong, 0);
    return 1;
}

static int check_save(void) {
    s64 file = bogo_file_open(NAME("save:/place"), 1);
    float place[2] = {0.25f, 0.5f}, again[2] = {0, 0};
    CHECK(file >= 0 && bogo_file_write(file, 0, place, 8) == 8 && bogo_file_close(file) == 0);
    file = bogo_file_open(NAME("save:/place"), 0);
    CHECK(file >= 0 && bogo_file_read(file, 0, again, 8) == 8 && bogo_file_close(file) == 0);
    CHECK(again[0] == 0.25f && again[1] == 0.5f);
    return 1;
}

static int check_all(void) { return check_pixels() && check_threads() && check_images() && check_save() && check_rows(); }

static s64 microseconds(u64 t, u64 count) { return (s64)(t * 1000 / TICKS_PER_MILLISECOND / count); }

static int measure(void) {
    if (!check_rows()) return 0;
    for (u32 i = 0; i < 60; i++) if (!show_frame((struct push){0.5f, 0.3f, (float)i / 60, 1, 0}, 0)) return 0;
    acquire_ticks = 0, present_ticks = 0;
    u64 start = ticks();
    for (u32 i = 0; i < 600; i++) if (!show_frame((struct push){0.5f, 0.3f, (float)i / 60, 1, 0}, 0)) return 0;
    say("microseconds for a frame, and 600 frames", microseconds(ticks() - start, 600), 600);
    say("microseconds to acquire, and to present", microseconds(acquire_ticks, 600), microseconds(present_ticks, 600));
    // The queue's own cost, for comparison: what an acquire adds is one empty submission.
    start = ticks();
    for (u32 i = 0; i < 1000; i++) CHECK(vkQueueSubmit(queue, 0, 0, 0) == VK_SUCCESS);
    say("nanoseconds for an empty submission", microseconds(ticks() - start, 1), 0);
    start = ticks();
    for (u32 i = 0; i < 100000; i++) CHECK(vkGetFenceStatus(device, frames[0].done) >= 0);
    say("nanoseconds for a call that is passed on", microseconds(ticks() - start, 100), 0);
    return 1;
}

// tests/scene.py

static VkClearAttachment paints[5];
static VkClearRect places[5];

// Plain colours, which sRGB doesn't change: every part is 0 or 1.
static void mark(u32 i, s32 x, s32 y, u32 size, u32 rgb) {
    paints[i] = (VkClearAttachment){VK_IMAGE_ASPECT_COLOR_BIT, 0, {{{(float)(rgb >> 2 & 1), (float)(rgb >> 1 & 1), (float)(rgb & 1), 1}}}};
    places[i] = (VkClearRect){{{x * MARK_SCALE, y * MARK_SCALE}, {size * MARK_SCALE, size * MARK_SCALE}}, 0, 1};
}

static void add_marks(VkCommandBuffer commands) {
    for (u32 i = 0; i < 5; i++) vkCmdClearAttachments(commands, 1, &paints[i], 1, &places[i]);
}

static void marked_frame(void) {
    static u32 time;
    mark(0, 0, 0, 24, 4), mark(1, 616, 0, 24, 2), mark(2, 0, 336, 24, 1), mark(3, 616, 336, 24, 7), mark(4, mark_x - 6, mark_y - 6, 13, 5);
    show_frame((struct push){(float)mark_x / 640, (float)mark_y / 360, (float)time++ / 60, 1, 0}, add_marks);
    bogo_video_wait();
    bogo_input_state(&now);
}

// Playing

static void keep_place(const float *place) {
    s64 file = bogo_file_open(NAME("save:/place"), 1);
    if (file < 0) return;
    bogo_file_write(file, 0, place, 8);
    bogo_file_close(file);
}

static int play(void) {
    struct input in = {0};
    float place[2] = {0.5f, 0.3f}, bright = 1;
    u32 held = 0;
    s64 file = bogo_file_open(NAME("save:/place"), 0);
    if (file >= 0) bogo_file_read(file, 0, place, 8), bogo_file_close(file);
    for (u32 time = 0;; time++) {
        bogo_input_state(&in);
        float x = (float)in.left_x / 32767, y = -(float)in.left_y / 32767;
        if (in.buttons & BUTTON_LEFT) x = -1;
        if (in.buttons & BUTTON_RIGHT) x = 1;
        if (in.buttons & BUTTON_UP) y = -1;
        if (in.buttons & BUTTON_DOWN) y = 1;
        place[0] = clamp(place[0] + x * 0.008f, 0.03f, 0.97f), place[1] = clamp(place[1] + y * 0.012f, 0.05f, 0.58f);
        if (in.buttons & ~held & BUTTON_A) bright = 2.5f, store(&struck, struck + 1);
        if (held && !in.buttons) keep_place(place);
        held = in.buttons, bright += (1 - bright) * 0.05f;
        if (!show_frame((struct push){place[0], place[1], (float)time / 60, bright, 0}, 0)) return 0;
    }
}

EXPORT void nnMain(void) {
    u64 mode = bogo_host_argument();
    if (!prepare()) return;
    if (mode < 3 && !start_sound()) return;
    int good = mode == 0 ? play() : mode == 3 ? check_all() : mode == 4 ? measure() : follow_steps(mode == 2) == 0;
    if (good && finish()) say("all right", 0, 0);
}

HIDDEN int fixture_entry(void) { return 99; }
