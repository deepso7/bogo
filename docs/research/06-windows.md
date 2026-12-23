# Windows x86 games on Android arm64: what would it take?

Written 2026-12-23. Based on published sources (listed at the end) and a working experiment, `spikes/07-x86`.

**[V]** is verified: read in the source given, or measured here. **[I]** is inference. **[K]** is general knowledge that I didn't check against a source this time.

## Verdict

- **Translating ordinary compiled x86-64 code ahead of time works, and is the smaller part of the problem.** Our translator, written in Blood, runs three test programs correctly in all 24 builds, and gets 576,000 random instruction runs right. [V]
- **It can't replace a run-time translator.** None of the six real programs we surveyed translates completely, and any program that generates code never will. [V for the six, I for the rest]
- **The gain over existing projects looks small.** FEX and Box64 already keep translated code on disk. What we could add is less stutter on the first run and, perhaps, somewhat better code. We have measured neither. [I]
- **The larger part is Windows itself and Direct3D.** Wine, DXVK and vkd3d-proton already do both, and Android apps already ship them. [V]
- **Recommendation:** don't start a Windows system now. If we want one more experiment, make it route B below: our translator as a cache in front of FEX, under Wine, on a phone. It has a clear way to fail early.

## 1. Translating x86 ahead of time

### Finding the code

| Source of information | What it gives | Where it stops |
|---|---|---|
| Entry point, exports | Certain starts | Few of them |
| `.pdata` (64-bit only) | The range of every function that uses the stack | Leaf functions need no entry; 32-bit programs have no such table [K] |
| Base relocations | Every stored absolute address, so most virtual tables and callbacks | Can point to data; a 32-bit program may be built without them [K] |
| `lea` with a code address | Callbacks passed directly | Can point to data |
| Jump tables | Targets of `switch` | Recognised by pattern; each compiler has its own |

Data inside code is real. In SDL3 and OpenRCT2, tables sit inside function ranges, so reading straight through produces nonsense instructions. Following control flow avoids most of it. [V]

What we could reach from these sources, in unmodified release builds:

| Program | Bytes of unwind-described functions reached | Jump tables found | Computed jumps with no table found |
|---|---|---|---|
| SDL 3.4.22 | 91.5% | 101 | 205 |
| PuTTY | 97.1% | 92 | 130 |
| DXVK 3.2.1 `d3d11.dll` | 93.4% | 219 | 396 |
| Luanti 5.18.1 | 75.4% | 355 | 76 |
| OpenRCT2 0.5.8 | 97.4% | 829 | 737 |
| GZDoom 4.14.2 | 91.7% | 245 | 274 |

[V] Some of the jumps without a table are ordinary tail calls through a pointer, which need none. Translation of a path stops at an unknown instruction, which hides what follows. Luanti's low figure isn't explained yet.

### Why it can't cover everything

- **Generated code.** Mono, .NET, LuaJIT and V8 write code while running. Unity games built with Mono do; Unity's IL2CPP builds are ordinary compiled code. [K]
- **Packed and protected programs.** The code on disk isn't the code that runs. We don't work around protection, so these are out of scope.
- **Self-modifying code and hooks.** Overlays and mod loaders patch functions in memory. [K]
- **Addresses computed in unusual ways.** Finding all targets is undecidable in general.

So there must be something for an address nobody translated: an interpreter, a run-time translator, or a clean stop. Our experiment stops. Rosetta 2 combines both methods: it translates before launch, and also supports apps with JIT compilers. [V: 1, 2]

### What others do

| Project | Method | Licence | Last release |
|---|---|---|---|
| Box64 | Run-time translator, with a disk cache (`DYNACACHE`) on by default | MIT | 0.4.4, 2026-08-02 |
| FEX | Run-time translator through its own intermediate form, with an experimental code cache | MIT | FEX-2612.1, 2026-12-11 |
| Rosetta 2 | Ahead of time, plus run time for the rest | Proprietary | Part of macOS |
| Microsoft Prism | Run time, with a system service that caches translated blocks per module | Proprietary | Windows 11 24H2 and later |
| N64Recomp | Ahead of time to C. Needs symbols and metadata; looks up function pointers at run time | MIT | Active in 2026-11 |
| XenonRecomp | Ahead of time from Xbox 360 to C++ | MIT | No release; last change 2025-08-04 |

