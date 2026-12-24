# 02. Graphics and shaders

Scope: the graphics and shader part of a new Switch 1 → Android arm64/Vulkan porter written in Blood, using Peanuts Native as the reference.
CPU rewriting, packaging and general Blood feasibility are covered by other reports.

**Labels.** **[V]** = verified, by reading the code at the given line or by running something here. **[I]** = inferred. **[D]** = stated by the reference's docs or comments, not checked by us (mostly device behaviour).

**Paths.** `PN/` = `.repos/peanuts-native/` at `f96bf82a4`. `BL/` = `.repos/blood/` at `ece651d`. `GFX/` = `PN/dm/gfx/`. `VKA/` = `GFX/vk_android/`. `RYU/` = `PN/dm/third_party/ryujinx/src/Ryujinx.Graphics.Shader/`. Line numbers drift with commits. Many lines in the reference are several hundred characters long, so line counts understate its size.

## 0. Findings that change the design

1. **Cut at the NVN C API.** The reference replaces one import, `nvnBootstrapLoader`, and never runs the SDK's graphics driver. No GPU command stream is interpreted. [V]
2. **There is an existing decompiler, and it is the largest item to port.** Maxwell → SPIR-V is Ryujinx's C# translator, about 43,500 lines without Switch 2 code. An all-Blood build has to port it. [V]
3. **We can translate shaders at run time.** The reference does not, and the reason it gives is that iOS has no JIT (`GFX/tools/dmsh_build.py:3`). `nvnProgramSetShaders` receives all the code bytes needed. A Blood translator inside the app could replace most of the 5,788-line shader hunter, its roughly 48 archive readers and the second "capture" build. [V for the inputs, I for the outcome]
4. **Blood can already drive Vulkan.** A probe with no C source created a device through function pointers, emitted its own SPIR-V, drew a triangle and read back correct pixels (section 7.2). [V]
5. **Blood's `pkg/gpu` and `pkg/shader` are not the base for this.** One has no real backend, the other emits no SPIR-V. [V]
6. **Placed memory maps are the hard device requirement.** Without them the reference shows a black screen. Mali is untested, and has no BC texture path. [V in code, D for devices]
7. **Licence.** Peanuts Native is GPL-3.0-or-later, so porting its code makes our code GPL too. Ryujinx's translator is MIT apart from one Switch 2 file we do not need. Decide the project licence before anyone ports code. [V for licences, I for the consequence; not legal advice]

## 1. The graphics boundary

### 1.1 Where it is cut

`HLE_FORCE("nvnBootstrapLoader", ...)` replaces the loader (`GFX/nvn/hle_nvn.c:109`). Every NVN function a game uses comes from a by-name lookup (`hle_nvn.c:100-106`), so the whole API passes through one place. [V]

| Item | Value |
|---|---|
| Names in the NVN table | 739 (`names.txt`) |
| `NVN(...)` implementations | 425 by grep, including NVN2 (Switch 2) |
| Deliberate no-ops | 16 (`g_nops`, `hle_nvn.c:2107`) |
| Known but unimplemented | routed to a stub that logs the name in red |
| Unknown name | logged and `NULL` returned (`hle_nvn.c:104-105`) |

`dm/host/hle_nv.c` stubs the `nv::` glue. `dm/host/hle_vi.c` fakes the display, layer and window objects. [V]

### 1.2 Two layers

1. **Recorder** (`hle_nvn.c`). Each command call writes an `{op, size}` record into the *game's own* command memory. The command handle is the start of the segment.
2. **Replay** (`VKA/`). `nvnQueueSubmitCommands` (`hle_nvn.c:2080`) calls `mtl_sub_begin`, `mtl_exec` per handle, then `mtl_sub_commit`. Metal and Vulkan both implement this same `mtl_*` interface.

The opcodes are in `GFX/nvn/nvn_obj.h:109-118`. The replay switch is `VKA/vka_exec.c:2000-2061`. [V]

This split is worth copying: a hand-written record buffer can test the replay without a game.

Constraints it creates: [V]

- **Record size is visible to the game.** Games size heaps from `GetCommandMemoryUsed`.
- **Objects live in game memory.** The host struct must fit the SDK size: texture 0x80 bytes, texture view 16, sampler header 8.
- **State objects are copied by the game**, so they must be plain bitfields with no host pointers.
- **NVN booleans** only define the low 8 bits (`#define B(x)`, `hle_nvn.c:113`).
- **Guest fibers can have small stacks.** One game draws on a 72 KiB fiber (head of `VKA/vka_guest.c`), so calls that may compile pipelines move to a host stack.

### 1.3 Object mapping

| NVN object | Vulkan side |
|---|---|
| Device | one `VkDevice`, Vulkan 1.3 required (`vka_dev.c:177`, `:203`) |
| Queue | one graphics+compute queue (`vka_dev.c:206` on). Submissions serialise on one lock |
| Memory pool | `VkDeviceMemory` **mapped at the guest address**, one `VkBuffer` over it, plus its device address |
| Buffer / GPU address | offset into the pool's buffer. Guest address = CPU address |
| Texture | `VkImage` in *separate* memory, found by serial number, filled by deswizzling |
| Texture / sampler pool | set 1, update-after-bind arrays: 2^20 images, 4,096 samplers (`GFX/nvn/dmsh_abi_vk.h`) |
| Program | SPIR-V modules found by shader key |
| Command buffer | records in guest memory |
| Sync / event | timeline semaphore, plus a completion thread that writes the CPU-visible value |
| Window | FIFO swapchain |

Shader bindings: set 0 uses `stage × 64 + n`. There are no push constants in the library ABI. [V]

### 1.4 Games that do not use NVN

| API | What the reference does |
|---|---|
| Vulkan | passes the calls to the phone's driver and owns the swapchain images (`VKA/vka_guest.c`, 827 lines). Per-game profile opt-in |
| OpenGL / EGL | forwards to the phone's GLES and shares images through AHardwareBuffer (`VKA/vka_gl.c`, 608 lines) |
| GLSL source in the game | translated at build time through glslang (`GFX/tools/gl_shaders.py`) |
| Raw nvdrv ioctls (homebrew such as deko3d) | no path found. Treat as unsupported **[I]** |

