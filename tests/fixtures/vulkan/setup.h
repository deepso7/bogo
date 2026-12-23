// Vulkan for the fixture: what every program has to make before it can draw. The functions that
// return an int print the check that failed, and answer 0 then.
#pragma once
#include "steps.h"
#include "vulkan/vulkan_core.h"
#include "vulkan/vulkan_vi.h"
#include "shaders.h"

#define WIDTH 1920
#define HEIGHT 1080
#define IMAGES 3
#define COLOR_FORMAT VK_FORMAT_R8G8B8A8_SRGB

// Whoever calls these stops the program. The driver must never get them.
static void *never_allocate(void *data, size_t size, size_t alignment, VkSystemAllocationScope scope) {
    (void)data, (void)size, (void)alignment, (void)scope;
    call_break(0, 0, 0, 0);
    return 0;
}
static void *never_move(void *data, void *old, size_t size, size_t alignment, VkSystemAllocationScope scope) { return (void)old, never_allocate(data, size, alignment, scope); }
static void never_free(void *data, void *old) { if (old) never_allocate(data, 0, 0, VK_SYSTEM_ALLOCATION_SCOPE_COMMAND); }
static const VkAllocationCallbacks ALLOCATOR = {0, never_allocate, never_move, never_free, 0, 0};

static VkInstance instance;
static VkPhysicalDevice gpu;
static VkDevice device;
static VkQueue queue;
static u32 family;
static VkSurfaceKHR surface;
static VkSwapchainKHR swapchain;
static VkImage shown[IMAGES + 1];
static VkImageView shown_views[IMAGES + 1];
static VkFramebuffer shown_targets[IMAGES + 1];
static u32 shown_count;
static VkRenderPass pass;
static VkDescriptorSetLayout set_layout;
static VkPipelineLayout layout;
static VkPipeline night;
static VkDescriptorSet set;
static VkSampler sampler;
static PFN_vkCmdDraw draw;

struct push { float x, y, time, bright, depth; };

static int is_named(const char *a, const char *b) {
    for (; *a && *a == *b; a++, b++) {}
    return *a == *b;
}

static int make_instance(void) {
    static VkExtensionProperties found[8];
    u32 version = 0, count = 0;
    CHECK(vkEnumerateInstanceVersion(&version) == VK_SUCCESS && version == VK_API_VERSION_1_1);
    CHECK(vkEnumerateInstanceLayerProperties(&count, 0) == VK_SUCCESS && count == 0);
    CHECK(vkEnumerateInstanceExtensionProperties(0, &count, 0) == VK_SUCCESS && count >= 2 && count <= 8);
    u32 fewer = 1;
    CHECK(vkEnumerateInstanceExtensionProperties(0, &fewer, found) == VK_INCOMPLETE && fewer == 1);
    CHECK(vkEnumerateInstanceExtensionProperties(0, &count, found) == VK_SUCCESS);
    int has_window = 0;
    for (u32 i = 0; i < count; i++) if (is_named(found[i].extensionName, "VK_NN_vi_surface")) has_window = 1;
    CHECK(has_window);

    const char *names[2] = {"VK_KHR_surface", "VK_NN_vi_surface"}, *unknown = "VK_KHR_android_surface";
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "fixture", 1, "none", 1, VK_API_VERSION_1_1};
    VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &app, 0, 0, 1, &unknown};
    CHECK(vkCreateInstance(&info, 0, &instance) == VK_ERROR_EXTENSION_NOT_PRESENT);
    CHECK(vkCreateInstance((const VkInstanceCreateInfo *)8, 0, &instance) == VK_ERROR_INITIALIZATION_FAILED);
    info.enabledExtensionCount = 2, info.ppEnabledExtensionNames = names;
    CHECK(vkCreateInstance(&info, &ALLOCATOR, &instance) == VK_SUCCESS);
    count = 1;
    VkResult result = vkEnumeratePhysicalDevices(instance, &count, &gpu);
    CHECK((result == VK_SUCCESS || result == VK_INCOMPLETE) && count == 1);
    return 1;
}

