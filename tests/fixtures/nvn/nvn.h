// The part of NVN that this fixture uses, written for it. Every function but the first is found by name.
#pragma once
#include "calls.h"

// Objects have the sizes that the SDK's programs reserve for them.
#define OBJECT(name, size) typedef struct { u64 bytes[(size) / 8]; } name
OBJECT(device, 0x3000);
OBJECT(pool, 0x100);
OBJECT(texture, 0x80);
OBJECT(texture_view, 0x28);
OBJECT(sampler, 0x30);
OBJECT(table, 0x20);
OBJECT(program, 112);
OBJECT(commands, 0xA0);
OBJECT(queue, 0x2000);
OBJECT(sync, 0x40);
OBJECT(window, 384);
OBJECT(builder, 0x80);
OBJECT(depth_state, 8);
OBJECT(stream_state, 8);
typedef u32 small_state;

struct shader_data { const void *code, *control; };
struct region { u32 x, y, layer, width, height, depth; };

enum { ORIGIN_LOWER_LEFT, ORIGIN_UPPER_LEFT };
enum { POOL_CPU_UNCACHED = 2, POOL_GPU_CACHED = 0x20 };
enum { R8 = 1, RG32F = 0x16, RGB32F = 0x22, RGBA8 = 0x25, D32F = 0x34, R11G11B10F = 0x3F };
enum { TARGET_3D = 2, TARGET_2D_ARRAY = 4 };
enum { VERTEX, FRAGMENT };
enum { TRIANGLES = 4 };
enum { INDEX_SHORT = 1 };
enum { NEAREST, LINEAR };
enum { REPEAT = 1, CLAMP_TO_EDGE = 7 };
enum { FACE_BACK = 2 };
enum { OUT_OF_COMMAND_MEMORY, OUT_OF_CONTROL_MEMORY };
enum { ALREADY_SIGNALED, CONDITION_SATISFIED };

void *nvnBootstrapLoader(const char *name);

typedef void memory_callback(commands *, int event, u64 at_least, void *data);