Recommendation: NVN only at first. An unsupported API should stop the build with a clear message.

## 2. The shader path

### 2.1 Stages in the reference

| # | Stage | Language | Third party (licence) | Runs |
|---|---|---|---|---|
| 1 | Find shaders in game files: `GFX/tools/shader_split.py`, 5,788 lines, plus about 48 `ssr_*.py` readers | Python | lz4, zstd (BSD), ooz (GPL-3) | build |
| 2 | Decide facts the binary lacks: `dmsh_build.py`, per-game `shader_facts.tsv` | Python | none | build |
| 3 | Maxwell → SPIR-V: `GFX/tools/dmsh_xlate/Program.cs` (358 lines) on Ryujinx 1.3.2 | C#, .NET 10 | Ryujinx (MIT + one GPL file) | build |
| 4 | SPIR-V fix-ups: `vk_android_spv.py` (2,020 lines), C twin `spvn.c` (1,788) | Python, C | none | build |
| 5 | Validate: `spirv-val` for Vulkan 1.3 | C++ | SPIRV-Tools (Apache-2.0) | build |
| 6 | Pack into one `dmsh_vk.lib` (magic `MSVK`, sorted 64-byte entries, zstd) | Python | zstd | build |
| 7 | Look up by key, patch for this driver: `vka_shader.c`, `vka_spvpatch.c` (2,595 lines) | C | zstd | **runtime** |
| 8 | Create the pipeline: `vka_pso.c` (2,843 lines) | C | driver | **runtime** |

[V] "Build" can be a PC **or the phone**. For the phone, `PN/android/ondevice/build.sh` packs CPython 3.14, Capstone, lz4, the translator as a NativeAOT library, SPIRV-Tools and ooz. An all-Blood toolchain removes all of that. SPIRV-Cross is Apple-only.

### 2.2 The decompiler

It is a real one: decode → control-flow graph → SSA → optimise → structured control flow → SPIR-V. [V]

| Part of `RYU/` | Lines | Needed for Switch 1 |
|---|---:|---|
| `Decoders` | 7,886 | yes; 294 encoding rows in `InstTable.cs` |
| `Instructions` | 13,783 | 9,490; the other 4,293 are `InstEmitAmpere*` (Switch 2) |
| `Translation` | 16,291 | yes (5,103 optimisations, 3,093 transforms) |
| `StructuredIr` | 3,390 | yes |
| `IntermediateRepresentation` | 1,125 | yes |
| `CodeGen/Spirv` | 5,308 | yes |
| `CodeGen/Glsl` | 2,871 | no |
| **Switch 1 subset** | **about 43,500** | upper bound: Switch 2 branches are also mixed into shared files |

It also uses `Spv.Generator` (9,470 lines) and parts of `Ryujinx.Common`. A small Blood SPIR-V writer replaces the generator; ours needed about 10 lines for the core encoder.

**Licence.** MIT, except `Instructions/InstEmitAmpereMesh.cs`, GPL-3.0-or-later, 180 lines, Switch 2 mesh shaders only (`PN/dm/third_party/ryujinx/README.md:48`). Leave it out and keep the MIT notice. The fork also has local changes by the reference's authors, listed in that README; port from upstream Ryujinx where provenance matters. [V, recommendation I]

### 2.3 Binary format and key

| Item | Value |
|---|---|
| Control section magic | `0x98761234` |
| Control +0x700 / +0x704 | c1 start / total code-area length |
| Compute +0x748 / +0x754 | thread-group size / shared memory bytes |
| Code header | 0x30 bytes, magic `0x12345678` graphics, `0x12345679` compute |
| After it (graphics) | 0x50-byte shader program header, then instructions |
| After it (compute) | zeros and instructions from 0x100 on (`dmsh_build.py`, one game), or instructions right away; some compute shaders have no code header |
| GLSLC output magic | `0x19866891` |

The c1 constants sit in the code area between +0x700 and +0x704 (`dmsh_build.py:479`, `:527`). They hold jump tables for `BRX`; without them control flow is wrong (comment in `Program.cs`). [V]

**Key** = first 8 bytes of SHA-256(control section, code area). The control part is 0x880 bytes, or its own length at +0x20 when that is 0x760 to 0x87F (`nvn_ctl_lens` and `keys_hash`, `hle_nvn.c:1206-1233`). One game needs some bytes masked. The key is made in `nvnProgramSetShaders`, because the control section is only guaranteed valid during that call. [V]

### 2.4 Facts the Maxwell code does not carry

- texture dimension, for some queries
- storage image format
- vertex attribute and colour output integer type
- depth mode, alpha test, topology for geometry shaders

The reference guesses 2D and RGBA8, then corrects with per-game tables. Depth mode and alpha test are specialisation constants 0 and 1; attribute and output types are patched in SPIR-V at pipeline creation. [V]

At draw time all of these are known from bound state. A runtime translator can ask instead of guess, at the cost of a variant key. **[I]**

Fixed translator answers in the reference: subgroup size 64, storage buffer alignment 64, shared memory limit 32,768 bytes. Maxwell assumes 32 lanes, so ballots and shuffles work in 32-lane halves. [V]

### 2.5 A shader that was not found

- **Missing key:** logged in red (first 32 only), marked `VKA_BAD_MISSING`, draw skipped (`VKA/vka_shader.c:1287-1291`).
- **Shaders compiled by the game at run time:** the outputs are captured on a first run (`dm/host/hle_glslc.c`, `DM_GLSLC_CAPTURE`), then a second build pass translates them.
- No Maxwell translation happens at run time in any case. [V]

### 2.6 Recommendation: one translator, two callers

Write the translator as a pure Blood package: bytes and a facts record in, SPIR-V words and reflection out. Call it from:

1. **The packer**, for shaders found cheaply (raw control-section scan, BNSH).
2. **The runtime**, on a cache miss, on a worker thread, writing the result to a disk cache by key and variant.

A missing shader then costs a delay on first use, not a broken image. The product stays ahead-of-time for CPU code. Unmeasured: how long translation takes per shader on a phone, and how visible the first-use delay is. Keep a "skip draw until ready" and a "wait" mode.

## 3. Textures and memory

### 3.1 Formats

Table: `VKA/vka_tex.c:52-97`. [V]

- **ASTC** (0x79 to 0x94) maps straight to Vulkan formats. No software decoder, so the GPU must support ASTC LDR.
- **All-zero ASTC blocks** decode as the error colour, so they are replaced with a transparent block (`vka_tex.c:1546-1549`).
- **BC1 to BC7** are also used natively, with **no fallback decoder**.
- **D24S8** falls back to D32S8, and D24X8 to D32 (`vka_tex.c:141-142`).

### 3.2 Block-linear layout

A GOB is 64 bytes × 8 rows. The offset inside one is:

```
(x%64/32)*256 + (y%8/2)*64 + (x%32/16)*32 + (y%2)*16 + x%16
```

Blocks are 1 GOB wide, 2^h GOBs high and 2^d deep, in x → y → z order. CPU deswizzle is only 141 lines (`GFX/tex/nvn_deswizzle.c`). Write-back to guest memory uses the compute shader `block_linear.comp`. [V]

Sizes, mip offsets and automatic block height are in `GFX/nvn/nvn_tex.c` (319 lines), ported from deko3d (zlib). A game can override the block height through packaged-layout parameters; 4 of 16 sampled cases differed from the automatic rule (`nvn_tex.c` header comment). [V, D for the samples]

### 3.3 Aliasing

Textures are *copies* of guest memory in optimal tiling, so the replay must track who wrote last. `vka_tex.c` (5,743 lines) handles CPU rewrites found by page tracking (`GFX/nvn/nvn_dirty.c`), same memory viewed as two formats, BC data written through integer images, and evicting images whose memory was reused. [V]

This is the second-hardest part after the translator. Start with an explicit version counter per range and one owner. Add alias cases only when a test needs them.

### 3.4 Placed memory

GPU and CPU must see the same bytes at the guest address. `VKA/vka_mem.c:560-575` offers two ways: [V]

1. `VK_EXT_map_memory_placed` with `vkMapMemory2KHR`: the driver maps the pool at the guest address.
2. Export the memory as a file descriptor and `mmap` it at that address.

With neither, drawing is off. Only pools are placed. Placing the whole heap got the app killed for memory. [D]

Fallback for a new design: `VK_EXT_external_memory_host` import, or shadow buffers with explicit copies. The reference implements neither as a general path. **[I]** The shadow path is slower, but it would allow ordinary emulators and many Mali phones for simple 2D games.

### 3.5 Drivers

| Driver | State |
|---|---|
| Qualcomm system driver | main target. Many workarounds, including a branch for versions before 512.800 (`VKA/vka_auto.h`) |
| Turnip (Mesa) on Adreno | supported as a custom driver through libadrenotools (BSD-2). Own set of defaults |
| Mali | **untested**. Placed maps unknown, BC off and no decoder, 16-lane subgroups (`PN/android/README.md:215-228`) |
| Xclipse with RADV | reported working with two games. [D] |
| Android emulator (SwiftShader) | the string `map_memory_placed` is absent from the emulator's SwiftShader library here. [V] The reference's docs say it lacks the extension. [D] |
| lavapipe on this machine | the same string is present in the library. [V] Placed mapping was not exercised |

Extensions are optional and probed one by one (`vka_dev.c:226-294`). Practical floor: Vulkan 1.3, buffer device address, descriptor indexing with update-after-bind, timeline semaphores, dynamic rendering, 32 KiB shared memory, and placed or fd-aliased maps.

## 4. Synchronisation, presentation, caching

**Synchronisation.** [V]

- One timeline semaphore; each submission takes the next value (`vka_dev.c:484`, submit near `:650`).
- A completion thread waits on it, then writes events, syncs and counters into guest memory.
- GPU-side waits on events not yet signalled go through `VKA/vka_qsched.h`.
- NVN barriers are coarse. The simple form is a full memory barrier; `vka_gbar.*` narrows them for speed.
- The two guest queues are replayed in lock order, a valid order by the comment above `hle_nvn.c:2080`.

**Presentation.** [V]

- FIFO, at least 3 images (`vka_present.c:792-800`), its own present thread, `VK_GOOGLE_display_timing` when present.
- The guest renders into its own window textures; the host copies or scales into the swapchain image.
- Recreated on out-of-date, on size or rotation change, and after repeated acquire timeouts (`vka_present.c:964-969`).

**Pipeline caching.** [V]

- A `VkPipelineCache` file, a list of pipeline keys to rebuild at start, and an optional per-game seed `vk_prewarm.bin`.
- Graphics pipeline libraries split compile cost when supported (`vka_pso.c:155-268`, `:772-842`).

For a new design start with the `VkPipelineCache` file and the key list. Many state objects can be dynamic state in Vulkan 1.3, which cuts the number of pipelines. **[I]**

## 5. Size, and what is core

All `.c` and `.h` files directly in `VKA/` total **51,240 lines**. This includes generated SPIR-V headers. [V]