static int make_device(void) {
    static VkQueueFamilyProperties families[8];
    static VkExtensionProperties found[16];
    static VkPhysicalDeviceProperties facts;
    static VkPhysicalDeviceFeatures wanted;
    vkGetPhysicalDeviceProperties(gpu, &facts);
    CHECK(facts.apiVersion == VK_API_VERSION_1_1 && facts.deviceName[0] != 0);
    u32 count = 8;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families);
    for (family = 0; family < count && !(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT); family++) {}
    CHECK(family < count);
    count = 16;
    CHECK(vkEnumerateDeviceExtensionProperties(gpu, 0, &count, found) == VK_SUCCESS);
    int has_swapchain = 0;
    for (u32 i = 0; i < count; i++) if (is_named(found[i].extensionName, "VK_KHR_swapchain")) has_swapchain = 1;
    CHECK(has_swapchain);
    // Everything: what the GPU lacks must be turned off, not refused.
    for (u32 i = 0; i < sizeof wanted / 4; i++) ((VkBool32 *)&wanted)[i] = VK_TRUE;
    float priority = 1;
    const char *name = "VK_KHR_swapchain";
    VkDeviceQueueCreateInfo queues = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, family, 1, &priority};
    VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, 0, 0, 1, &queues, 0, 0, 1, &name, &wanted};
    CHECK(vkCreateDevice(gpu, &info, &ALLOCATOR, &device) == VK_SUCCESS);
    vkGetDeviceQueue(device, family, 0, &queue);
    // Some engines ask for every function by name, and may ask for ones that don't exist.
    draw = (PFN_vkCmdDraw)vkGetDeviceProcAddr(device, "vkCmdDraw");
    CHECK(draw != 0 && vkGetInstanceProcAddr(instance, "vkCmdDraw") == (PFN_vkVoidFunction)draw);
    CHECK(vkGetInstanceProcAddr(instance, "vkCreateNothing") == 0 && vkGetInstanceProcAddr(instance, (const char *)8) == 0);
    return 1;
}

static u32 memory_type(u32 allowed, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties have;
    vkGetPhysicalDeviceMemoryProperties(gpu, &have);
    for (u32 i = 0; i < have.memoryTypeCount; i++)
        if (allowed >> i & 1 && (have.memoryTypes[i].propertyFlags & (flags | VK_MEMORY_PROPERTY_PROTECTED_BIT)) == flags) return i;
    return 0;
}

struct buffer { VkBuffer buffer; VkDeviceMemory memory; u8 *bytes; };

// A buffer that both sides can use.
static int make_buffer(struct buffer *b, u64 size) {
    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, 0};
    CHECK(vkCreateBuffer(device, &info, 0, &b->buffer) == VK_SUCCESS);
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(device, b->buffer, &needs);
    VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, needs.size, memory_type(needs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    CHECK(vkAllocateMemory(device, &memory, 0, &b->memory) == VK_SUCCESS);
    CHECK(vkBindBufferMemory(device, b->buffer, b->memory, 0) == VK_SUCCESS);
    CHECK(vkMapMemory(device, b->memory, 0, VK_WHOLE_SIZE, 0, (void **)&b->bytes) == VK_SUCCESS);
    return 1;
}

static void free_buffer(struct buffer *b) {
    vkUnmapMemory(device, b->memory);
    vkDestroyBuffer(device, b->buffer, 0);
    vkFreeMemory(device, b->memory, 0);
}

struct image { VkImage image; VkDeviceMemory memory; VkImageView view; };

static int make_view(VkImageView *view, VkImage image, VkFormat format, VkImageAspectFlags aspect) {
    VkImageViewCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, 0, 0, image, VK_IMAGE_VIEW_TYPE_2D, format, {0}, {aspect, 0, 1, 0, 1}};
    CHECK(vkCreateImageView(device, &info, 0, view) == VK_SUCCESS);
    return 1;
}

