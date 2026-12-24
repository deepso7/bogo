// A program that keeps the host as busy as a recorded minute of Hades did, and says how evenly its
// frames came. How often each thing happens is from the recording, which docs/research/07-hades.md
// describes. Which thread does it, how much a file or a save holds and how long a job takes aren't in
// it, so those are guesses, marked "guess" below. The GPU gets far less to do than a game would give it.
//
// The host's argument is how many seconds to run. With 1000 added, pipelines are made by the thread
// that draws, one every other frame, instead of in bursts beside it. With 2000 added, only a corner of
// every picture is drawn: for emulators, whose GPU is the processor that everything else needs too.
#define MEMORY_FUNCTIONS
#define MARK_SCALE 3
// The headers have more than this program needs.
#pragma clang diagnostic ignored "-Wunused-function"
#include "setup.h"
#include "sdk_names.h"
#include "sync.h"

HIDDEN void _init(void) {}
static void marked_frame(void) {}

// For each frame
#define PASSES 32
#define JOBS 28
// For each minute
#define PIPELINES 1856
#define FILES_READ 1625
#define FOLDERS_LISTED 42
// For the whole run
#define SAVES 3
// Guesses
#define READS_IN_A_FILE 53
#define READ_SIZE 0x4000
#define SAVE_SIZE 0x50000
#define JOB_ROUNDS 100000
#define UPLOAD_SIDE 256

#define STREAM_FILES 32
#define TEXTURES 16
#define TARGETS 4
#define MOST_UPLOADS 3
#define MOST_PIPELINES 8192
#define SECOND (1000 * TICKS_PER_MILLISECOND)

static u64 length, started;
static int draws_make_pipelines, draws_corners;
static u32 stopping, broken;

static void give_up(void) { store(&broken, 1), store(&stopping, 1); }

// Threads

#define THREADS 16
struct thread { u32 handle, number; void (*run)(u32 number); };
static u8 stacks[THREADS][0x8000] __attribute__((aligned(4096)));
static struct thread threads[THREADS], first;
static u32 thread_count;

static u32 self(void) {
    struct thread *t;
    __asm__ volatile("mrs %0, tpidr_el0" : "=r"(t));
    return t->handle;
}

static void set_self(struct thread *t) { __asm__ volatile("msr tpidr_el0, %0" : : "r"(t)); }

static void run_thread(void *argument) {
    struct thread *t = argument;
    set_self(t);
    t->run(t->number);
    call_exit_thread(0, 0, 0, 0);
}

static int start_threads(u32 count, s32 priority, void (*run)(u32 number)) {
    for (u32 i = 0; i < count; i++) {
        struct thread *t = &threads[thread_count];
        t->number = i, t->run = run;
        CHECK(call_create_thread(&t->handle, run_thread, t, stacks[thread_count] + sizeof stacks[0], priority, (s32)(thread_count % 3)) == 0);
        thread_count++;
        CHECK(call_start_thread(t->handle, 0, 0, 0) == 0);
    }
    return 1;
}

// Measuring

struct cost { u64 worst, all; u32 count; };
static struct cost whole_frame, waiting_update, waiting_gpu, acquiring, recording, linking, presenting;
static struct cost making, reading, opening, saving;

static void add_cost(struct cost *c, u64 before) {
    u64 took = ticks() - before;
    if (took > c->worst) c->worst = took;
    c->all += took, c->count++;
}

static s64 as_microseconds(u64 t) { return (s64)(t * 1000 / TICKS_PER_MILLISECOND); }
static void say_cost(const char *what, struct cost c) { say(what, as_microseconds(c.count ? c.all / c.count : 0), as_microseconds(c.worst)); }

// How many frames took so many tenths of a millisecond.
static u32 spread[2000];
static u32 late_frames;

static void add_frame(u64 took) {
    u64 tenths = took * 10 / TICKS_PER_MILLISECOND;
    spread[tenths < 2000 ? tenths : 1999]++;
    if (took > 25 * TICKS_PER_MILLISECOND) late_frames++;
}