| Component | Lines | Class |
|---|---:|---|
| `hle_nvn.c` | 3,884 | core |
| `nvn_tex.c`, `nvn_deswizzle.c`, `nvn_dirty.c` | 319 + 141 + 500 | core |
| `nvn_thunks.S` | 16,272 | generated; not needed as such |
| `vka_tex.c` | 5,743 | core, roughly half alias and driver cases [I] |
| `vka_draw.c` | 4,425 | core |
| `vka_pso.c` | 2,843 | core; prewarm optional |
| `vka_mem.c` | 2,397 | core |
| `vka_exec.c` | 2,109 | core |
| `vka_dev.c` | 1,490 | core |
| `vka_shader.c` | 1,327 | core |
| `vka_present.c` | 1,303 | core |
| `vka_bind.c`, `vka_shlib.c` | 261 + 161 | core |
| `vka_spvpatch.c` | 2,595 | mixed: type patches core, the rest driver or per-game |
| `vka_guest.c`, `vka_gl.c` | 827 + 608 | optional APIs |
| Translator, Switch 1 subset | about 43,500 | core |
| `shader_split.py` + archive readers | 5,788 + about 48 files | mostly avoidable (2.6) |
| `vk_android_build.py`, `vk_android_spv.py` | 1,618 + 2,020 | partly folds into the translator |
| fsr3, gsr2, lsfg, dlss, framegen, crt, overlay | 14,067 + 1,852 + 1,553 + ... | **optional, skip** |
| `vka_memu*`, Ampere code | | **Switch 2, skip** |

Workaround load: about 311 `DM_VK_*` switches and about 800 symptom entries in the docs (303 rendering, 297 shaders). Only 14 of 285 game folders set a `DM_VK_*` value, so most fixes are general behaviour, not per-game hacks. [V, by grep]

So the core is about 27,000 dense C lines plus the translator. The symptom list is the useful specification of what breaks. It should be read as a test list, not ported.

## 6. Minimum subsets

### (a) A clear colour

- Bootstrap lookup, device, queue, memory pool, texture builder, window, command buffer, sync.
- About 40 to 60 NVN functions **[I]**, checked by running a test guest and reading the stub log.
- Records: `SET_RT`, `CLEAR_COLOR`, `SCISSOR`, `FENCE_SYNC`, `END`, `JUMP`.
- Vulkan: device, one image, dynamic rendering, swapchain, timeline semaphore.
- **No shaders, no placed memory, no deswizzle.**

### (b) A triangle with one translated VS and FS

Adds:

- Programs, vertex attributes and streams, draw, viewport, `BIND_STATE`, one uniform buffer.
- Pool memory visible to the GPU: placed, or copied for this milestone.
- Translator slice: control and program headers, scheduling words, single-block control flow, and about a dozen instruction groups: `ALD`, `AST`, `IPA`, `MOV`, `MOV32`, `LDC`, `FADD`, `FMUL`, `FFMA`, `RRO`, `MUFU`, `EXIT`. **[I]**
- Position transform: depth range constant, and Y flip by negative viewport height.

### (c) A simple 2D game

Adds:

- Texture and sampler pools, `TEX`/`TEXS`/`TLDS`, uploads, BC and ASTC formats, blending, index buffers, buffer-to-texture and texture-to-texture copies, dynamic uniform updates.
- Branches and loops with the full SSA and structuring passes, `KIL`, integer and compare instructions, predicates.
- CPU-write tracking, events, a shader cache, a pipeline cache, resize and pause handling.
- Not needed at first: compute, geometry, tessellation, transform feedback, sparse textures, MSAA, bindless handles. **[I]** An engine may still use compute for one effect, so log it clearly.

## 7. What can be Blood

### 7.1 Existing packages

| Package | What it is | Use here |
|---|---|---|
| `BL/pkg/gpu` | WebGPU-like service contract (68 lines) with a simulator, no real backend | Not the replay API: no aliased memory, device addresses, bindless arrays or timelines. `lease`, `ring` and `cache` are ideas to reuse |
| `BL/pkg/shader` | WGSL subset → CPU interpreter or Metal source | **No SPIR-V output.** Not reusable |
| `BL/pkg/abi` | writes C, Metal, WGSL and HLSL declarations from Blood types | Useful to check struct layouts against `vulkan_core.h`. No Vulkan bindings |
| `BL/pkg/ui/android/host` | Blood's own Android Vulkan UI | It is **C** (`vulkan_android.c`, 1,437 lines) with embedded SPIR-V. Reference only |
| `BL/pkg/jni` | JNI with zero C, through `@indirect` | Pattern to copy for Vulkan |
| `BL/std/compress/zstd`, `BL/pkg/lz4`, `std.crypto` SHA-256 | pure Blood | reuse |
| `BL/pkg/binfmt` | ELF, Mach-O, PE | reuse on the packaging side |

### 7.2 Probe: raw Vulkan and SPIR-V from Blood

Run on this machine with Blood 0.0.19 and lavapipe (LLVM software Vulkan). One Blood file, no C source. [V]

| Question | Result |
|---|---|
| Load a driver | `dlopen` + `dlsym` through `extern service` |
| Call `vkGetInstanceProcAddr` and the rest through pointers | works with `@indirect` ops, up to 10 arguments |
| Build Vulkan structs | works with raw writes through `MutPtr` |
| Emit SPIR-V from Blood | vertex and fragment modules both pass `spirv-val --target-env vulkan1.3` |
| Draw with dynamic rendering | inside the triangle `0xFF00FF00` (green), outside `0xFF0000FF` (red clear) |
| C function pointer to a Blood function | `@c_fn` + `@c_symbol` address, called back through the pointer: correct |
| Same source for `android-arm64` | builds to a bionic ELF needing only `libdl.so` and `libc.so`. **Not run on a device** |

Rules learned: [V]

- `ld_flags` rejects `-l:libvulkan.so.1`, so use `dlopen`. That is also right on Android, where the driver may be a custom one.
- `"@indirect"` must be listed in `ffi.symbols`. The call service had to be provided *inside* `provide { std.Unsafe }`, in a nested block.
- Use one `@indirect` op per C signature shape. Integer and pointer arguments can share `u64`; float arguments (`vkCmdSetDepthBias`, `vkCmdSetLineWidth`) need their own typed ops.

Not tested: [open]