[V: 1-8]

The two console tools are the best evidence for a pure ahead-of-time approach, and they show its price. Both work per game. XenonRecomp says a new game may need changes to its jump-table detection, doesn't support exceptions, and leaves the whole runtime to the user. [V: 8] N64Recomp needs a file with symbols, usually from a disassembly project. [V: 7] Consoles also have one fixed compiler and system per game; PC games don't.

Rosetta's most useful lessons [V: 2, an outside analysis]: translate each instruction once, in order; map `call` and `ret` to the ARM forms so return prediction works; compute flags only if used; and rely on special hardware for memory order, two flags and float behaviour. Android phones don't have Apple's hardware. [I]

### Performance numbers

Share of native ARM64 speed, from the author of Box64 [V: 3]. **These are from March 2022** and he calls them outdated. I found no recent comparison of all the translators.

| Test | Machine | Box64 | FEX | QEMU | Rosetta 2 |
|---|---|---|---|---|---|
| 7-Zip (integer) | Raspberry Pi 400 | 53% | 26% | 16% | |
| dav1d, 1 thread (vector) | Raspberry Pi 400 | 27% | 15% | 6% | |
| dav1d, 4 threads | Raspberry Pi 400 | 37% | 17% | 5% | |
| 7-Zip | Apple M1 | 57% | | | 71% |

Since then, Box64 reports up to 30% more in 7-Zip from using ARM's own flags, and FEX reports 17.6% more in Geekbench in one month of 2023 and gains in many later releases. [V: 4, 5] Both are their own numbers.

## 2. The hard parts

| Problem | What is known | What it means ahead of time |
|---|---|---|
| **Memory order.** x86 promises other threads see stores in order; ARM doesn't | FEX warns that switching the emulation off is "highly likely to break any multithreaded application". It leaves it off for vectors and block copies by default, after testing found no known game that needs it. Box64's default does nothing special [V: 4, 5, 6] | We can't tell which accesses are shared. Ordering everything made the code another 10 to 18% larger; the cost in time needs hardware |
| **Ordered but unaligned accesses** | ARM's ordered loads and stores fault on some unaligned addresses. FEX rewrites such code while it runs [V: 6] | We hit this: 4 of our 24 test builds stop with a bus error in ordered mode. The choices are slower barriers everywhere, or patching at run time |
| **Flags** | ARM has four of x86's six arithmetic flags, with the borrow inverted | Solved. In real programs 39 to 54% of flag results are needed, so half cost nothing [V] |
| **SSE2** | Maps well to NEON. Differences: NaN signs, conversion of out-of-range numbers, `min`/`max` order | Solved for the subset. Compiling the same C for ARM64 gave a different answer for out-of-range conversions; the translation gave x86's [V] |
| **AVX, AVX2** | 256-bit, while phones have 128-bit NEON. FEX supports them [V: 5] | Two operations for one. Programs usually test for it first, so we could say it's absent [I] |
| **x87** | 80-bit. FEX does it in software for accuracy, with an optional 64-bit mode that "may result in rendering bugs" [V: 6] | Rare in 64-bit code, common in old 32-bit games [K]. Slow or inexact |
| **Denormals** | ARMv8.7 has an optional mode that matches x86 (FEAT_AFP) [V: 2] | Games often flush them to zero [K], which must be followed per thread |
| **Exceptions** | Windows unwinds through `.pdata` and exposes full x86 registers to handlers [K]. XenonRecomp gave up on them [V: 8] | A faulting ARM address must lead back to an exact x86 state. That limits how far code may be optimised. Not attempted |
| **4 KB pages** | The Windows ABI requires them. Wine 10 doesn't support ARM64 with 16 KB pages; Wine 11 simulates 4 KB, but "more demanding applications may not work" and a 4 KB kernel is "strongly recommended" [V: 9, 10] | Newer Android devices can use 16 KB pages [V: 11]. It affects every route here, translated or not |