// What `part` of 1000 frames stayed below, in microseconds.
static s64 below_which(u32 part) {
    u64 seen = 0;
    for (u32 i = 0; i < 2000; i++) if ((seen += spread[i]) * 1000 >= (u64)whole_frame.count * part) return (i + 1) * 100;
    return 0;
}

// Work that several threads share, and the step from updating a frame to drawing it.

static u32 crew_lock, job_key, done_key, turn_key;
static u32 jobs_waiting, jobs_left;
static u64 updated, drawn;
static volatile float worked;

static void work(void) {
    float x = worked;
    for (u32 i = 0; i < JOB_ROUNDS; i++) x = x * 0.999f + 0.5f;
    worked = x;
}

static void do_jobs(u32 number) {
    (void)number;
    for (;;) {
        lock(&crew_lock, self());
        while (!jobs_waiting && !load(&stopping)) wait_on(&job_key, &crew_lock, self(), 100 * MILLISECOND);
        if (!jobs_waiting) { unlock(&crew_lock, self()); return; }
        jobs_waiting--;
        unlock(&crew_lock, self());
        work();
        lock(&crew_lock, self());
        jobs_left--, wake(&done_key, 1);
        unlock(&crew_lock, self());
    }
}

static void share_jobs(void) {
    lock(&crew_lock, self());
    jobs_waiting = jobs_left = JOBS;
    for (u32 i = 0; i < JOBS; i++) wake(&job_key, 1);
    while (jobs_left) wait_on(&done_key, &crew_lock, self(), -1);
    unlock(&crew_lock, self());
}

static void hand_over(void) {
    lock(&crew_lock, self());
    updated++, wake(&turn_key, -1);
    unlock(&crew_lock, self());
}

// Waits for the next frame as the game's main loop does: it reads the clock again and again, and calls
// nothing else. One frame may be updated while the one before is drawn. A host must let this thread
// sleep, so what counts is how long it was awake: a sleep shows as a long time between two reads.
static u64 awake, waited;
static u32 waits;

static void wait_for_turn(void) {
    static u64 due;
    u64 now = read_clock(), begin = now;
    if (!due || now > due + 4 * SECOND / 60) due = now;
    while ((now < due || __atomic_load_n(&updated, __ATOMIC_ACQUIRE) > __atomic_load_n(&drawn, __ATOMIC_ACQUIRE) + 1) && now - begin < SECOND) {
        u64 next = read_clock();
        if (next - now < TICKS_PER_MILLISECOND / 50) awake += next - now;
        now = next;
    }
    due += SECOND / 60, waits++, waited += now - begin;
}

static int take_over(void) {
    lock(&crew_lock, self());
    while (updated == drawn && !load(&stopping)) wait_on(&turn_key, &crew_lock, self(), 100 * MILLISECOND);
    int more = updated != drawn;
    unlock(&crew_lock, self());
    return more;
}

static void drew(void) {
    lock(&crew_lock, self());
    drawn++, wake(&turn_key, -1);
    unlock(&crew_lock, self());
}

// Pipelines. The program keeps them all, as the game did.

static VkRenderPass small;
static VkShaderModule modules[2];
static VkPipeline pipelines[MOST_PIPELINES];
static u32 pipeline_count;

static int make_varied(void) {
    u32 n = pipeline_count;
    if (n == MOST_PIPELINES) return 1;
    VkSpecializationMapEntry where = {0, 0, 4};
    VkSpecializationInfo constants = {1, &where, 4, &n};
    VkRenderPass own;
    u64 before = ticks();
    if (!make_pass(&own, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0) || !link_pipeline(&pipelines[n], own, modules, &constants, 0)) return 0;
    vkDestroyRenderPass(device, own, 0);
    add_cost(&making, before);
    store(&pipeline_count, n + 1);
    return 1;
}