static int make_image(struct image *i, VkFormat format, u32 width, u32 height, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, 0, 0, VK_IMAGE_TYPE_2D, format, {width, height, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL, usage, VK_SHARING_MODE_EXCLUSIVE, 0, 0, VK_IMAGE_LAYOUT_UNDEFINED};
    CHECK(vkCreateImage(device, &info, 0, &i->image) == VK_SUCCESS);
    VkMemoryRequirements needs;
    vkGetImageMemoryRequirements(device, i->image, &needs);
    VkMemoryAllocateInfo memory = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, needs.size, memory_type(needs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    CHECK(vkAllocateMemory(device, &memory, 0, &i->memory) == VK_SUCCESS);
    CHECK(vkBindImageMemory(device, i->image, i->memory, 0) == VK_SUCCESS);
    i->view = 0;
    if (usage & ~(VkImageUsageFlags)(VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return make_view(&i->view, i->image, format, aspect);
    return 1;
}

static void free_image(struct image *i) {
    vkDestroyImageView(device, i->view, 0);
    vkDestroyImage(device, i->image, 0);
    vkFreeMemory(device, i->memory, 0);
}

static void change_layout(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &b);
}

// One command buffer at a time, which is waited for.
static VkCommandPool pool;
static VkCommandBuffer once;

static VkCommandBuffer begin_once(void) {
    if (!pool) {
        VkCommandPoolCreateInfo info = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, family};
        vkCreateCommandPool(device, &info, 0, &pool);
        VkCommandBufferAllocateInfo which = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        vkAllocateCommandBuffers(device, &which, &once);
    }
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, 0, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, 0};
    vkBeginCommandBuffer(once, &begin);
    return once;
}

static int end_once(void) {
    CHECK(vkEndCommandBuffer(once) == VK_SUCCESS);
    VkSubmitInfo info = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &once, 0, 0};
    CHECK(vkQueueSubmit(queue, 1, &info, 0) == VK_SUCCESS && vkQueueWaitIdle(queue) == VK_SUCCESS);
    return 1;
}

static int make_pass(VkRenderPass *out, VkFormat format, VkImageLayout last, int with_depth) {
    VkAttachmentDescription parts[2] = {
        {0, format, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, last},
        {0, VK_FORMAT_D16_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}};
    VkAttachmentReference color = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, depth = {1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription only = {0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, 0, 1, &color, 0, with_depth ? &depth : 0, 0, 0};
    VkSubpassDependency order[2] = {
        {VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0}};
    VkRenderPassCreateInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, 0, 0, with_depth ? 2 : 1, parts, 1, &only, 2, order};
    CHECK(vkCreateRenderPass(device, &info, 0, out) == VK_SUCCESS);
    return 1;
}

static int make_module(VkShaderModule *out, const u32 *code, u64 size) {
    VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, size, code};
    CHECK(vkCreateShaderModule(device, &info, &ALLOCATOR, out) == VK_SUCCESS);
    return 1;
}

