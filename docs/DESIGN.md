# bogo design

Turns a user's own Switch 1 program into code that runs directly on Android arm64. The code is already ARM64, so this is static rewriting plus a replacement for the system around it. Written in Blood 0.0.19 (pinned).

Background and evidence: `docs/research/01` to `04`. Working prototypes: `spikes/` (reference only; do not import from it).

## Rules

1. Blood first, and Rust where Blood can't do the job. Each use of Rust needs a test or a short repro showing what Blood can't do, and an entry under "Exceptions" below. Keep it small and behind a C interface, so it can move to Blood later. C, assembly or Java only where Rust can't do it either. Test programs in `tests/fixtures/` may be C or assembly, because they stand in for games.
2. No code translated or copied from Peanuts Native, including its tables, comments and per-game data. Write from public format documentation, the Arm manual, and the research reports' description of the problem.
   nxnative (https://github.com/seedds/nxnative, MIT, commit `90b7cef`) may be read and ported from. Name the file it came from, and add its notice to `NOTICE`. Per-game data is only used for facts about how a game behaves.
   It is one answer, not the default. For each larger part, first work out what the problem needs, look at other sources and at what Blood, Vulkan and Android make possible, and measure where the choice affects speed or correctness. Then note in the part's README what was compared and why ours was chosen. Port only when that is the better choice.
3. No game data, keys, or anything extracted from a game, anywhere in this folder. No instructions for getting them.
4. Fail closed. Anything the tool can't prove safe is an error naming the offset. An unknown system call or import stops the program in strict mode, which is the default.
5. Same input, same output bytes. No timestamps, paths or usernames in packs.
6. `image`, `formats`, `a64`, `rewrite` and `pack` are pure: bytes in, value or error out, no `ffi`. Raw pointers belong only in `host`.
7. Input files are untrusted: check every range before using it.

## Layout

```
pkg/               shared: knows nothing about any one system
systems/<name>/    everything about one system
apps/              the command line tool and the Android app, which connect them
```

Shared code may never depend on, name or special-case a system. A system may depend on shared code, but not on another system. `package.blood` enforces the dependencies; names and special cases need review.

| Shared package | Job |
|---|---|
| `pkg/image` | The shared types and constants below |
| `pkg/a64` | Decode and encode the AArch64 instructions we need |
| `pkg/rewrite` | Find sites, generate stubs and the gate, verify the result |
| `pkg/pack` | The `.bmod` file and the pack directory |
| `pkg/spirv` | SPIR-V module writer |
| `pkg/demangle` | Turns the linker names of C++ functions back into source form |
| `pkg/gfx` | Draws recorded graphics commands with Vulkan |
| `pkg/host` | Loader, threads, gate dispatch, host functions, crash reports, window, input and audio |

| Switch package | Job |
|---|---|
| `systems/switch/formats` | NSO, NRO, NPDM and dynamic-section readers; NSO/NRO writers for fixtures |
| `systems/switch/maxwell` | Shader translator for the Switch's GPU |
| `systems/switch/textures` | Block-linear layout, as a `Tiling` for `pkg/gfx` |
| `systems/switch/graphics` | What programs call to draw, run-time shader translation and its cache, fences and frame pacing |
| `systems/switch/vulkan` | Vulkan for programs that bring the Switch's driver: passed on to the machine's, with a swapchain and pipeline cache of ours |
| `systems/switch/sdk` | The functions of a program's own SDK that need a service: files, saves, controllers, sound, user, time, network. Replaced by name |
| `systems/switch/audren` | The audio renderer's own work, for programs whose SDK leaves it to the console |
| `systems/switch/audio` | The audio renderer and the Opus decoder, both done by the program's own SDK, and the line that mixes all sound |
| `systems/switch/movies` | VP8 and VP9 for the SDK's movie library, done by the machine's decoder |
| `systems/switch/nvn` | The Switch's own graphics library, answered by name on top of `systems/switch/graphics` |
| `systems/switch/services` | Answers messages to the system's services, for homebrew that draws with the processor |
| `systems/switch/kernel` | System calls, kernel objects, memory states, waiting rules, result codes, the counter and start-up |

### What a system provides

1. **Reader:** its files to `image.Module`.
2. **Rewrite policy:** facts the rewriter can't know, such as the counter's rate.
3. **Kernel:** what each system call does, given the registers and the shared host's threads, memory and waiting.
4. **Host functions:** its libraries by name.
5. **Graphics:** its commands to `pkg/gfx` records, and its shaders to SPIR-V.
6. **Pack details:** its own data, stored in the pack under its name.

There is one system today, so this list is a direction, not an interface to build ahead of need. The second system decides the exact shape.

Systems whose programs are ARM64 can reuse everything here. Programs for another processor, such as x86 PC games, would also need a real translator from that processor to ARM64 in place of `pkg/rewrite`. The loader, packs, graphics and app would still apply.

### First game: Hades

Chosen because, by nxnative's notes on build 1.0.38233 (SDK 9.3.0), it draws with Vulkan 1.1 and ships SPIR-V shaders. So it needs neither NVN nor the Maxwell translator. Only `main` and `sdk` are loaded; the host answers the SDK's and Vulkan's functions by name. Not yet checked against a real copy. `docs/research/07-hades.md` has what it needs, what is missing and our choices.

### Windows, later

Not started; the Switch path comes first. `docs/research/06-windows.md` has the evidence.

- It may begin with existing projects (Wine, DXVK, vkd3d-proton, FEX) and Rust. Blood versions replace them one at a time, each only once it passes the same tests as what it replaces.
- Each outside project is a separate program or library behind an interface of ours, never mixed into our source. That keeps it replaceable. Its licence is checked and recorded in `NOTICE` before it ships; Wine and vkd3d-proton are LGPL.
- It lives in `systems/windows/`. Shared packages stay Blood.

### Switch details still in shared code

To be moved, by whoever next works on each package:

- [x] `pkg/host`: kernel, system calls, memory states, result codes, thread-local layout, counter rate, title details
- [x] `pkg/rewrite`: the 19.2 MHz counter rate becomes an argument
- [x] `pkg/image`: `Kind { Nso, Nro }`
- [x] `pkg/pack`: `ProgramInfo` and the source kind in `.bmod`

## Module image

`image.Module` is a program as it looks in memory at base 0, before relocation, without its BSS. All offsets are from that base. Rewriting never moves or resizes the original bytes.

Generated code goes at `code_off`, the first 16 KB boundary at or after the end of the BSS. If that puts a branch out of reach (128 MB), the rewriter reports an error for now.

Segments are 4 KB aligned, but Android pages can be 16 KB. If text and writable data share a 16 KB page, `pack` refuses the module.

## Thread block

Guest code must not touch the real `x18` or `tpidr_el0`. Each guest thread has a block, and a pointer to it lives at `[tpidr_el0 + slot]`, where `slot` depends on the target: `0x10` on Android (Bionic's application slot), `0x8` on glibc Linux, which is only used for tests under qemu.

| Offset | Constant | Contents |
|---|---|---|
| `0x00` | `BLOCK_MAGIC` | Magic value, checked by the host |
| `0x08` | `BLOCK_TPIDRRO` | What the guest sees in `tpidrro_el0` |
| `0x10` | `BLOCK_TPIDR` | What the guest sees in `tpidr_el0` |
| `0x18` | `BLOCK_X18` | What the guest sees in `x18` |
| `0x20` | `BLOCK_DISPATCH` | Address of the host's dispatch function |
| `0x28` | `BLOCK_USER` | Passed to dispatch as its third argument |
| `0x30` | `BLOCK_HOST_SP` | Host stack pointer the gate switches to, 16-byte aligned |
| `0x40` | `BLOCK_SCRATCH` | 64 bytes for the gate's own use |

## The gate

System calls, counter reads and imported functions all enter the host the same way. The gate saves the registers into an `image.Context` on the **host** stack, then calls, with the C ABI:

```
dispatch(ctx: *Context, code: u32, user: u64)
```

`code` is `kind << 24 | value`:

| Kind | Meaning | Value |
|---|---|---|
| 0 | `svc #n` | `n` |
| 1 | Call to an imported function | Index into `Rewritten.imports` |
| 2 | Read of `cntpct_el0` or `cntvct_el0` | Destination register, 0 to 31 |

Reads of `cntfrq_el0` never reach dispatch: a stub answers 19,200,000, the Switch's rate.

When dispatch returns, the gate reloads every register from the context, so the host can change any of them. `sp` is reloaded too. After a system call or counter read, the guest continues at the next instruction; after an import, at the caller's `x30`.

Import indices are per module, so the index alone doesn't say which module called. For an import, `ctx.pc` is therefore the run-time address of the import stub, which the host maps to a module by its code range. For the other kinds, `ctx.pc` is where the guest continues. The gate never reads `ctx.pc` back, so the host can't redirect the guest by changing it. After an import it can change `ctx.x[30]`; to stop the guest it uses `leave`.

Rules for generated code:

- Every register and flag the original instruction doesn't write is preserved, including `x16`, `x17`, `x30`, NZCV, FPCR and FPSR.
- Stubs may write at most 32 bytes below the guest's `sp` (`SPILL_BYTES`) and nothing else on the guest stack. Host signal handlers therefore always use an alternate stack.
- Every load-exclusive with a store-exclusive gets acquire (`ldxr` becomes `ldaxr`), in place and in copies. Many programs take locks without it, and a processor that uses the freedom ARM gives it may then read what a lock guards before the lock is held.
- No generated code touches memory between a load-exclusive and its store-exclusive, except inside the block's own loop if the whole sequence was copied. If that can't be proven, the module is refused, whether or not it has unwind data.
- A host function that calls back into the guest first saves its current stack pointer in `BLOCK_HOST_SP`, and restores the old value afterwards.

Two limits follow from this:

- `blr x18`, and tail calls and returns through `x18`, lose the guest's `x17`. The call standard allows it.
- Guest data in the 32 bytes below `sp` may be lost at any rewritten instruction.

## Entering and leaving the guest

`rewrite.enter_guest_code(target)` returns position-independent code that the host installs once:

- Offset 0 is `enter(block, ctx) -> u64`. It loads the guest's registers from `ctx`, continues at `ctx.pc` and returns the guest's `x0`. It starts the guest with `x17 = ctx.pc`, so it can start functions and threads but not resume an arbitrary interrupted context.
- The host sets `ctx.x[30]` to the routine's address + `ENTER_RETURN`, which brings the guest's return back to the host.
- The routine's address + `ENTER_LEAVE` is `leave(block, result)`, which ends the current `enter` from inside dispatch. It drops the host frames in between without running their cleanup, so the host must hold nothing that needs releasing.

## Imports

Every named undefined symbol gets an import stub in the generated code. The loader binds a symbol in this order: a host override, an export of a loaded module, a host function (through the import stub), zero if the symbol is weak, otherwise an error naming it.

A host override also replaces the function inside the module that exports it. The loader writes a branch at the function's first instruction, to a stub after the module's generated code. Packs don't change for this, so they stay valid when the app is updated. If the same code has other names that aren't replaced by the same function, it stays as it is and the log says so.

A host function can also redirect only the calls from other modules. The function itself stays as it is, so the module that exports it still calls it, and the host can too.

A program can ask for some host functions by name, as Vulkan allows. The loader gives those a stub each, and the program gets its address.

## Starting

`rtld` isn't loaded. A program whose modules export `nnMain` is started as the SDK's start-up code would, by a list of calls that the first thread makes one after another. Any other program starts at offset 0 of its first module.

## Graphics at run time

A program records flat structs into command lists from any of its threads. One render thread owns the GPU: it decodes the lists, submits them and shows pictures. Another thread translates shaders as soon as the program hands them over. `systems/switch/graphics/README.md` has the functions.

- The program's numbers get a meaning in one function, `decode`. A bad number is answered when the command is recorded; a bad range is logged when the list runs, and only that command is left out.
- The GPU reads the program's memory after the call that used it has returned. So that memory is lent: no system call can unmap or protect it until the program gives up its last pool there. Giving one up waits for the GPU, whose results are then in the memory.
- A translated shader is cached under a hash of its code, everything else that changes the result, and a version number that a test guards. Each version has a folder of its own, with what the driver compiled. A minute after the start, a thread removes the files of all others, never while the app is in the background.

## Milestones

| | Result | Proof |
|---|---|---|
| 1 | `bogo inspect` and `bogo pack` on NSO files we built | Tests plus `llvm-objdump` |
| 2 | Two-module program (`main` calling our own `sdk`) runs under qemu and in the Android emulator | It checks its own registers, threads, memory and files |
| 3 | A window, input and audio in an app with no Java | Emulator, then a phone |
| 4 | A Maxwell shader we encoded ourselves draws a correct triangle | Pixels read back |
| 5 | A program you dumped yourself, run only on your machine | Strict-mode report of what is missing |

## Exceptions

None yet.