// Two seconds' worth at once, as if a new room began. A guess: the recording has only their number.
static void make_beside(u32 number) {
    (void)number;
    if (draws_make_pipelines) return;
    for (u64 due = started; !load(&stopping); due += 2 * SECOND) {
        while (ticks() < due) { if (load(&stopping)) return; call_sleep(10 * MILLISECOND, 0, 0, 0); }
        for (u32 i = 0; i < PIPELINES / 30 && !load(&stopping); i++) if (!make_varied()) { give_up(); return; }
    }
}

// Drawing

static struct image textures[TEXTURES], targets[TARGETS];
static VkFramebuffer target_buffers[TARGETS];
static VkDescriptorPool many_sets;
static VkDescriptorSet texture_sets[TEXTURES];
static struct buffer corners;
static struct { VkDeviceMemory memory; u8 *bytes; } uploads;
static struct { VkCommandPool pool; VkCommandBuffer copies, draws; VkBuffer buffers[MOST_UPLOADS]; u32 uploads; } slots[2];

#define UPLOAD_SIZE (UPLOAD_SIDE * UPLOAD_SIDE * 4)

static VkBufferCreateInfo upload_info(void) {
    return (VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, UPLOAD_SIZE, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, 0};
}

static int make_uploads(void) {
    VkBufferCreateInfo info = upload_info();
    VkBuffer one;
    VkMemoryRequirements needs;
    CHECK(vkCreateBuffer(device, &info, 0, &one) == VK_SUCCESS);
    vkGetBufferMemoryRequirements(device, one, &needs);
    vkDestroyBuffer(device, one, 0);
    // Room for every upload at a distance that suits any alignment.
    VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, 2 * MOST_UPLOADS * 2 * UPLOAD_SIZE, memory_type(needs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    CHECK(needs.size <= 2 * UPLOAD_SIZE && vkAllocateMemory(device, &memory, 0, &uploads.memory) == VK_SUCCESS);
    CHECK(vkMapMemory(device, uploads.memory, 0, VK_WHOLE_SIZE, 0, (void **)&uploads.bytes) == VK_SUCCESS);
    return 1;
}

static int make_scene(void) {
    if (!make_pass(&small, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0)) return 0;
    if (!make_module(&modules[0], full_code, sizeof full_code) || !make_module(&modules[1], varied_code, sizeof varied_code)) return 0;
    while (pipeline_count < PASSES) if (!make_varied()) return 0;
    if (!make_buffer(&corners, 256) || !make_uploads()) return 0;
    for (u32 i = 0; i < 3; i++) ((u16 *)corners.bytes)[i] = (u16)i;

    VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, TEXTURES};
    VkDescriptorPoolCreateInfo from = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, 0, 0, TEXTURES, 1, &size};
    CHECK(vkCreateDescriptorPool(device, &from, 0, &many_sets) == VK_SUCCESS);
    VkCommandBuffer commands = begin_once();
    for (u32 i = 0; i < TEXTURES; i++) {
        if (!make_image(&textures[i], VK_FORMAT_R8G8B8A8_UNORM, UPLOAD_SIDE, UPLOAD_SIDE, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return 0;
        change_layout(commands, textures[i].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        VkDescriptorSetAllocateInfo which = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, 0, many_sets, 1, &set_layout};
        CHECK(vkAllocateDescriptorSets(device, &which, &texture_sets[i]) == VK_SUCCESS);
        VkDescriptorImageInfo image = {sampler, textures[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, 0, texture_sets[i], 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &image, 0, 0};
        vkUpdateDescriptorSets(device, 1, &write, 0, 0);
    }
    if (!end_once()) return 0;
    for (u32 i = 0; i < TARGETS; i++) {
        if (!make_image(&targets[i], VK_FORMAT_R8G8B8A8_UNORM, WIDTH / 4, HEIGHT / 4, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return 0;
        if (!make_target(&target_buffers[i], small, &targets[i].view, 1, WIDTH / 4, HEIGHT / 4)) return 0;
    }
    for (u32 i = 0; i < 2; i++) {
        VkCommandPoolCreateInfo own = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, 0, family};
        CHECK(vkCreateCommandPool(device, &own, 0, &slots[i].pool) == VK_SUCCESS);
        VkCommandBufferAllocateInfo which = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, slots[i].pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2};
        VkCommandBuffer both[2];
        CHECK(vkAllocateCommandBuffers(device, &which, both) == VK_SUCCESS);
        slots[i].copies = both[0], slots[i].draws = both[1];
    }
    return 1;
}

static void free_uploads(u32 slot) {
    for (u32 i = 0; i < slots[slot].uploads; i++) vkDestroyBuffer(device, slots[slot].buffers[i], 0);
    slots[slot].uploads = 0;
}

// Twelve in five frames, each through a buffer of its own that lives for one frame.
static int record_uploads(u32 slot, u64 frame) {
    VkCommandBuffer commands = slots[slot].copies;
    VkBufferCreateInfo info = upload_info();
    u32 count = (u32)((frame + 1) * 12 / 5 - frame * 12 / 5);
    for (u32 i = 0; i < count; i++) {
        VkBuffer buffer;
        VkMemoryRequirements needs;
        CHECK(vkCreateBuffer(device, &info, 0, &buffer) == VK_SUCCESS);
        slots[slot].buffers[slots[slot].uploads++] = buffer;
        vkGetBufferMemoryRequirements(device, buffer, &needs);
        u64 at = (u64)(slot * MOST_UPLOADS + i) * 2 * UPLOAD_SIZE;
        CHECK(vkBindBufferMemory(device, buffer, uploads.memory, at) == VK_SUCCESS);
        for (u32 k = 0; k < UPLOAD_SIZE / 8; k++) ((u64 *)(uploads.bytes + at))[k] = 0xff406080ff806040ul + frame * 0x10000;
        VkImage to = textures[(frame * MOST_UPLOADS + i) % TEXTURES].image;
        change_layout(commands, to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy part = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {UPLOAD_SIDE, UPLOAD_SIDE, 1}};
        vkCmdCopyBufferToImage(commands, buffer, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &part);
        change_layout(commands, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return 1;
}

static void begin_pass(VkCommandBuffer commands, VkRenderPass in, VkFramebuffer to, u32 width, u32 height, VkPipeline with) {
    VkClearValue clear = {{{0, 0, 0, 1}}};
    VkRenderPassBeginInfo start = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, 0, in, to, {{0, 0}, {width, height}}, 1, &clear};
    VkViewport view = {0, 0, (float)width, (float)height, 0, 1};
    VkRect2D all = {{0, 0}, {draws_corners ? 16 : width, draws_corners ? 16 : height}};
    VkDeviceSize none = 0;
    vkCmdBeginRenderPass(commands, &start, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, with);
    vkCmdSetViewport(commands, 0, 1, &view), vkCmdSetScissor(commands, 0, 1, &all);
    vkCmdBindVertexBuffers(commands, 0, 1, &corners.buffer, &none);
    vkCmdBindIndexBuffer(commands, corners.buffer, 0, VK_INDEX_TYPE_UINT16);
}

static void bind_set(VkCommandBuffer commands, VkDescriptorSet which) { vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &which, 0, 0); }

static void record_draws(VkCommandBuffer commands, u64 frame, u32 shown_image) {
    struct push push = {0.5f, 0.3f, (float)frame / 60, 1, 0};
    u32 newest = load(&pipeline_count);
    vkCmdSetDepthBias(commands, 0, 0, 0);
    vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
    for (u32 p = 0; p < PASSES; p++) {
        VkImage target = targets[p % TARGETS].image;
        begin_pass(commands, small, target_buffers[p % TARGETS], WIDTH / 4, HEIGHT / 4, pipelines[newest - 1 - p]);
        bind_set(commands, texture_sets[p % TEXTURES]), bind_set(commands, texture_sets[(p + 1) % TEXTURES]);
        for (u32 d = 0; d < 6u + (p % 5 != 0); d++) bind_set(commands, texture_sets[(p + d) % TEXTURES]), vkCmdDrawIndexed(commands, 3, 1, 0, 0, 0);
        vkCmdEndRenderPass(commands);
        change_layout(commands, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        change_layout(commands, target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }
    begin_pass(commands, pass, shown_targets[shown_image], WIDTH, HEIGHT, night);
    bind_set(commands, set);
    vkCmdDrawIndexed(commands, 3, 1, 0, 0, 0);
    vkCmdEndRenderPass(commands);
}

static int draw_frame(u64 frame) {
    u32 slot = (u32)(frame % 2), n = 99;
    u64 before = ticks();
    if (vkGetFenceStatus(device, frames[slot].done) != VK_SUCCESS) CHECK(vkWaitForFences(device, 1, &frames[slot].done, VK_TRUE, ~0ul) == VK_SUCCESS);
    CHECK(vkResetFences(device, 1, &frames[slot].done) == VK_SUCCESS && vkResetCommandPool(device, slots[slot].pool, 0) == VK_SUCCESS);
    add_cost(&waiting_gpu, before), before = ticks();
    CHECK(vkAcquireNextImageKHR(device, swapchain, ~0ul, frames[slot].ready, 0, &n) == VK_SUCCESS && n < shown_count);
    add_cost(&acquiring, before), before = ticks();
    if (draws_make_pipelines && frame % 2) { if (!make_varied()) return 0; add_cost(&linking, before), before = ticks(); }

    free_uploads(slot);
    VkCommandBuffer both[2] = {slots[slot].copies, slots[slot].draws};
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, 0, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, 0};
    CHECK(vkBeginCommandBuffer(both[0], &begin) == VK_SUCCESS && vkBeginCommandBuffer(both[1], &begin) == VK_SUCCESS);
    if (!record_uploads(slot, frame)) return 0;
    record_draws(both[1], frame, n);
    CHECK(vkEndCommandBuffer(both[0]) == VK_SUCCESS && vkEndCommandBuffer(both[1]) == VK_SUCCESS);
    add_cost(&recording, before), before = ticks();

    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo first_part = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &both[0], 0, 0};
    VkSubmitInfo second_part = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 1, &frames[slot].ready, &stage, 1, &both[1], 1, &frames[slot].drawn};
    VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, 0, 1, &frames[slot].drawn, 1, &swapchain, &n, 0};
    CHECK(vkQueueSubmit(queue, 1, &first_part, 0) == VK_SUCCESS && vkQueueSubmit(queue, 1, &second_part, frames[slot].done) == VK_SUCCESS);
    CHECK(vkQueuePresentKHR(queue, &present) == VK_SUCCESS);
    add_cost(&presenting, before);
    return 1;
}