## 3. The Windows side

A game doesn't stop at the processor. The six programs import 217 to 855 functions from 8 to 35 libraries, counting those they ship themselves. [V] OpenRCT2 is a modest game, and it uses windows, registry, cryptography, web, input method, device and COM libraries. Real games add launchers, media playback, controllers, audio and Steam.

**What Wine provides.** An implementation of those libraries on Unix. Since Wine 10, its ARM64EC support is complete: Wine itself runs as native ARM64, and only the game's own x86-64 code is translated, by a library that plugs into a defined interface. Wine supplies no translator; FEX implements the interface. [V: 9] For 32-bit games, the WoW64 mode does the same job, and is fully supported since Wine 11. [V: 10] Hangover packages this with FEX and Box64. [V: 12]

This matters to us: **a translator is a replaceable part of Wine, not a reason to write a new Windows.**

**ARM64EC** is Microsoft's calling convention for ARM64 code that shares a process with x86-64 code. It keeps x86's register layout and bans the registers x86 has no room for: `x13`, `x14`, `x23`, `x24`, `x28` and `v16` to `v31`. [V: 13] Our experiment uses several of those as scratch registers, so it would need another register plan.

**Licence, in factual terms.** Wine is LGPL 2.1 or later. [V: 14] If we distribute it, we must state that it's used, include the licence, offer the source of our version including changes, and let users replace it with a modified one (section 6). [V: 15] Our own separate code can keep its licence, provided its terms allow modification for the customer's own use and reverse engineering to debug those changes. Code copied from Wine into ours would fall under the LGPL. vkd3d-proton is LGPL 2.1; DXVK is Zlib; FEX and Box64 are MIT. GameNative is GPL 3.0, so its code can't go into a closed app. This isn't legal advice.

**Rewriting it.** Doing Windows in Blood means chasing thousands of functions whose real behaviour is defined by what games depend on. For one game with few imports it's possible; as a general system it isn't realistic. [I] It also breaks our "Blood only" rule not to do so, so the rule would need an exception.

**On Android today:**

| App | Parts | Licence |
|---|---|---|
| Winlator 11.3 | Wine, Box86/Box64, DXVK, VKD3D, Mesa drivers | LGPL 2.1 on GitHub |
| GameNative 1.4.2 | Its own Proton build, FEX or Box64, DXVK, vkd3d-proton | GPL 3.0 |
| GameHub (GameSir) | Proton for ARM64, FEX, DXVK, vkd3d-proton, choice of drivers | Closed |