// `constants` are for the second shader, or null.
static int link_pipeline(VkPipeline *out, VkRenderPass in, const VkShaderModule *modules, const VkSpecializationInfo *constants, int with_depth) {
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_VERTEX_BIT, modules[0], "main", 0},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_FRAGMENT_BIT, modules[1], "main", constants}};
    VkPipelineVertexInputStateCreateInfo vertices = {.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo shapes = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, 0, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0};
    VkPipelineViewportStateCreateInfo view = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, 0, 0, 1, 0, 1, 0};
    VkPipelineRasterizationStateCreateInfo raster = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .depthBiasEnable = VK_TRUE, .lineWidth = 1};
    VkPipelineMultisampleStateCreateInfo samples = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
    VkPipelineDepthStencilStateCreateInfo depth = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, .depthTestEnable = VK_TRUE, .depthCompareOp = VK_COMPARE_OP_LESS};
    VkPipelineColorBlendAttachmentState written = {.colorWriteMask = 15};
    VkPipelineColorBlendStateCreateInfo blend = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &written};
    VkDynamicState changing[3] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo dynamic = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, 0, 0, 3, changing};
    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, 0, 0, 2, stages, &vertices, &shapes, 0, &view, &raster, &samples, with_depth ? &depth : 0, &blend, &dynamic, layout, in, 0, 0, -1};
    CHECK(vkCreateGraphicsPipelines(device, 0, 1, &info, &ALLOCATOR, out) == VK_SUCCESS);
    return 1;
}

static int make_pipeline(VkPipeline *out, VkRenderPass in, const u32 *code, u64 size, int with_depth) {
    VkShaderModule modules[2];
    if (!make_module(&modules[0], full_code, sizeof full_code) || !make_module(&modules[1], code, size)) return 0;
    int made = link_pipeline(out, in, modules, 0, with_depth);
    vkDestroyShaderModule(device, modules[0], 0), vkDestroyShaderModule(device, modules[1], 0);
    return made;
}

static struct image texture;

#define NAME(text) text, sizeof text - 1
#define SIDE 16

// A texture that is read from a file straight into the driver's memory: 16 by 16 of the first
// letters, and black after the file's end.
static int make_texture(void) {
    struct buffer from;
    if (!make_buffer(&from, SIDE * SIDE * 4)) return 0;
    for (u32 i = 0; i < SIDE * SIDE; i++) ((u32 *)from.bytes)[i] = 0xff000000;
    s64 file = bogo_file_open(NAME("rom:/folder/hello.txt"), 0);
    CHECK(file >= 0 && bogo_file_read(file, 0, from.bytes, 20) == 20 && from.bytes[0] == 'H' && bogo_file_close(file) == 0);
    if (!make_image(&texture, VK_FORMAT_R8G8B8A8_UNORM, SIDE, SIDE, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return 0;
    VkCommandBuffer commands = begin_once();
    change_layout(commands, texture.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy part = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {SIDE, SIDE, 1}};
    vkCmdCopyBufferToImage(commands, from.buffer, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &part);
    change_layout(commands, texture.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!end_once()) return 0;
    free_buffer(&from);
    return 1;
}

static VkDescriptorPool sets;

static int make_layouts(void) {
    VkSamplerCreateInfo nearest = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    CHECK(vkCreateSampler(device, &nearest, 0, &sampler) == VK_SUCCESS);
    VkDescriptorSetLayoutBinding binding = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, 0};
    VkDescriptorSetLayoutCreateInfo info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, 0, 1, &binding};
    CHECK(vkCreateDescriptorSetLayout(device, &info, 0, &set_layout) == VK_SUCCESS);
    VkPushConstantRange range = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(struct push)};
    VkPipelineLayoutCreateInfo whole = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, 1, &set_layout, 1, &range};
    CHECK(vkCreatePipelineLayout(device, &whole, 0, &layout) == VK_SUCCESS);
    VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo from = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, 0, 0, 1, 1, &size};
    CHECK(vkCreateDescriptorPool(device, &from, 0, &sets) == VK_SUCCESS);
    VkDescriptorSetAllocateInfo which = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, 0, sets, 1, &set_layout};
    CHECK(vkAllocateDescriptorSets(device, &which, &set) == VK_SUCCESS);
    VkDescriptorImageInfo image = {sampler, texture.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, 0, set, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &image, 0, 0};
    vkUpdateDescriptorSets(device, 1, &write, 0, 0);
    return 1;
}