static void draw_frames(u32 number) {
    (void)number;
    u64 last = 0;
    for (u64 frame = 0;; frame++) {
        u64 before = ticks();
        if (!take_over()) break;
        add_cost(&waiting_update, before);
        if (!draw_frame(frame)) { give_up(); break; }
        u64 now_shown = ticks();
        if (last) add_frame(now_shown - last), add_cost(&whole_frame, last);
        last = now_shown;
        drew();
    }
}

// Files, sound, and the threads that mostly wait

static struct cost read_costs[2], open_costs[2];
static u8 read_into[2][READ_SIZE];

static int read_one(u32 number, u32 which) {
    char name[] = "rom:/stream/00";
    u64 file, got;
    s64 size;
    name[12] = (char)('0' + which / 10), name[13] = (char)('0' + which % 10);
    u64 before = ticks();
    CHECK(open_file(&file, name, READ) == 0 && file_size(&size, file) == 0 && size > 0);
    add_cost(&open_costs[number], before);
    for (u32 i = 0; i < READS_IN_A_FILE; i++) {
        before = ticks();
        CHECK(read_file(&got, file, (s64)(i * READ_SIZE) % size, read_into[number], READ_SIZE) == 0 && got > 0);
        add_cost(&read_costs[number], before);
    }
    close_file(file);
    return 1;
}