#define NVN_FUNCTIONS(F)                                                                           \
    F(void *, DeviceGetProcAddress, const device *, const char *)                                  \
    F(void, DeviceBuilderSetDefaults, builder *)                                                   \
    F(void, DeviceBuilderSetFlags, builder *, int)                                                 \
    F(u8, DeviceInitialize, device *, const builder *)                                             \
    F(void, DeviceFinalize, device *)                                                              \
    F(void, DeviceGetInteger, const device *, int, int *)                                          \
    F(u64, DeviceGetTextureHandle, const device *, int, int)                                       \
    F(void, DeviceSetWindowOriginMode, device *, int)                                              \
    F(void, MemoryPoolBuilderSetDefaults, builder *)                                               \
    F(void, MemoryPoolBuilderSetDevice, builder *, device *)                                       \
    F(void, MemoryPoolBuilderSetStorage, builder *, void *, u64)                                   \
    F(void, MemoryPoolBuilderSetFlags, builder *, int)                                             \
    F(u8, MemoryPoolInitialize, pool *, const builder *)                                           \
    F(void, MemoryPoolFinalize, pool *)                                                            \
    F(void *, MemoryPoolMap, const pool *)                                                         \
    F(u64, MemoryPoolGetBufferAddress, const pool *)                                               \
    F(void, TextureBuilderSetDevice, builder *, device *)                                          \
    F(void, TextureBuilderSetDefaults, builder *)                                                  \
    F(void, TextureBuilderSetSize2D, builder *, int, int)                                          \
    F(void, TextureBuilderSetSize3D, builder *, int, int, int)                                     \
    F(void, TextureBuilderSetTarget, builder *, int)                                               \
    F(void, TextureBuilderSetFormat, builder *, int)                                               \
    F(void, TextureBuilderSetStorage, builder *, pool *, u64)                                      \
    F(u64, TextureBuilderGetStorageSize, const builder *)                                          \
    F(u64, TextureBuilderGetStorageAlignment, const builder *)                                     \
    F(u8, TextureInitialize, texture *, const builder *)                                           \
    F(void, TextureWriteTexels, const texture *, const void *, const struct region *, const void *) \
    F(void, TextureViewSetDefaults, texture_view *)                                                \
    F(void, TextureViewSetLayers, texture_view *, int, int)                                        \
    F(void, SamplerBuilderSetDevice, builder *, device *)                                          \
    F(void, SamplerBuilderSetDefaults, builder *)                                                  \
    F(void, SamplerBuilderSetMinMagFilter, builder *, int, int)                                    \
    F(void, SamplerBuilderSetWrapMode, builder *, int, int, int)                                   \
    F(void, SamplerBuilderSetMaxAnisotropy, builder *, float)                                      \
    F(u8, SamplerInitialize, sampler *, const builder *)                                           \
    F(u8, TexturePoolInitialize, table *, const pool *, u64, int)                                  \
    F(void, TexturePoolRegisterTexture, const table *, int, const texture *, const void *)         \
    F(u8, SamplerPoolInitialize, table *, const pool *, u64, int)                                  \
    F(void, SamplerPoolRegisterSampler, const table *, int, const sampler *)                       \
    F(u8, ProgramInitialize, program *, device *)                                                  \
    F(u8, ProgramSetShaders, program *, int, const struct shader_data *)                           \
    F(void, PolygonStateSetDefaults, small_state *)                                                \
    F(void, PolygonStateSetCullFace, small_state *, int)                                           \
    F(void, DepthStencilStateSetDefaults, depth_state *)                                           \
    F(void, DepthStencilStateSetDepthTestEnable, depth_state *, u8)                                \
    F(void, ChannelMaskStateSetDefaults, small_state *)                                            \
    F(void, ChannelMaskStateSetChannelMask, small_state *, int, u8, u8, u8, u8)                    \
    F(void, VertexAttribStateSetDefaults, small_state *)                                           \
    F(void, VertexAttribStateSetFormat, small_state *, int, s64)                                   \
    F(void, VertexAttribStateSetStreamIndex, small_state *, int)                                   \
    F(void, VertexStreamStateSetDefaults, stream_state *)                                          \
    F(void, VertexStreamStateSetStride, stream_state *, s64)                                       \
    F(u8, CommandBufferInitialize, commands *, device *)                                           \
    F(void, CommandBufferFinalize, commands *)                                                     \
    F(void, CommandBufferSetMemoryCallback, commands *, memory_callback *)                         \
    F(void, CommandBufferSetMemoryCallbackData, commands *, void *)                                \
    F(void, CommandBufferAddCommandMemory, commands *, const pool *, u64, u64)                     \
    F(void, CommandBufferAddControlMemory, commands *, void *, u64)                                \
    F(void, CommandBufferBeginRecording, commands *)                                               \
    F(u64, CommandBufferEndRecording, commands *)                                                  \
    F(void, CommandBufferBindPolygonState, commands *, const small_state *)                        \
    F(void, CommandBufferBindDepthStencilState, commands *, const depth_state *)                   \
    F(void, CommandBufferBindChannelMaskState, commands *, const small_state *)                    \
    F(void, CommandBufferBindVertexAttribState, commands *, int, const small_state *)              \
    F(void, CommandBufferBindVertexStreamState, commands *, int, const stream_state *)             \
    F(void, CommandBufferBindProgram, commands *, const program *, int)                            \
    F(void, CommandBufferBindVertexBuffer, commands *, int, u64, u64)                              \
    F(void, CommandBufferBindUniformBuffer, commands *, int, int, u64, u64)                        \
    F(void, CommandBufferBindTexture, commands *, int, int, u64)                                   \
    F(void, CommandBufferSetTexturePool, commands *, const table *)                                \
    F(void, CommandBufferSetSamplerPool, commands *, const table *)                                \
    F(void, CommandBufferSetRenderTargets, commands *, int, const texture *const *, const void *const *, const texture *, const void *) \
    F(void, CommandBufferSetViewport, commands *, int, int, int, int)                              \
    F(void, CommandBufferSetScissor, commands *, int, int, int, int)                               \
    F(void, CommandBufferClearColor, commands *, int, const float *, int)                          \
    F(void, CommandBufferClearDepthStencil, commands *, float, u8, int, int)                       \
    F(void, CommandBufferDrawElements, commands *, int, int, int, u64)                             \
    F(void, CommandBufferCopyBufferToTexture, commands *, u64, const texture *, const void *, const struct region *, int) \
    F(void, CommandBufferCopyTextureToBuffer, commands *, const texture *, const void *, const struct region *, u64, int) \
    F(void, QueueBuilderSetDevice, builder *, device *)                                            \
    F(void, QueueBuilderSetDefaults, builder *)                                                    \
    F(u8, QueueInitialize, queue *, const builder *)                                               \
    F(void, QueueSubmitCommands, queue *, int, const u64 *)                                        \
    F(void, QueueFinish, queue *)                                                                  \
    F(void, QueueFenceSync, queue *, sync *, int, int)                                             \
    F(void, QueuePresentTexture, queue *, window *, int)                                           \
    F(u8, SyncInitialize, sync *, device *)                                                        \
    F(int, SyncWait, const sync *, u64)                                                            \
    F(void, WindowBuilderSetDevice, builder *, device *)                                           \
    F(void, WindowBuilderSetDefaults, builder *)                                                   \
    F(void, WindowBuilderSetTextures, builder *, int, texture *const *)                            \
    F(u8, WindowInitialize, window *, const builder *)                                             \
    F(void, WindowFinalize, window *)                                                              \
    F(int, WindowAcquireTexture, window *, sync *, int *)

#define DECLARE(result, name, ...) static result (*nvn##name)(__VA_ARGS__);
NVN_FUNCTIONS(DECLARE)

// Answers the name of a function that isn't there, or 0.
static const char *nvn_load(device *d) {
    nvnDeviceGetProcAddress = (void *(*)(const device *, const char *))nvnBootstrapLoader("nvnDeviceGetProcAddress");
    if (!nvnDeviceGetProcAddress) return "nvnDeviceGetProcAddress";
#define LOAD(result, name, ...)                                                                    \
    if (!(nvn##name = (result (*)(__VA_ARGS__))nvnDeviceGetProcAddress(d, "nvn" #name))) return "nvn" #name;
    NVN_FUNCTIONS(LOAD)
    return 0;
}