static int make_target(VkFramebuffer *out, VkRenderPass in, const VkImageView *views, u32 count, u32 width, u32 height) {
    VkFramebufferCreateInfo info = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, 0, 0, in, count, views, width, height, 1};
    CHECK(vkCreateFramebuffer(device, &info, 0, out) == VK_SUCCESS);
    return 1;
}

static int make_swapchain(void) {
    static u64 native_window;
    VkViSurfaceCreateInfoNN window = {VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN, 0, 0, &native_window};
    CHECK(vkCreateViSurfaceNN(instance, &window, &ALLOCATOR, &surface) == VK_SUCCESS);
    VkBool32 usable = 0;
    CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(gpu, family, surface, &usable) == VK_SUCCESS && usable);
    VkSurfaceCapabilitiesKHR facts;
    CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &facts) == VK_SUCCESS && facts.currentExtent.width == WIDTH && facts.currentExtent.height == HEIGHT);
    VkSurfaceFormatKHR formats[8];
    u32 count = 8, modes = 0, found = 0;
    CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats) == VK_SUCCESS && count >= 1);
    for (u32 i = 0; i < count; i++) found |= formats[i].format == COLOR_FORMAT;
    CHECK(found && vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &modes, 0) == VK_SUCCESS && modes == 1);
    VkSwapchainCreateInfoKHR info = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, 0, 0, surface, IMAGES, COLOR_FORMAT, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR, {WIDTH, HEIGHT}, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, 0, VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR, VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_PRESENT_MODE_FIFO_KHR, VK_TRUE, swapchain};
    VkSwapchainKHR old = swapchain;
    CHECK(vkCreateSwapchainKHR(device, &info, &ALLOCATOR, &swapchain) == VK_SUCCESS);
    vkDestroySwapchainKHR(device, old, &ALLOCATOR);
    shown_count = IMAGES + 1;
    CHECK(vkGetSwapchainImagesKHR(device, swapchain, &shown_count, shown) == VK_SUCCESS && shown_count >= 2);
    for (u32 i = 0; i < shown_count; i++)
        if (!make_view(&shown_views[i], shown[i], COLOR_FORMAT, VK_IMAGE_ASPECT_COLOR_BIT) || !make_target(&shown_targets[i], pass, &shown_views[i], 1, WIDTH, HEIGHT)) return 0;
    return 1;
}

static void free_swapchain(void) {
    vkDeviceWaitIdle(device);
    for (u32 i = 0; i < shown_count; i++) vkDestroyFramebuffer(device, shown_targets[i], 0), vkDestroyImageView(device, shown_views[i], 0);
    vkDestroySwapchainKHR(device, swapchain, 0);
    vkDestroySurfaceKHR(instance, surface, 0);
    swapchain = 0, surface = 0;
}

// Frames. Two of them are on their way at once.

static struct { VkFence done; VkSemaphore ready, drawn; VkCommandBuffer commands; } frames[2];
static VkCommandPool frame_pool;
static u64 frame_number;

static int make_frames(void) {
    VkCommandPoolCreateInfo from = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, family};
    CHECK(vkCreateCommandPool(device, &from, 0, &frame_pool) == VK_SUCCESS);
    for (u32 i = 0; i < 2; i++) {
        VkFenceCreateInfo fence = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, 0, VK_FENCE_CREATE_SIGNALED_BIT};
        VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkCommandBufferAllocateInfo which = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, frame_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        CHECK(vkCreateFence(device, &fence, 0, &frames[i].done) == VK_SUCCESS && vkCreateSemaphore(device, &semaphore, 0, &frames[i].ready) == VK_SUCCESS);
        CHECK(vkCreateSemaphore(device, &semaphore, 0, &frames[i].drawn) == VK_SUCCESS && vkAllocateCommandBuffers(device, &which, &frames[i].commands) == VK_SUCCESS);
    }
    return 1;
}

// Vulkan lets one thread at a time use a queue. The program sees to that among its own threads.
static u32 queue_taken;
static void take_queue(void) { while (swap_if(&queue_taken, 0, 1) != 0) call_sleep(20000, 0, 0, 0); }
static void leave_queue(void) { store(&queue_taken, 0); }