static int list_folder(void) {
    static struct entry entries[STREAM_FILES];
    u64 folder;
    s64 count;
    CHECK(open_folder(&folder, "rom:/stream", FILES) == 0 && read_folder(&count, entries, folder, STREAM_FILES) == 0 && count == STREAM_FILES);
    close_folder(folder);
    return 1;
}

static void read_files(u32 number) {
    u32 which = number, listed = 0;
    for (u64 due = started; !load(&stopping); due += 2 * 60 * SECOND / FILES_READ) {
        while (ticks() < due) call_sleep(MILLISECOND, 0, 0, 0);
        if (!read_one(number, which = (which + 2) % STREAM_FILES)) { give_up(); return; }
        if (number == 0 && (ticks() - started) * FOLDERS_LISTED / (60 * SECOND) > listed && ++listed && !list_folder()) { give_up(); return; }
    }
}

static u32 sound_buffers, sound_gaps;

static int play_sound(void) {
    static s16 samples[4][2048];
    static u8 out[128] __attribute__((aligned(16)));
    static struct event played;
    struct sound_buffer buffers[4], *done;
    struct sound_parameter wanted;
    u32 at = 0, index;
    sound_defaults(&wanted);
    CHECK(open_sound(out, &played, &wanted) == 0);
    for (u32 i = 0; i < 4; i++) set_buffer(&buffers[i], samples[i], sizeof samples[i], sizeof samples[i]), append(out, &buffers[i]);
    CHECK(start_output(out) == 0);
    while (!load(&stopping)) {
        if (call_wait(&index, &played.reader, 1, 100 * MILLISECOND) != 0) continue;
        call_reset_signal(played.reader, 0, 0, 0);
        u32 finished = 0;
        for (; (done = released(out)); finished++) {
            s16 *to = (s16 *)done->samples;
            for (u32 k = 0; k < 1024; k++, at++) to[2 * k] = to[2 * k + 1] = (s16)(sine((s32)(at * 220 * 1024 / RATE)) * 1500);
            append(out, done);
        }
        // Nothing was left to play.
        sound_buffers += finished, sound_gaps += finished >= 4;
    }
    stop_output(out), close_sound(out);
    return 1;
}

