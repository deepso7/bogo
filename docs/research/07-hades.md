# Hades: what it needs, and how we'll meet it

Written 2026-12-23, without a copy of the game. On 2026-12-24 its owner's copy of the base version, build 34817, was read and compared; see [What the base version changes](#what-the-base-version-changes). The other facts about the game come from nxnative (MIT, commit `90b7cef`): its notes on build 1.0.38233, a recorded list of the calls the game made in a 60-second run (`dm/games/0100535012974000/usage.tsv`), and its host code.

**[N]** is measured or stated by nxnative. **[M]** is measured here. **[S]** is read in another source, linked at the end. **[G]** is a guess until we see the real import list.

## Verdict

- **Most of the work is one layer: about 100 Vulkan functions, 72 of which the run used.** [N] Android's Vulkan can answer nearly all of them directly.
- **Our kernel answers all 19 system calls the run made.** [N, M]
- **71 other functions were answered by nxnative's host in that run.** [N] `systems/switch/sdk` now answers all but one, which nxnative only watches, and about 110 neighbours that a slightly different build may call. A test program calls most of the ones from the run. No game has.
- **The target device reads the game's textures itself.** Its driver samples, filters and copies to all of BC1 to BC7, so no converter is needed. [M]
- **The import list is known now:** 608 functions, and every one that isn't optional has an answer. Whether 1080p at 60 frames per second holds isn't.

`bogo inspect` prints the list: every import by library, and which ones we answer.

## What the base version changes

Read from build 34817 with a disassembler, not seen running. [M]

| Subject | What we assumed | What this build does | What we did |
|---|---|---|---|
| The online library | `ro::RegisterModuleInfo`, which may be refused | `ro::GetBufferSize` and `LoadModule` at the start, and it **stops itself if either fails** | See below |
| The date | `localtime` | `time::ToCalendarTime`, and it doesn't look whether that worked | Real answer |
| Microphones | Not known | FMOD lists them: `audio::ListAudioIns` | There are none |
| The system's windows | Not known | Can ask for the keyboard, a web page, a controller and an online account | Each hears that the window can't open, except that the controller is always there |
| Looking up addresses, SSL, proxies | Only `socket` and `nifm` | Also `nsd`, `ssl` and `GetAddrInfo` | There is no network |
| Memory | `SetHeapSize` once | Asks how much there is and takes all of it, in 2 MB steps | Nothing to do |
| Vulkan | About 100 functions | Exactly 100 | All were there |
| Videos | The decoder seems to be inside `main` | Nothing it imports decodes video | Nothing to do |

**The online library**, Epic Online Services, is a file of the game's own, 15 MB. All 35 `EOS_*` functions that nobody else has are in it.

| | Load it | Answer for it |
|---|---|---|
| Work | Rewrite 11 MB of code on the device or in the pack, link modules at run time, then real sockets and SSL below it | 35 fixed answers |
| What the game sees | No network, after the library has tried | The library's start fails with "no connection" |
| Risk | All of the library's threads and system calls | A game that waits for an answer to a request it could never send |

**Choice: answer for it.** Both ways end offline. The game has a branch for a library that doesn't start: it notes that and leaves its online state at "off", and every other `EOS_*` call is behind that state or behind a login. Nobody is ever logged in, and saves stay local. `systems/switch/sdk/online.blood` has it; any other library is still refused.

**Changes our mind:** a game that needs a library of its own for more than being online. Then `bogo pack` could rewrite every NRO it finds, and `nn::ro` would load those.

## The target

AYANEO KONKR Pocket FIT with the **Snapdragon G3 Gen 3**, confirmed by its owner. 1920x1080, 144 Hz, built-in controls. The middle column is what `tests/device.sh` found on it. [M]

| | The target | The other version, Snapdragon 8 Elite, for comparison |
|---|---|---|
| Cores | 1 at 3.3 GHz, 3 at 3.1, 2 at 3.0, and 2 small ones at 2.3 | 2 + 6, all large |
| Android | 14, 4 KB pages, 11 GB of memory | 16 |
| GPU | "Adreno (TM) 750" by its own name, driver 512.762.24 of July 2024 | Adreno 830 |
| Vulkan | 1.3.128, 131 extensions | 1.3.284 [S] |
| BC textures | **All of BC1 to BC7** | Pass, on a report from this very device [S] |
| `robustBufferAccess2`, `synchronization2`, `dynamicRendering`, geometry shaders | Yes on the Adreno 750 [S] | Yes [S] |

The panel is built upright, 1080 by 1920, and Android runs the display at 60 Hz unless asked. [M]

| Measured on it [M] | |
|---|---|
| A call to the host | 45 ns on a fast core, 245 on a small one |
| A system call that takes a lock | 128 ns, 515 on a small one |
| Copying a 1080p picture to the window | 0.20 ms; 720p enlarged 0.13 ms |
| An empty submission and its fence | 0.14 to 0.19 ms |
| Ten programs of the demo | 5 ms to compile, 1 ms from the cache |