static u64 acquire_ticks, present_ticks;

// Draws and shows a frame. `more` adds to the picture inside the render pass, if there is one.
static int show_frame(struct push push, void (*more)(VkCommandBuffer)) {
    u32 slot = (u32)(frame_number++ % 2), n = 99;
    CHECK(vkWaitForFences(device, 1, &frames[slot].done, VK_TRUE, ~0ul) == VK_SUCCESS && vkResetFences(device, 1, &frames[slot].done) == VK_SUCCESS);
    u64 before = ticks();
    CHECK(vkAcquireNextImageKHR(device, swapchain, ~0ul, frames[slot].ready, 0, &n) == VK_SUCCESS && n < shown_count);
    acquire_ticks += ticks() - before;
    VkCommandBuffer commands = frames[slot].commands;
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, 0, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, 0};
    CHECK(vkBeginCommandBuffer(commands, &begin) == VK_SUCCESS);
    VkClearValue clear = {{{0, 0, 0, 1}}};
    VkRenderPassBeginInfo start = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, 0, pass, shown_targets[n], {{0, 0}, {WIDTH, HEIGHT}}, 1, &clear};
    vkCmdBeginRenderPass(commands, &start, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, night);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, 0);
    VkViewport view = {0, 0, WIDTH, HEIGHT, 0, 1};
    VkRect2D all = {{0, 0}, {WIDTH, HEIGHT}};
    vkCmdSetViewport(commands, 0, 1, &view), vkCmdSetScissor(commands, 0, 1, &all), vkCmdSetDepthBias(commands, 0, 0, 0);
    vkCmdPushConstants(commands, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
    draw(commands, 3, 1, 0, 0);
    if (more) more(commands);
    vkCmdEndRenderPass(commands);
    CHECK(vkEndCommandBuffer(commands) == VK_SUCCESS);
    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 1, &frames[slot].ready, &stage, 1, &commands, 1, &frames[slot].drawn};
    VkResult result = VK_NOT_READY;
    VkPresentInfoKHR present = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, 0, 1, &frames[slot].drawn, 1, &swapchain, &n, &result};
    take_queue();
    VkResult submitted = vkQueueSubmit(queue, 1, &submit, frames[slot].done);
    before = ticks();
    VkResult presented = vkQueuePresentKHR(queue, &present);
    present_ticks += ticks() - before;
    leave_queue();
    CHECK(submitted == VK_SUCCESS && presented == VK_SUCCESS && result == VK_SUCCESS);
    return 1;
}

static int prepare(void) {
    return make_instance() && make_device() && make_texture() && make_layouts() && make_pass(&pass, COLOR_FORMAT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, 0)
        && make_pipeline(&night, pass, night_code, sizeof night_code, 0) && make_swapchain() && make_frames();
}

static int finish(void) {
    CHECK(vkDeviceWaitIdle(device) == VK_SUCCESS);
    free_swapchain();
    for (u32 i = 0; i < 2; i++) vkDestroyFence(device, frames[i].done, 0), vkDestroySemaphore(device, frames[i].ready, 0), vkDestroySemaphore(device, frames[i].drawn, 0);
    vkDestroyCommandPool(device, frame_pool, 0), vkDestroyCommandPool(device, pool, 0);
    vkDestroyPipeline(device, night, &ALLOCATOR), vkDestroyRenderPass(device, pass, 0), vkDestroyPipelineLayout(device, layout, 0);
    vkDestroyDescriptorPool(device, sets, 0), vkDestroyDescriptorSetLayout(device, set_layout, 0), vkDestroySampler(device, sampler, 0);
    free_image(&texture);
    vkDestroyDevice(device, &ALLOCATOR);
    vkDestroyInstance(instance, &ALLOCATOR);
    return 1;
}