static void mix_sound(u32 number) {
    (void)number;
    if (!play_sound()) give_up();
}

// The game's thread that asks for a network without a pause; see 07-hades.md.
static void ask_network(u32 number) {
    (void)number;
    while (!load(&stopping)) {
        u32 rounds = 0;
        ask_for_network();
        while (is_on_hold() && ++rounds < 2000) call_sleep(0, 0, 0, 0);
        if (rounds == 2000) forget_network();
        is_available();
    }
}

static void wait_often(u32 number) {
    static u32 own_lock[8], key[8];
    while (!load(&stopping)) {
        lock(&own_lock[number], self());
        wait_on(&key[number], &own_lock[number], self(), 100 * MILLISECOND);
        unlock(&own_lock[number], self());
    }
}

// The thread that updates, which also saves. Whether the game's does is a guess, and the worse case.

static int save_all(u32 which) {
    static u8 state[SAVE_SIZE];
    for (u32 i = 0; i < SAVE_SIZE; i += 64) state[i] = (u8)(which + i);
    u64 before = ticks();
    create_file("save:/progress", 0);
    CHECK(write_some("save:/progress", state, SAVE_SIZE) == 0 && commit("save") == 0);
    add_cost(&saving, before);
    return 1;
}

static void use_controller(void) {
    static const struct shake still = {0, 160, 0, 320};
    u32 one = 0, motor = 3;
    struct pad pad;
    pad_style(&one), pad_style(&one), pad_style(&one), full_state(&pad, &one);
    for (u32 i = 0; i < 3; i++) send_shakes(&motor, &still, 1);
}

static void say_results(void);