**How much room there is.** Our `scene3d` demo at 1080p and 60 frames per second keeps the GPU 38% busy at 231 MHz, the lowest of its 14 speeds; the highest is 1050. [M] That is about 6 ms a frame there, and would be about 1.4 ms at full speed if it scaled evenly. The 15.2 ms a frame that `tests/device.sh` prints is the display's pace, not a cost: the test shows its frames, so 30 of them take 27 refreshes. Hades is heavier, but the GPU has most of its speed left.

**Heat.** After some minutes of the demo Android reports status 3, "severe". [M] The device has a single threshold, 46.5 °C at its skin sensor, so its status jumps from 0 to 3. Nothing was slowed down: the processors were at 50 to 54 °C, with a threshold of 95, and no cooling was active. The device had its processors on the `performance` governor, which holds all eight at their highest speed while 91% of their time was idle, and it was charging. We used 0.35 of one processor, 0.27 of it the drawing thread, and none of our threads spins.

Every stock Adreno 750 driver with a report, and the Pocket FIT Elite's own, **fails one check: copying from a buffer with a very wide row length** (`copy_wide_row_length`). [S] So does this one: at 16 bytes a pixel, rows of 131,072 pixels (2 MB) came out wrong and rows of 65,536 (1 MB) right. [M] An image is at most 16,384 pixels wide, so a row that long is mostly padding, and a game has little reason to ask for one. Hades makes 8,614 copies in the run, with row lengths we don't know. **Choice: don't split them.** The layer logs the first copy with rows of 2 MB or more, and we act if a game ever makes that line appear. `tests/device.sh` now looks for the shortest row that fails; that has not run on the device yet, nor has anything of `systems/switch/sdk`.

## What the game needs

### Modules and memory