- `@c_fn` entered on a **guest-created thread** or a small guest fiber stack, with guest thread-local state. NVN calls arrive exactly like that. This is the first risk to test, with the CPU host work.
- What a Blood trap does inside such a callback.
- Calls per second through `@c_fn` with many NVN functions.
- The placed-map path, a swapchain, and any real phone GPU.

### 7.3 C, C++ and other code to replace

| Dependency | Replace with |
|---|---|
| Ryujinx translator (C#, .NET) | Blood port. The large item |
| `Spv.Generator` | small Blood SPIR-V writer |
| SPIRV-Tools `spirv-val` | keep as a **test-only** tool on the PC. Add a few cheap structural checks in Blood |
| glslang | not needed. Write the few host shaders (blit, block-linear) with the Blood SPIR-V writer |
| zstd, lz4, SHA-256 | Blood std and packages |
| Python tools, Capstone | Blood |
| ooz (Oodle, GPL-3) | only for some archives. Avoid with runtime translation |
| `vulkan_core.h` | a Blood generator reading `vk.xml` (Apache-2.0 or MIT), emitting structs, constants and `@indirect` ops |
| libadrenotools (C++) | optional. Without it, the system driver only |
| Vulkan loader and driver, bionic, `ANativeWindow` | system libraries. They stay and are called by FFI |

Limit of the claim "end to end in Blood": all *source* can be Blood, but the Blood compiler itself uses Clang/LLVM and the NDK linker, and the GPU driver is the vendor's. [V]

## 8. Modules and milestones

### 8.1 Modules

| Module | Job | Depends on |
|---|---|---|
| `vk.gen` / `vk` | generated structs, constants, loader, typed calls | FFI |
| `spv` | SPIR-V writer, reader for tests, structural checks | none |
| `maxwell.decode` | headers, instruction table, control flow | none |
| `maxwell.asm` | tiny assembler, **tests only** | `decode` table |
| `maxwell.ir` | IR, SSA, optimisations, structuring | `decode` |
| `maxwell.spirv` | IR → SPIR-V and reflection | `ir`, `spv` |
| `maxwell.interp` | CPU interpreter for IR, **tests only** | `ir` |
| `nvn.layout` | object layouts, formats, block-linear maths | none |
| `nvn.api` | NVN functions, recorder | `layout` |
| `replay.mem` / `.tex` / `.draw` / `.sync` / `.present` | Vulkan replay | `vk`, `layout` |
| `shader.cache` | key, variant, disk cache, worker | `maxwell.*` |

Everything above `replay` is pure and testable on a PC with no GPU.

### 8.2 Milestones

No test here uses game data. Maxwell inputs come from our own assembler, written from instruction encodings. A possible extra source is `uam`, the open homebrew deko3d shader compiler; it was not examined here, so check its licence and output first. **[I]** Never check in game shaders or proprietary compiler output.

| # | Milestone | Test |
|---|---|---|
| G0 | Generated Vulkan binding | struct sizes and offsets equal those a C compiler reports from `vulkan_core.h`. Offscreen clear on lavapipe, exact pixel |
| G1 | SPIR-V writer | hand-built modules pass `spirv-val`; triangle readback as in 7.2 |
| G2 | Same on Android | APK clears a window and draws the G1 triangle; screenshot check on emulator and one real phone |
| G3 | Guest callback path | a synthetic guest routine calls `nvnBootstrapLoader`, then functions by pointer, on a foreign thread and a 64 KiB stack |
| G4 | NVN clear | synthetic guest records clear and scissored clear; replay; exact pixels |
| G5 | Texture layout | round trip for many sizes, formats and block heights, against a slow direct version of the formula in 3.2 plus hand-computed addresses |
| G6 | Memory visibility | CPU writes at a guest address and a compute shader reads it, and the reverse, for placed, fd-alias and copy modes |
| G7 | Decoder | assemble → decode → same fields for every table row. Random 64-bit words never trap |
| G8 | Straight-line translator | assembled VS and FS → SPIR-V → `spirv-val` → triangle. **This is subset (b)** |
| G9 | Full control flow | random small programs: IR interpreter result = lavapipe compute result, bit for bit for integers, tolerance for floats |
| G10 | Textures and 2D | synthetic sprite scene: BC and ASTC atlases we encode ourselves, blending, index buffer; image compare |
| G11 | Runtime cache | first run translates, second run hits, damaged cache file is rebuilt, missing shader never crashes |
| G12 | Sync and present | event order test, 10,000 frames, resize, pause and resume, no validation errors |
| G13 | User-owned game, local only | not in CI. Collect only stub names and missing-opcode counts |

**Oracle for G8 and G9.** Run the MIT Ryujinx translator on the same synthetic binaries on a PC, and compare rendered results, not SPIR-V text. It stays outside the shipped build.

### 8.3 Order of risk

1. Guest-thread callbacks into Blood (G3) and placed memory on a real phone (G6). Either can change the architecture, so test them first.
2. The translator (G7 to G9). Large, but pure, and easy to split between agents by instruction group.
3. Texture aliasing (after G10). It grows with each game.
4. Driver workarounds. Add only with a test that shows the failure.

This report gives no time estimates. Translation speed, phone performance and the callback path have not been measured.

## 9. Open questions

- What licence will the project use? This decides whether code or only facts may be taken from Peanuts Native.
- Is Adreno-only acceptable for the first release? If not, plan the copy fallback (3.4) and a BC decoder now.
- Is first-use shader delay acceptable, given the "ahead-of-time" goal?
- Does the control-section layout hold for every SDK version we want? The reference saw one constant-bank layout across SDK 6 to 21. [D]

## Appendix: the Blood probe

`package.blood` lists `ffi: Ffi { symbols: ["calloc", "dlopen", "dlsym", "bogo_nvn_probe", "@indirect"] }`. Run with `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json`.

```blood
namespace vk

extern service C {
    fn calloc(n: u64, size: u64) -> u64 = "calloc";
    fn dlopen(name: std.ffi.CStr, flags: i32) -> u64 = "dlopen";
    fn dlsym(lib: u64, name: std.ffi.CStr) -> u64 = "dlsym";
    @c_symbol("bogo_nvn_probe")
    fn probe_addr() -> std.ffi.CFn<fn(u64, u64) -> u64>;
}

extern service Call {
    @indirect fn sym(fp: u64, inst: u64, name: std.ffi.CStr) -> u64;
    @indirect fn r2(fp: u64, a: u64, b: u64) -> u64;
    @indirect fn i2(fp: u64, a: u64, b: u64) -> i32;
    @indirect fn i3(fp: u64, a: u64, b: u64, c: u64) -> i32;
    @indirect fn i4(fp: u64, a: u64, b: u64, c: u64, d: u64) -> i32;
    @indirect fn i5(fp: u64, a: u64, b: u64, c: u64, d: u64, e: u64) -> i32;
    @indirect fn i6(fp: u64, a: u64, b: u64, c: u64, d: u64, e: u64, f: u64) -> i32;
    @indirect fn v1(fp: u64, a: u64);
    @indirect fn v2(fp: u64, a: u64, b: u64);
    @indirect fn v3(fp: u64, a: u64, b: u64, c: u64);
    @indirect fn v4(fp: u64, a: u64, b: u64, c: u64, d: u64);
    @indirect fn v5(fp: u64, a: u64, b: u64, c: u64, d: u64, e: u64);
    @indirect fn v6(fp: u64, a: u64, b: u64, c: u64, d: u64, e: u64, f: u64);
    @indirect fn v10(fp: u64, a: u64, b: u64, c: u64, d: u64, e: u64, f: u64, g: u64, h: u64, i: u64, j: u64);
}

/// Stands for an NVN entry point the guest would call through a pointer.
@c_fn("bogo_nvn_probe")
fn nvn_probe(a: u64, b: u64) -> u64 { a * 1000 + b }

fn p32(at: u64, v: u32) needs { std.Unsafe } { std.ffi.MutPtr.from_raw<u32>(at).write(v) }
fn p64(at: u64, v: u64) needs { std.Unsafe } { std.ffi.MutPtr.from_raw<u64>(at).write(v) }
fn g32(at: u64) -> u32 needs { std.Unsafe } { std.ffi.Ptr.from_raw<u32>(at).read() }
fn g64(at: u64) -> u64 needs { std.Unsafe } { std.ffi.Ptr.from_raw<u64>(at).read() }

/// A zeroed C struct with its sType.
fn st(size: u64, stype: u32) -> u64 needs { std.Unsafe, C } {
    let p = C.calloc(1, size);
    p32(p, stype);
    p
}

struct VkFail { at: str, code: i32 }
fn ok(r: i32, at: str) fails { VkFail } { if r != 0 { fail VkFail { at: at.clone(), code: r } } }

fn op(mut w: Vec<u32>, code: u32, args: [u32]) {
    w.push((((args.len().to_u32()) + 1) << 16) | code);
    for a in args { w.push(a) }
}

fn head(bound: u32) -> Vec<u32> {
    let w: Vec<u32> = [];
    w.push(0x07230203); w.push(0x00010300); w.push(0); w.push(bound); w.push(0);
    op(mut w, 17, [1]);
    op(mut w, 14, [0, 1]);
    w
}

const MAIN0: u32 = 0x6e69616d

pub fn vs_words() -> Vec<u32> {
    let w = head(32);
    op(mut w, 15, [0, 1, MAIN0, 0, 2, 3]);
    op(mut w, 71, [2, 11, 42]);
    op(mut w, 71, [3, 11, 0]);
    op(mut w, 19, [4]);
    op(mut w, 33, [5, 4]);
    op(mut w, 21, [6, 32, 0]);
    op(mut w, 22, [7, 32]);
    op(mut w, 23, [8, 7, 4]);
    op(mut w, 32, [9, 1, 6]);
    op(mut w, 32, [10, 3, 8]);
    op(mut w, 59, [9, 2, 1]);
    op(mut w, 59, [10, 3, 3]);
    op(mut w, 43, [6, 11, 1]);
    op(mut w, 43, [7, 12, 0x3f800000]);
    op(mut w, 43, [7, 13, 0x40000000]);
    op(mut w, 43, [7, 14, 0]);
    op(mut w, 54, [4, 1, 0, 5]);
    op(mut w, 248, [15]);
    op(mut w, 61, [6, 16, 2]);
    op(mut w, 199, [6, 17, 16, 11]);
    op(mut w, 194, [6, 18, 16, 11]);
    op(mut w, 112, [7, 19, 17]);
    op(mut w, 112, [7, 20, 18]);
    op(mut w, 133, [7, 21, 19, 13]);
    op(mut w, 133, [7, 22, 20, 13]);
    op(mut w, 131, [7, 23, 21, 12]);
    op(mut w, 131, [7, 24, 22, 12]);
    op(mut w, 80, [8, 25, 23, 24, 14, 12]);
    op(mut w, 62, [3, 25]);
    op(mut w, 253, []);
    op(mut w, 56, []);
    w
}

pub fn fs_words() -> Vec<u32> {
    let w = head(16);
    op(mut w, 15, [4, 1, MAIN0, 0, 2]);
    op(mut w, 16, [1, 7]);
    op(mut w, 71, [2, 30, 0]);
    op(mut w, 19, [4]);
    op(mut w, 33, [5, 4]);
    op(mut w, 22, [6, 32]);
    op(mut w, 23, [7, 6, 4]);
    op(mut w, 32, [8, 3, 7]);
    op(mut w, 59, [8, 2, 3]);
    op(mut w, 43, [6, 9, 0]);
    op(mut w, 43, [6, 10, 0x3f800000]);
    op(mut w, 44, [7, 11, 9, 10, 9, 10]);
    op(mut w, 54, [4, 1, 0, 5]);
    op(mut w, 248, [12]);
    op(mut w, 62, [2, 11]);
    op(mut w, 253, []);
    op(mut w, 56, []);
    w
}

fn module(dev: u64, fp: u64, w: Vec<u32>) -> u64 needs { std.Unsafe, C, Call } fails { VkFail } {
    let code = C.calloc(w.len(), 4);
    for i in 0..w.len() { p32(code + i * 4, w[i]) }
    let ci = st(40, 16); p64(ci + 24, w.len() * 4); p64(ci + 32, code);
    let out = C.calloc(1, 8);
    ok(Call.i4(fp, dev, ci, 0, out), "vkCreateShaderModule")?
    g64(out)
}

fn mem_type(props: u64, bits: u32, want: u32) -> u32 needs { std.Unsafe } {
    for i in 0..g32(props).to_u64() {
        if (bits >> (i.to_u32())) & 1 == 1 && g32(props + 4 + i * 8) & want == want { return i.to_u32() }
    }
    0
}

fn barrier(f: u64, cb: u64, img: u64, old: u32, new: u32, src: u32, dst: u32) needs { std.Unsafe, C, Call } {
    let b = st(72, 45);
    p32(b + 16, src); p32(b + 20, dst); p32(b + 24, old); p32(b + 28, new);
    p32(b + 32, 0xffffffff); p32(b + 36, 0xffffffff); p64(b + 40, img);
    p32(b + 48, 1); p32(b + 56, 1); p32(b + 64, 1);
    Call.v10(f, cb, 0x10000, 0x10000, 0, 0, 0, 0, 0, 1, b)
}

struct Px { inside: u32, outside: u32, api: u32, name0: u32 }

fn draw() -> Px needs { std.Unsafe, C, Call } fails { VkFail } {
    let lib = C.dlopen(c"libvulkan.so.1", 2);
    let gipa = C.dlsym(if lib != 0 { lib } else { C.dlopen(c"libvulkan.so", 2) }, c"vkGetInstanceProcAddr");
    let out = C.calloc(8, 8);
    let app = st(48, 0); p32(app + 44, 0x00403000);
    let ici = st(64, 1); p64(ici + 24, app);
    ok(Call.i3(Call.sym(gipa, 0, c"vkCreateInstance"), ici, 0, out), "vkCreateInstance")?
    let inst = g64(out);
    let n = C.calloc(1, 8); p32(n, 1);
    let r = Call.i3(Call.sym(gipa, inst, c"vkEnumeratePhysicalDevices"), inst, n, out);
    if r != 0 && r != 5 { ok(r, "vkEnumeratePhysicalDevices")? }
    let pd = g64(out);
    let props = C.calloc(1, 1024);
    Call.v2(Call.sym(gipa, inst, c"vkGetPhysicalDeviceProperties"), pd, props);
    let mp = C.calloc(1, 1024);
    Call.v2(Call.sym(gipa, inst, c"vkGetPhysicalDeviceMemoryProperties"), pd, mp);
    let prio = C.calloc(1, 4); p32(prio, 0x3f800000);
    let q = st(40, 2); p32(q + 24, 1); p64(q + 32, prio);
    let f13 = st(80, 53); p32(f13 + 64, 1);
    let dci = st(72, 3); p64(dci + 8, f13); p32(dci + 20, 1); p64(dci + 24, q);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreateDevice"), pd, dci, 0, out), "vkCreateDevice")?
    let dev = g64(out);
    Call.v4(Call.sym(gipa, inst, c"vkGetDeviceQueue"), dev, 0, 0, out);
    let queue = g64(out);

    let im = st(88, 14);
    p32(im + 20, 1); p32(im + 24, 37); p32(im + 28, 64); p32(im + 32, 64); p32(im + 36, 1);
    p32(im + 40, 1); p32(im + 44, 1); p32(im + 48, 1); p32(im + 56, 0x11);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreateImage"), dev, im, 0, out), "vkCreateImage")?
    let img = g64(out);
    let rq = C.calloc(1, 24);
    let alloc_fp = Call.sym(gipa, inst, c"vkAllocateMemory");
    Call.v3(Call.sym(gipa, inst, c"vkGetImageMemoryRequirements"), dev, img, rq);
    let ma = st(32, 5); p64(ma + 16, g64(rq)); p32(ma + 24, mem_type(mp, g32(rq + 16), 1));
    ok(Call.i4(alloc_fp, dev, ma, 0, out), "vkAllocateMemory image")?
    ok(Call.i4(Call.sym(gipa, inst, c"vkBindImageMemory"), dev, img, g64(out), 0), "vkBindImageMemory")?
    let iv = st(80, 15); p64(iv + 24, img); p32(iv + 32, 1); p32(iv + 36, 37);
    p32(iv + 56, 1); p32(iv + 64, 1); p32(iv + 72, 1);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreateImageView"), dev, iv, 0, out), "vkCreateImageView")?
    let view_ = g64(out);

    let bc = st(56, 12); p64(bc + 24, 16384); p32(bc + 32, 2);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreateBuffer"), dev, bc, 0, out), "vkCreateBuffer")?
    let buf_ = g64(out);
    Call.v3(Call.sym(gipa, inst, c"vkGetBufferMemoryRequirements"), dev, buf_, rq);
    let mb = st(32, 5); p64(mb + 16, g64(rq)); p32(mb + 24, mem_type(mp, g32(rq + 16), 6));
    ok(Call.i4(alloc_fp, dev, mb, 0, out), "vkAllocateMemory buffer")?
    let bmem = g64(out);
    ok(Call.i4(Call.sym(gipa, inst, c"vkBindBufferMemory"), dev, buf_, bmem, 0), "vkBindBufferMemory")?
    ok(Call.i6(Call.sym(gipa, inst, c"vkMapMemory"), dev, bmem, 0, 16384, 0, out), "vkMapMemory")?
    let map = g64(out);

    let smf = Call.sym(gipa, inst, c"vkCreateShaderModule");
    let vs = module(dev, smf, vs_words())?
    let fs = module(dev, smf, fs_words())?
    let name = C.calloc(1, 8); p32(name, MAIN0);
    let stages = C.calloc(2, 48);
    p32(stages, 18); p32(stages + 20, 1); p64(stages + 24, vs); p64(stages + 32, name);
    p32(stages + 48, 18); p32(stages + 68, 16); p64(stages + 72, fs); p64(stages + 80, name);
    let lci = st(48, 30);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreatePipelineLayout"), dev, lci, 0, out), "vkCreatePipelineLayout")?
    let layout = g64(out);
    let vi = st(48, 19);
    let ia = st(32, 20); p32(ia + 20, 3);
    let vp = C.calloc(1, 24); p32(vp + 8, 0x42800000); p32(vp + 12, 0x42800000); p32(vp + 20, 0x3f800000);
    let sc = C.calloc(1, 16); p32(sc + 8, 64); p32(sc + 12, 64);
    let vps = st(48, 22); p32(vps + 20, 1); p64(vps + 24, vp); p32(vps + 32, 1); p64(vps + 40, sc);
    let rs = st(64, 23); p32(rs + 56, 0x3f800000);
    let ms = st(48, 24); p32(ms + 20, 1);
    let att = C.calloc(1, 32); p32(att + 28, 15);
    let cbs = st(56, 26); p32(cbs + 28, 1); p64(cbs + 32, att);
    let fmt = C.calloc(1, 4); p32(fmt, 37);
    let prc = st(40, 1000044002); p32(prc + 20, 1); p64(prc + 24, fmt);
    let gp = st(144, 28); p64(gp + 8, prc); p32(gp + 20, 2); p64(gp + 24, stages); p64(gp + 32, vi); p64(gp + 40, ia);
    p64(gp + 56, vps); p64(gp + 64, rs); p64(gp + 72, ms); p64(gp + 88, cbs); p64(gp + 104, layout);
    ok(Call.i6(Call.sym(gipa, inst, c"vkCreateGraphicsPipelines"), dev, 0, 1, gp, 0, out), "vkCreateGraphicsPipelines")?
    let pipe = g64(out);

    let cpi = st(24, 39);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreateCommandPool"), dev, cpi, 0, out), "vkCreateCommandPool")?
    let ca = st(32, 40); p64(ca + 16, g64(out)); p32(ca + 28, 1);
    let pcb = C.calloc(1, 8);
    ok(Call.i3(Call.sym(gipa, inst, c"vkAllocateCommandBuffers"), dev, ca, pcb), "vkAllocateCommandBuffers")?
    let cb = g64(pcb);
    let bi = st(32, 42);
    ok(Call.i2(Call.sym(gipa, inst, c"vkBeginCommandBuffer"), cb, bi), "vkBeginCommandBuffer")?
    let bar = Call.sym(gipa, inst, c"vkCmdPipelineBarrier");
    barrier(bar, cb, img, 0, 2, 0, 0x100);
    let ra = st(72, 1000044001); p64(ra + 16, view_); p32(ra + 24, 2); p32(ra + 44, 1);
    p32(ra + 52, 0x3f800000); p32(ra + 64, 0x3f800000);
    let ri = st(72, 1000044000); p32(ri + 28, 64); p32(ri + 32, 64); p32(ri + 36, 1); p32(ri + 44, 1); p64(ri + 48, ra);
    Call.v2(Call.sym(gipa, inst, c"vkCmdBeginRendering"), cb, ri);
    Call.v3(Call.sym(gipa, inst, c"vkCmdBindPipeline"), cb, 0, pipe);
    Call.v5(Call.sym(gipa, inst, c"vkCmdDraw"), cb, 3, 1, 0, 0);
    Call.v1(Call.sym(gipa, inst, c"vkCmdEndRendering"), cb);
    barrier(bar, cb, img, 2, 6, 0x100, 0x800);
    let cp = C.calloc(1, 56); p32(cp + 16, 1); p32(cp + 28, 1); p32(cp + 44, 64); p32(cp + 48, 64); p32(cp + 52, 1);
    Call.v6(Call.sym(gipa, inst, c"vkCmdCopyImageToBuffer"), cb, img, 6, buf_, 1, cp);
    ok(Call.i2(Call.sym(gipa, inst, c"vkEndCommandBuffer"), cb, 0), "vkEndCommandBuffer")?
    let fci = st(24, 8);
    let pf = C.calloc(1, 8);
    ok(Call.i4(Call.sym(gipa, inst, c"vkCreateFence"), dev, fci, 0, pf), "vkCreateFence")?
    let si = st(72, 4); p32(si + 40, 1); p64(si + 48, pcb);
    ok(Call.i4(Call.sym(gipa, inst, c"vkQueueSubmit"), queue, 1, si, g64(pf)), "vkQueueSubmit")?
    ok(Call.i5(Call.sym(gipa, inst, c"vkWaitForFences"), dev, 1, pf, 1, 5000000000), "vkWaitForFences")?
    Px { inside: g32(map + (8 * 64 + 8) * 4), outside: g32(map + (60 * 64 + 60) * 4), api: g32(props), name0: g32(props + 20) }
}

fn dump(tag: str, w: Vec<u32>) needs { std.sys.Stdio } fails { std.sys.IoError } {
    std.sys.Stdio.write_out(tag)?
    for x in w { std.sys.Stdio.write_out(" $x")? }
    std.sys.Stdio.write_out("\n")?
}

pub fn main() needs { std.sys.Stdio } fails { std.sys.IoError } {
    dump("vs", vs_words())?
    dump("fs", fs_words())?
    provide { std.Unsafe } { provide { C, Call } {
        let fp = C.probe_addr().raw();
        let back = Call.r2(fp, 7, 39);
        std.sys.Stdio.write_out("callback $back\n")?
        try { 
            let p = draw()?
            std.sys.Stdio.write_out("inside ${p.inside} outside ${p.outside} api ${p.api} name ${p.name0}\n")?
        } catch { VkFail { at, code } => { std.sys.Stdio.write_out("FAIL $at $code\n")? }, _ => ? }
    } }
}
```