[V for the first two: 16, 17. GameHub's parts are from reviews that show its settings: 18] They prove that ordinary Steam games run on Snapdragon phones without root. They also show the limits: per-game settings for translator, driver and DXVK version, and much weaker support outside Qualcomm GPUs.

## 4. Graphics

| Part | Covers | Licence | Needs |
|---|---|---|---|
| DXVK 3.2.1 | Direct3D 8 to 11 | Zlib | Vulkan 1.4, and extensions including `robustness2`, `transform_feedback`, `maintenance5` and `6`; 256 bytes of push constants |
| DXVK 1.10.3 | Direct3D 9 to 11, old | Zlib | Vulkan 1.1 |
| vkd3d-proton 3.2 | Direct3D 12 | LGPL 2.1 | Vulkan 1.3, descriptor indexing with 1,000,000 descriptors, `robustness2`, `push_descriptor` |
| dxbc-spirv | Shaders up to model 5.1 to SPIR-V | MIT | Used by DXVK |
| dxil-spirv | Shader model 6 to SPIR-V | MIT | Used by vkd3d-proton |

[V: 19-22]

- DXVK's own page says: **"We do not provide first-party support for Android or mobile graphics drivers."** [V: 20]
- In practice Android apps use Turnip, Mesa's driver for Adreno, or patched and older DXVK versions. [V: 18] Vendor drivers for Mali and others are the weak spot. [I]
- **Writing our own** means the Direct3D API with its undocumented tolerances, and two shader languages: DXBC, and DXIL, which is LLVM bitcode. Our Maxwell translator and `pkg/gfx` help with the last step only, SPIR-V and Vulkan. For 2D or simple D3D9 or D3D11 games it's feasible; matching DXVK isn't. [I]
- DXVK also builds as a native library without Wine ("DXVK Native") [V: 19], so it could be used under our own small Windows layer.

## 5. What ahead-of-time translation could gain

**Could:**

- **Less stutter and faster starts.** Code is ready before first use. The disk caches in FEX and Box64 give the same from the second run on.
- **Better code, somewhat.** More time to look at a whole function. In our test, translated code took 0.9 to 1.6 times as long as the same C compiled for ARM64, **under qemu, whose timing isn't that of a phone**, on three small programs, with noisy results and without memory ordering. [V]
- **No writable and executable memory**, if there is no fallback.
- **Predictable failure:** the tool can list what it doesn't support before a game starts.

**Couldn't:**

- Speed up the GPU, which limits many games.
- Remove the need for a run-time translator, Wine or DXVK.
- Avoid the cost of memory ordering, or decide safely where it isn't needed.
- Beat years of game-specific fixes.

Candidly: for general PC games, this is an optimisation of one part of something that already works, not a new capability.

**The cheap case: Windows programs that are already ARM64.** They need no translator, only a PE reader, Windows and Direct3D. Our rewriter fits well: Windows reserves `x18` for its thread block [V: 23], and moving `x18` out of the way is exactly what `pkg/rewrite` does. But few games ship this way. The ones we found, OpenRCT2, SDL and Godot, are open source and can simply be built for Android. [V for the downloads, I for the rest]

## 6. What carries over from this project

| Package | Carries over | Doesn't, or must change |
|---|---|---|
| `pkg/a64` | Encoders and branch fixing; the experiment uses them | Lacks most arithmetic, vector and ordered instructions. The experiment adds a file of 159 lines, and more encodings where they are used |
| `pkg/rewrite` | The gate idea and stub layout; all of it for ARM64 programs | Not used for x86. A translator replaces it |
| `pkg/image` | The idea: bytes at base 0, relocations, imports, generated code after the image | See below |
| `pkg/pack` | Hashes, checked ranges, deterministic files | An address table, several modules per game, and whatever the source kind needs |
| `pkg/host` | Loader, threads, crash reports, window, input, audio | Switch kernel parts. Windows needs handles, `VirtualAlloc`, structured exceptions, the thread and process blocks |
| `pkg/gfx`, `pkg/spirv` | Vulkan setup, presentation, SPIR-V writer | A Direct3D front end and shader readers. None of it if DXVK is used |
| App | Library, storage, controllers, settings | Program folders instead of one file, and a place for the registry |

**`image.Module` would need:** an architecture; a preferred base other than 0; a list of sections instead of exactly text, read-only, data and BSS; imports by library with address slots or ordinals, instead of ELF symbols; exports; thread-local data and callbacks; and `Kind` beyond `Nso` and `Nro`. `text_data` and `functions` already fit.

**`image.Rewritten` assumes the original bytes still run.** For x86 they become data only, and the new code needs a table from old addresses to new ones. The experiment uses 4 bytes per image byte, mostly untouched, for constant-time lookup. This should be a second type, not a stretched first one.

**The host needs** two return stacks (the experiment keeps the real return address beside the x86 one), a way back from an ARM address to x86 state, and callbacks in both directions, since Windows calls the program for windows, threads and exceptions.

I would change none of this now. `docs/DESIGN.md` says the second system decides the shape.

## 7. Routes

### A. All ours, in Blood

Our translator, a small Windows layer, our own Direct3D.

- **First proof:** one open-source D3D9 or D3D11 program we compile ourselves, drawing a frame on a phone.
- **Main risk:** Windows and Direct3D have no natural end. Each game needs more.
- **Non-Blood code:** none.
- **Fits:** one chosen simple game at a time. Not "Windows games".

### B. Our translator, with Wine and DXVK

Wine and DXVK as they are. Our translator prepares code ahead of time, and FEX handles what we didn't.

- **First proof:** under ARM64 Wine on a phone, run one CPU-heavy program we compile, with FEX alone, with FEX's own cache, and with our code loaded first. Compare frame times on first and second run.
- **Main risk:** no real gain over FEX's own cache. Also, two translators must agree on registers, memory order and exceptions.
- **Non-Blood code:** Wine (LGPL), DXVK (Zlib), vkd3d-proton (LGPL), FEX (MIT), a C toolchain, and drivers.

### C. Package what exists

An app around Wine, FEX or Box64, and DXVK.

- **First proof:** an existing open-source stack starts one free game on our test phone.
- **Main risk:** nothing new to offer. Winlator, GameNative and GameHub are ahead.
- **Non-Blood code:** nearly all of it.

### Recommendation

**Try B, and only its first proof.** It tests the one thing we might add, against the strongest alternative, before any work on Windows. If our code isn't clearly better than FEX with a warm cache, or doesn't visibly reduce first-run stutter, stop, and choose C if Windows games matter as a product. It needs a real arm64 phone: nothing here has run on one.

## 8. The experiment

`spikes/07-x86`: about 4,000 lines of Blood, with no other language in the translator. It reads a PE64 file, finds code, translates it, and writes an image that a small loader runs. The same loader runs the original on x86-64, with the same few `kernel32` functions.

**Correct results** [V, all under qemu 10.2.1]

- `basics.c` (recursion, a `switch` machine, structs, function pointers, a tree, narrow and 128-bit arithmetic), `floats.c` (matrices, bodies, vector loops, NaN comparisons) and `data.c` (sorts, CRC, a hash, compression).
- Two compilers, clang 21 and GCC 13, at `-O1`, `-O2`, `-O3` and `-Os`: **24 of 24 builds gave the same output and exit code** as the original.
- **Random instructions:** 96,000 instructions of 111 kinds, each in 6 register states, checked for registers, memory and defined flags. **0 wrong.** Another 0.5% differ only in the sign or choice of a NaN. Earlier rounds did find real bugs, so the comparison can fail.
- **Refusal:** `cpuid`, AVX and x87 are refused with their offset. Cut or damaged files give errors, not crashes; the tests found one that did crash, now fixed.
- **Not covered:** threads, exceptions, 32-bit programs, real hardware, the full C runtime of either compiler (it uses `gs:` at once).

**Code size**

| | Instructions | x86 bytes | ARM64 bytes | Ratio | With memory ordering |
|---|---|---|---|---|---|
| Test programs, 24 builds | 21,618 | 86,790 | 134,288 | 1.55 | 1.70 |
| SDL3 | 452,754 | 1,760,492 | 2,934,860 | 1.67 | 1.84 |
| PuTTY | 234,314 | 921,269 | 1,508,904 | 1.64 | 1.80 |
| DXVK `d3d11.dll` | 1,336,970 | 5,963,889 | 7,890,548 | 1.32 | 1.45 |
| Luanti | 1,533,734 | 6,407,321 | 9,963,624 | 1.56 | 1.71 |
| OpenRCT2 | 2,952,553 | 12,525,347 | 18,561,204 | 1.48 | 1.74 |
| GZDoom | 1,787,786 | 7,158,781 | 11,164,484 | 1.56 | 1.78 |

For the three test programs at `-O2`, clang's own ARM64 code is 0.74 to 0.92 times the size of its x86 code, so ours is about 1.9 times what a compiler produces.

**Coverage of real programs.** The real programs were translated for these counts only and never run.

| Program | Reached instructions we translate | Functions using an unknown instruction | Most common missing |
|---|---|---|---|
| SDL3 | 99.97% | 2.1% | AVX, FMA |
| PuTTY | 99.98% | 3.9% | Hash and AES instructions, `gs:` |
| DXVK `d3d11.dll` | 99.99% | 0.7% | x87, SSE3 |
| Luanti | 99.93% | 5.4% | `gs:` |
| OpenRCT2 | 99.94% | 5.7% | `int 29h` (Windows' fast abort), AVX |
| GZDoom | 99.96% | 2.1% | AVX, SSSE3, `rdtsc`, x87 |

**These percentages flatter us.** Code behind an unknown instruction isn't reached, so it isn't counted. The third column includes data that only looks like code. A strict run refuses all six. Most missing instructions are guarded by a processor check, so a real host would hide those features and stop only if they are reached anyway. [I]

## Not known

- Speed on a phone, with and without memory ordering.
- How often FEX's or Box64's caches still leave stutter.
- Which share of current games generates code or is protected.
- Whether our code could run beside FEX in one Wine process.

## Sources

Read on 2026-12-23. Versions, dates and licences of GitHub projects are from the GitHub API that day.

1. Apple, *About the Rosetta translation environment*: https://developer.apple.com/documentation/apple-silicon/about-the-rosetta-translation-environment
2. Dougall Johnson, *Why is Rosetta 2 fast?* (2022): https://dougallj.wordpress.com/2022/11/09/why-is-rosetta-2-fast/
3. ptitSeb, *Box86/Box64 vs QEMU vs FEX (vs Rosetta2)* (2022-03-24): https://box86.org/2022/03/box86-box64-vs-qemu-vs-fex-vs-rosetta2/
4. Box64: https://github.com/ptitSeb/box64, its `docs/USAGE.md`, and the news at https://box86.org/feed/
5. FEX: https://github.com/FEX-Emu/FEX and release notes FEX-2312, FEX-2406, FEX-2612 at https://fex-emu.com/blog/
6. FEX settings, `FEXCore/Source/Interface/Config/Config.json.in`, and FEX-2406 on the memory-order defaults
7. N64Recomp: https://github.com/N64Recomp/N64Recomp
8. XenonRecomp: https://github.com/hedge-dev/XenonRecomp. For Prism: https://learn.microsoft.com/en-us/windows/arm/apps-on-arm-x86-emulation
9. Wine 10.0 release notes: https://gitlab.winehq.org/wine/wine/-/raw/wine-10.0/ANNOUNCE.md
10. Wine 11.0 release notes: https://gitlab.winehq.org/wine/wine/-/raw/wine-11.0/ANNOUNCE.md
11. Android, 16 KB page size: https://source.android.com/docs/core/architecture/16kb-page-size/16kb
12. Hangover: https://github.com/AndreRH/hangover
13. Microsoft, *Understanding Arm64EC ABI and assembly code*: https://learn.microsoft.com/en-us/windows/arm/arm64ec-abi
14. Wine's `LICENSE` file in its source tree
15. LGPL 2.1: https://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt
16. Winlator: https://github.com/brunodev85/winlator
17. GameNative: https://github.com/utkarshdalal/GameNative
18. GameHub reviews: https://averagetechnerds.com/gamehub-pc-games-android-setup-guide, https://retrohandheldhq.com/posts/gamehub-android-setup-guide
19. DXVK: https://github.com/doitsujin/dxvk
20. DXVK driver support: https://github.com/doitsujin/dxvk/wiki/Driver-support
21. vkd3d-proton: https://github.com/HansKristian-Work/vkd3d-proton
22. dxbc-spirv: https://github.com/doitsujin/dxbc-spirv; dxil-spirv: https://github.com/HansKristian-Work/dxil-spirv
23. Microsoft, *Overview of ARM64 ABI conventions*: https://learn.microsoft.com/en-us/cpp/build/arm64-windows-abi-conventions