| Need | Source | State |
|---|---|---|
| Load `main` and `sdk`; leave out `rtld`, `subsdk0` (Vulkan loader) and `subsdk1` (NVIDIA's driver) | [N] | Have: `bogo pack` keeps the others only if a kept module needs something nobody else has |
| Start without `rtld` (see below) | [N] | Have |
| Our functions in place of ones that `sdk` exports, also for calls inside `sdk` | [N] | Have |
| 39-bit address space, heap set once with `SetHeapSize` | [N] | Have. We offer 3 GB, nxnative 3.2 GB, a value it didn't measure for this game |
| `MapPhysicalMemory` in the alias range, called once by the SDK | [N] | Have. The game's NPDM reserves nothing for it, so the call probably comes from nxnative claiming 32 MB for every game |
| About 4.4 million small allocations a minute, inside `sdk` | [N] | Nothing to do: the game's own code |

### Start-up, in order

`rtld` normally does steps 1 and 2. The order is nxnative's (`dm/host/main.c`).

| Step | Calls | State |
|---|---|---|
| 1 | `_init_libc0`, `nnosInitialize(main thread, 0)`, `_init_libc1`, `nninitInitializeSdkModule` | Have |
| 2 | `SetHostArgc`, `SetHostArgv`, `nninitStartup`, `_init_libc2`, each module's initialisers, `nnMain` | Have |
| 3 | `nndiagStartup`, `diag::InitializeApplicationAbortObserver`, `oe::Initialize`, `fs::InitializeForApplication`, `aoc::Initialize`, `pctl::Initialize` | Have |
| 4 | `account::Initialize`, `TryOpenPreselectedUser`, `GetLastOpenedUser` | Have |
| 5 | `fs::QueryMountRomCacheSize`, `MountRom`, `EnsureSaveData`, `MountSaveData`, then files | Have |
| 6 | `oe`: language, notifications, performance and boost mode | Have |
| 7 | `ro::Initialize`, then `RegisterModuleInfo`, or `GetBufferSize` and `LoadModule`, for the online library | Have: bogo answers for it |
| 8 | `nv::SetGraphicsAllocator`, `InitializeGraphics`, `vi::OpenDefaultDisplay`, `CreateLayer`, `GetNativeWindow` | Have, as names only |
| 9 | `vkCreateInstance` to `vkCreateSwapchainKHR` | Have |
| 10 | `hid` set-up, `audio` output, `time`, `socket::Initialize`, `nifm::Initialize` | Have |

Steps 1 and 2 are known; the order from 3 on is a guess, since the run only recorded counts. [G]

### Per frame

The run showed 3,525 frames, so on average: [N]

| Calls per frame | Number | At 45 ns each [M] |
|---|---|---|
| Vulkan | 830, of which 801 are `vkCmd*` | 0.04 ms |
| Files, input, audio and the rest | 37 | below 0.01 ms |
| Allocations and system calls | about 1,250 and 94 | inside the game, and 0.01 ms |

**At 60 frames per second a frame has 16.7 ms, so entering the host costs about 0.3% of it** on a fast core, and 2% on a small one.

One thread breaks this picture. `NetworkPollThread` asked 952 million times in a minute whether its network request was still on hold. [N] Answering "on hold" once and then "finished" is enough to calm it. [N] Its loop has nothing else to wait for, so ours also makes a thread that asks this often sleep 10 ms at a time.

### By subject

| Subject | What is known | State |
|---|---|---|
| Threads | 16 created; `nn::os` runs inside `sdk` on system calls | Have |
| Files | 1,625 opened and 86,909 reads a minute, folders listed 42 times | Have |
| Saves | Write, flush, `Commit`; three files in the run | Have: a commit is whole or not there |
| Input | `GetNpadState` and styles each frame, vibration often | Have |
| Audio | FMOD mixes in the game and fills four buffers through `AudioOut`, 45 a second | Have |
| Video | `.bik` and `.bik_atlas` files. The decoder seems to be inside `main` | Nothing to do |
| Online | Epic's login and cross-save (`EOS_*`) | Stays offline |
| Shaders | 74 SPIR-V files, given to `vkCreateShaderModule` as they are | Nothing to translate |
| Vulkan extensions | `VK_NN_vi_surface`, swapchain, and five that are part of Vulkan 1.1 | Have |
| Pipelines | 1,856 made in the run, and 1,861 render passes | A risk of stutter: see Choices |

nxnative implements 134 Vulkan functions for all its games. The 62 that Hades didn't call in the run are the first candidates for the rest of its 100 imports. [G]

## Choices

### Vulkan: pass calls on, or record and replay

| | Pass on | Record and replay |
|---|---|---|
| Call cost | One host call, 0.04 ms a frame [M] | The same, plus copying every argument and a second pass |
| Structures | Same layout on both sides: both are 64-bit Arm with C's rules. The driver reads the game's memory in place | Every structure and its `pNext` chain must be understood and copied |
| Mapped memory | The game writes straight into the driver's memory. It maps 3 times and then keeps the pointers [N] | Impossible to delay: such writes can't be seen |
| Missing features | Changed in the few functions that ask or create | Could be changed anywhere |
| Lost GPU | The game sees the error and probably stops | Could be rebuilt, if everything was recorded |

**Choice: pass on**, with a short list of functions of our own: instance and device creation, everything that reports abilities, function lookup, the surface and swapchain, present, submit and waiting for idle, pipelines (for the cache), and debug callbacks. nxnative replays because Metal isn't Vulkan; that reason doesn't exist here.

**Changes our mind:** a driver fault that needs commands reordered or split across many functions.

**Where checking ends:** we check what our own functions read. Everything else goes to the driver as it is, so a broken program can crash the process, and the crash report says where. Validating Vulkan is the validation layer's job, and our tests use it.

### The window: the game's own swapchain, or images of ours

Android takes the window away on every pause, and the app's main thread must not wait for the game.

| | A real swapchain in the game's hands | Ordinary images, shown by our thread |
|---|---|---|
| Pause | The main thread waits until the game's threads let go. They may be stopped | Only our thread touches the window |
| New window | The game must rebuild its swapchain; unknown whether it does so later than at start | The game notices nothing |
| Size | The game's size or the screen's, scaled by Android | Scaled in our copy, 720p or 1080p |
| Cost | None | One full-screen copy a frame. 8 MB at 1080p, 0.20 ms on the device [M] |

**Choice: images of ours.** The copy uses the game's `VkDevice` and is made by the thread that presents; `systems/switch/vulkan/README.md` says why that needs no thread of ours.

**Changes our mind:** a copy that costs over 1 ms on the device. Then the images could be the swapchain's while the window lasts.

### Where to cut between the game and us

| | A. Everything by name, no `sdk` | B. The game's `sdk`, with its service functions replaced | C. The game's `sdk`, services below it |
|---|---|---|---|
| Work for Hades | Every import, `nn::os` and the C library included | 71 functions and one system call [N] | Every service the SDK talks to, with its message formats, and NVIDIA's driver interface |
| Accuracy | Our reading of each function | Locks, threads and allocation are the original code | Best: only the lowest layer is ours |
| Next games | All of it again for new names | Only names not met before. nxnative reached over 100 games this way, with about 1,070 replaced functions [N] | Most of it, but formats change with the SDK's version |

**Choice: B.** It is the smallest step, and it uses the kernel we have. A function we don't replace stays the original and stops at the first service it wants, which tells us its name. That's also nxnative's cut.

**Changes our mind:** a game whose `main` talks to services itself. nxnative met this in at least two games and answered at the message level for those only.

### Threads

Hades' locks and events run inside `sdk` and reach us as system calls, about 94 a frame. At that rate one lock around the kernel's records is no bottleneck.

| | One Linux thread each, Linux schedules | The same, but only the best thread per guest core runs |
|---|---|---|
| Work | Done | A scheduler of our own |
| Speed | Uses all 8 cores | At most 3, and a hand-over at every switch |
| Accuracy | Two threads the game expects in turn may run together | As the original |

**Choice: as now, one Linux thread each.** Add three things:

- **Hints, not pinning.** Android's documentation advises against choosing cores, because devices ignore it and heat changes the best answer. [S] `APerformanceHint` (Android 13 and newer, so also here) tells the system the frame's goal and its threads, which keeps them off the two small cores when it matters.
- **Yields that repeat without progress sleep briefly**, longer each time.
- **Priorities** become Linux's nice values, from -10 to 10, two of the Switch's steps for each of Linux's. Android let the app set all of them on the emulator. [M] A nice value is a share of the processor, not an order: a thread that matters less still runs, so one that holds a lock always gets to let go of it.

**Changes our mind:** a hang or a race on the device. nxnative found games that rely on a more important thread on the same core running first, so waiting for that hand-over is the first thing to add. [N]

### Textures the GPU can't read

| | Cost |
|---|---|
| Decode on the processor while loading | `pkg/gfx` has the decoder. 4 to 8 times the memory |
| Decode in a compute shader | Fast, but a new path to test on every driver |
| Convert to ASTC in the pack | Best at run time, but we'd have to understand the game's own package files |

**Choice: none of them.** The target reads BC itself. [M] A device that can't gets a clear message at start, before the game.

**Changes our mind:** a wish for Mali phones. Then the processor first, since it exists.

### Files and start-up time

Measured in the emulator, warm, native code: [M]

| | Open, size and close | Read 4 KB |
|---|---|---|
| Shared storage (`Android/data`), a file each | 55 to 69 µs | 13 µs |
| The app's own storage, a file each | 3.4 µs | 11 µs |
| One large file, either place | | 3.7 µs |
| One large file, mapped | | 0.5 to 1.4 µs |

The run's opens and reads would take about 0.1 s and 1.1 s of its 60 s, if each read 4 KB. [M, N]

**Choice: the folder of files we have, in shared storage**, where `adb` can put it. One mapped image is faster but saves about a second a minute, spread over loading threads.

**Changes our mind:** a start on the device in which reading takes over a tenth of the time. Then one image, mapped.

### Pipelines

The game makes 1,856 pipelines in a minute, and the usage list shows no pipeline cache. [N] Each is compiled when first needed, on a thread of the game.

**Choice: put a `VkPipelineCache` of ours into every call and keep it on disk.** The game can't tell. The alternative, preparing pipelines in the pack, needs the device's own driver.

**Changes our mind:** first-use pauses that remain visible on the device. Then we could remember what was made and make it at the next start.

## Work list

1. Done: start `main` and `sdk` without `rtld`; choose the modules in `bogo pack`; replace functions inside the module that exports them; `MapPhysicalMemory`.
2. Done: `systems/switch/vulkan` with the pipeline cache, our own test program and the validation layer.
3. Done: `systems/switch/sdk`: start-up and `diag`, files and saves, `oe`, account, `vi` and `nv`, `hid`, audio, time, then offline `nifm`, `socket`, `ro`, `aoc`, `pctl`.
4. Done: performance hints, quiet yields and priorities. A commit of the save no longer waits for the disk; `systems/switch/sdk/README.md` has the numbers.
5. Done: `tests/fixtures/load`, a program that does as much as the recorded minute did. `tests/device.sh` runs it for a minute with an empty pipeline cache, then with a full one, then with pipelines made by the thread that draws. Not run on the device yet.
6. With a copy: `bogo inspect` and the comparison are done. Next is to fill the gaps in the order the game meets them.

**Risks:** drivers compile pipelines on the calling thread. Our host threads have 1 MB of stack for that, a guess at what is enough.

## Sources

- nxnative: https://github.com/seedds/nxnative, MIT.
- FauxVkDB, driver reports: [Adreno 830](https://fauxvkdb.canonspike.com/gpu/5143-44050001), [the Pocket FIT Elite's driver](https://fauxvkdb.canonspike.com/gpu/5143-44050001/504b8e5fed15662f), [Adreno 750](https://fauxvkdb.canonspike.com/gpu/5143-43051401).
- AYANEO: [Pocket FIT](https://ayaneo.co/blog/konkr-pocket-fit-review/), [G3 Gen 3 and 8 Gen 3](https://www.ayaneo.com/product/AYANEO-Pocket-S2).
- Android: [performance hints and core choice](https://source.android.google.cn/docs/core/perf/performance-hint-api), [NDK interface](https://developer.android.com/ndk/reference/group/a-performance-hint).