static int run(void) {
    static u8 cache[0x4000];
    struct user user;
    s32 priority;
    u32 saved = 0, index;
    CHECK(last_user(&user) == 0 && ensure_save(&user) == 0 && mount_save("save", &user) == 0 && mount_rom("rom", cache, sizeof cache) == 0);
    CHECK(call_get_priority(&priority, CURRENT_THREAD) == 0);
    set_styles(7);
    started = ticks();
    // Only the network thread's priority is known. The others are guesses within what programs use.
    if (!start_threads(4, 44, do_jobs) || !start_threads(1, 40, draw_frames) || !start_threads(1, 28, mix_sound) || !start_threads(2, 50, read_files)
        || !start_threads(1, 50, make_beside) || !start_threads(1, 31, ask_network) || !start_threads(6, 44, wait_often)) return 0;
    while (ticks() - started < length && !load(&stopping)) {
        use_controller();
        share_jobs();
        // In the middle of each third of the run.
        if (saved < SAVES && (ticks() - started) * 2 * SAVES >= length * (2 * saved + 1) && !save_all(saved++)) return 0;
        hand_over();
        wait_for_turn();
    }
    store(&stopping, 1);
    for (u32 i = 0; i < THREADS; i++) CHECK(call_wait(&index, &threads[i].handle, 1, 20000 * MILLISECOND) == 0);
    CHECK(!load(&broken) && sdk_calls_failed == 0);
    say_results();
    say("us awake of each wait by the clock", as_microseconds(awake / waits), as_microseconds(waited / waits));
    CHECK(awake < waits * TICKS_PER_MILLISECOND + waited / 20);
    return 1;
}

static struct cost both_costs(const struct cost *c) { return (struct cost){c[0].worst > c[1].worst ? c[0].worst : c[1].worst, c[0].all + c[1].all, c[0].count + c[1].count}; }

static void say_results(void) {
    u64 time = whole_frame.all / TICKS_PER_MILLISECOND;
    reading = both_costs(read_costs), opening = both_costs(open_costs);
    say("frames, and milliseconds", whole_frame.count, (s64)time);
    say("frames over 25 ms, and the slowest in us", late_frames, as_microseconds(whole_frame.worst));
    say("us that half of the frames stayed below, and 99 of 100", below_which(500), below_which(990));
    say("pipelines, and files", pipeline_count, opening.count);
    say("sound buffers, and gaps", sound_buffers, sound_gaps);
    say_cost("us average and worst: waiting for the update", waiting_update);
    say_cost("us average and worst: waiting for the GPU", waiting_gpu);
    say_cost("us average and worst: acquiring", acquiring);
    say_cost("us average and worst: recording", recording);
    if (draws_make_pipelines) say_cost("us average and worst: pipelines while drawing", linking);
    say_cost("us average and worst: submitting and presenting", presenting);
    say_cost("us average and worst: a pipeline", making);
    say_cost("us average and worst: opening a file", opening);
    say_cost("us average and worst: a read", reading);
    say_cost("us average and worst: a save", saving);
}

static void free_scene(void) {
    vkDeviceWaitIdle(device);
    for (u32 i = 0; i < 2; i++) free_uploads(i), vkDestroyCommandPool(device, slots[i].pool, 0);
    for (u32 i = 0; i < TARGETS; i++) vkDestroyFramebuffer(device, target_buffers[i], 0), free_image(&targets[i]);
    for (u32 i = 0; i < TEXTURES; i++) free_image(&textures[i]);
    for (u32 i = 0; i < pipeline_count; i++) vkDestroyPipeline(device, pipelines[i], &ALLOCATOR);
    for (u32 i = 0; i < 2; i++) vkDestroyShaderModule(device, modules[i], 0);
    vkDestroyDescriptorPool(device, many_sets, 0), vkDestroyRenderPass(device, small, 0);
    free_buffer(&corners), vkFreeMemory(device, uploads.memory, 0);
}

EXPORT u32 main_thread(void) __asm__("bogo_main_thread");

EXPORT void nnMain(void) {
    u64 asked = bogo_host_argument();
    length = (asked % 1000) * SECOND, draws_make_pipelines = asked / 1000 & 1, draws_corners = asked / 1000 >= 2;
    first.handle = main_thread();
    set_self(&first);
    if (!length || !prepare() || !make_scene() || !run()) return;
    free_scene();
    if (finish()) say("all right", 0, 0);
}

HIDDEN int fixture_entry(void) { return 99; }
