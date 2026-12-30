# Peanuts Native: CPU code path and runtime host

Research for a new ahead-of-time Switch 1 → native Android arm64 porter written in Blood.

- Source studied: `.repos/peanuts-native` at `f96bf82a4` (GPL-3.0-or-later, read only). Blood at `ece651d`.
- Paths such as `patch_nso.py:678` are relative to `dm/tools/`; `*.c`, `*.h` and `entry.S` to `dm/host/`; `rewriter.md`, `threads.md` and `memory.md` to `peanuts-docs/reference/`; `PORTING.md` to `peanuts-docs/development/android/`.
- **[V]** = verified: read in the code, or run here. **[D]** = stated by the project's docs or comments, not reproduced. **[I]** = inferred, or general platform knowledge.
- Not covered: graphics and shaders, input formats and packaging, and Blood feasibility tests.

## 0. Conclusions

1. It is **static, in-place binary rewriting**. There is no lifting, IR, register allocation or JIT. Nearly every game instruction runs at its original offset with its original bytes.
2. The hard part is not the rewriter's core. It is recovering `x18` jump tables, keeping exclusive sequences intact, Horizon scheduling semantics, and the wide service-level host API.
3. The game's own Nintendo `sdk` module runs natively. The host replaces named SDK functions above it and kernel SVCs below it. It is **not** an IPC-level emulator, so homebrew that speaks IPC directly would not run on it.
4. Unwind data is load-bearing. **On a module without it, the rewriter silently splits exclusive windows** (section 1.5, reproduced here).
5. No inline assembly was found in Blood's source or docs. The porter must emit its few runtime thunks as machine code, which suits a tool that already encodes AArch64.

## 1. What the rewriter changes (Q1)

### 1.1 Rewriting, not recompilation

[V] Each affected instruction becomes one `B` to a stub in an appended patch area. The stub does the equivalent work and branches back (`patch_nso.py:3-22`, `put_branch` 2252, dispatch 2258-2283). Text is never moved or resized, so offsets, function pointers, unwind tables and unaffected branches stay valid.

### 1.2 Experiment

[V] I assembled a synthetic module with the NDK's clang, wrapped it in a minimal uncompressed NSO, and ran the real `patch_nso.py --target android` on it with Capstone 5 and Python 3.13. It contains no game data. The output was disassembled but **not executed**: this machine has no arm64 device or `qemu-aarch64`.

| Original | Result |
|---|---|
| `svc #0x29` | `B` to a gate stub, which calls through slot KGATE |
| `mrs x0, tpidrro_el0` | `B` to a stub that loads slot KTLR |
| `mrs x1, tpidr_el0` / `msr tpidr_el0, x2` | stubs that load / store slot KTLS |
| `mrs x3, cntpct_el0` / `mrs x4, cntvct_el0` | gate stubs |
| `mrs x6, ctr_el0` | replaced in place by `movz x6, #4, lsl #16` (no stub) |
| `add x18, x18, #1` | stub that loads slot K18, computes in a stand-in, stores back |
| `ldxr w9; cbnz; stxr; cbnz` (unfenced lock) | `ldxr` → `ldaxr` in place; the retry goes to a yield gate |
| `ldr w13; cbz w13, .-4` (spin wait) | loop copied to a stub with a yield gate |
| `sub sp, sp, x15` | stub that rounds x15 up to 16 first |
| `mrs cntfrq_el0`, `dczid_el0`, `fpcr` | **unchanged** |
| `dc cvau`, `dc civac`, `dc zva`, `ic ivau`, `isb`, `dmb` | **unchanged** |
| `casal`, `ldaxr` / `stlxr` without x18 | **unchanged** |
| `adrp` without x18, `ret`, ordinary code | **unchanged** |

A register-read stub looks like this:

```
stur x16,[sp,#-16]
mrs  x0, tpidr_el0          ; Bionic's thread pointer
ldr  x0,[x0,#0x10]          ; TLS_SLOT_APP: this thread's slot block
adrp x16, keypage
ldr  x16,[x16,#0x10]        ; offset of the slot in the block
add  x0, x0, x16
ldr  x0,[x0]
ldur x16,[sp,#-16]
b    back
```

### 1.3 Every site class and why

| Class | Why | Evidence |
|---|---|---|
| `svc #n` | Linux ignores the immediate and would treat it as a Linux syscall | scan 1343-1370; `site_gate` |
| `tpidrro_el0` read | Horizon's thread-local region. Linux reads 0 | `PORTING.md:105-117` |
| `tpidr_el0` read / write | The guest's own TLS pointer; the real one is Bionic's | same |
| Any `x18` / `w18` use | The game compiler uses x18 as an ordinary register; Android reserves it for the shadow call stack | plain 489, sp 501, cond 522, adr/adrp 539, br table 550/572, blr 587, tail call 596 |
| `cntpct` / `cntvct` | Console tick rate, pausable guest clock | `hle.c` G_CNTPCT; `PORTING.md:138` |
| `ctr_el0` | macOS traps it. On Android this is a carry-over | 2280-2282; `rewriter.md:381` |
| `sub sp, sp, xN` | Horizon leaves EL0 stack-alignment checks off; Apple's kernel faults. One known game has the form | 512; `rewriter.md:373` |
| Unfenced `ldxr` lock | Relies on ordering that Cortex-A57 happened to give | 954-978; `threads.md:197` |
| Spin loops | Would burn a phone core | 2411-2436 |
| Named engine races | Unity 2018, Unreal 3 and Trinity ordering fixes, found by code shape | `threads.md:170-195` |
| Cuts, observation gates, frame-step edits | Game-specific, from profiles | section 4 |

[I] An Android-only design can drop the `ctr_el0` constant only after checking it. Cache-line size matters to guest cache loops, and a constant 64 is also safe on big.LITTLE.

### 1.4 Branch range, ADRP and page size

[V] A `B` reaches ±128 MB, so the patch area has four layouts (`patch_nso.py:80-96`, `rewriter.md:261-305`):

1. After the image: the normal case.
2. 32 MB **before** the base, if an appended area would start past 112 MB. One title has a 1.8 GB bss.
3. Immediately before the base with a measured gap, for text near the limit. One title has 125.3 MB of text.
4. Two areas, front and back, when the text alone exceeds the reach.

If the front area is too small, the rewriter runs itself again with a larger size (`DM_PATCH_FRONT`).

[V] `ADRP` needs no general fix because the image keeps its internal layout. Only an `adrp` *copied into* a stub is re-encoded (`window_adrp` 693). `ADRP` always works in 4 KB units, whatever the kernel's page size.

[V] The 16 KB problem is elsewhere. Horizon segments are 4 KB-aligned, but permissions apply per host page. The loader rounds the end of RX **up** to 16 KB (`loader.c:948-949`), so the start of `ro` becomes executable, and the rest of `ro` stays writable (`loader.c:919-920`).

[I] By that arithmetic, a small module whose `data` starts in the same 16 KB as the end of its text would fault on its first write. My own test module has this shape. Synthetic modules need at least 16 KB of padding there.

### 1.5 Exclusive sequences

[V] A stub that touches memory between `ldxr` and `stxr` can clear the reservation. So any `ldxr … stxr` window of up to 16 instructions that uses x18 is copied whole. The slot is loaded before the window and stored after it (`find_windows` 678-691, `site_window` 699-737). Out-of-line retry blocks get copies of their own (739-789).

**[V] Hazard found here.** Windows are searched only inside functions known from unwind data (`funcs`, 2113; `analyse_fn`, 2139). The same loop, `ldxr w18; add w18; stxr w12,w18; cbnz`, was rewritten twice:

| Module | Statistics | Result |
|---|---|---|
| No FDEs | `plain: 4`, no window | Three separate stubs, each **storing to the slot block between the load and the store-exclusive** |
| One FDE added | `plain: 1, window: 1` | One correct copied window |

Neither run gave a warning. [I] The split form is not guaranteed to make progress: some cores may retry forever. A new rewriter should find windows by a linear scan, and fail closed when an x18 site lies in an unresolved exclusive sequence.

**[V] Locks without order (December 2026).** Some programs take their own locks with `ldxr`, `cbnz`, `stxr`, `cbnz` and no barrier behind it. ARM lets a processor finish a load behind such a lock before the lock is held: a branch orders later stores, not later loads. Two threads can then take the same item of a queue. The Switch's Cortex-A57 is not known to do it. That newer cores do, and what it looks like, was found by the authors of Peanuts Native and of BOTWRecompAndroid (NOTICE) in Zelda: Breath of the Wild. Counted here, in three programs, with our own search:

| Sequences without acquire | Zelda, SDK 0.12.14 | Hades, SDK 9.3.0 | Animal Crossing, SDK 20.5.4 |
|---|---|---|---|
| Locks (test for zero, then set) in the program's own code | 275 | 0 | 1 |
| All kinds in the program's own code | 2,973 | 2 | 3,868 |
| Locks in its SDK, all to claim a slot or a key once | 17 | 19 | 6 |
| All kinds in its SDK | 144 | 157 | 234 |

The unlocks all have a `dmb` in front, but one, which is a plain store. A search for the exact four instructions finds 252 of the 275, and one can't tell from the instructions whether a counter guards something. So bogo gives acquire to every load-exclusive that has a store. Left as they are:

- `stxr` without release. What a thread wrote before it counts itself as done may be seen after the count. No lock here needs it, and the cost of `stlxr` hasn't been measured on a phone.
- A lock that is freed by a plain store without a barrier, and flags that are read or written plainly, as in double-checked initialization. Nothing in the instructions tells these from ordinary data.
- A `ldxr` that no `stxr` follows. It takes no lock, and may not be code.

### 1.6 Code versus data

- [V] Function starts come from `eh_frame_hdr`, reached through MOD0 (`nso_code.py:13-52`; `patch_nso.py:791-815`).
- [V] A data block is at least 4 KB between FDE ranges in which more than a quarter of the words do not decode (`nso_code.py:5-10`). Such blocks are skipped (`patch_nso.py:951-952`).
- [D] One .NET title starts its text with 1.7 MB of data, in which 6,858 words read as x18 instructions (`rewriter.md:347`).
- [V] Long stretches without unwind entries are split at safe points and analysed in pieces (2077-2122). [D] Without that, one 82 MB stretch took 100 GB of memory (`rewriter.md:332`).
- [V] `br x18` is the hardest case. The table's base, width and bound must be recovered, because the target is an *original* address computed in a register the guest no longer owns. About ten matchers run in order, and the last line is `assert tgt` (2151-2189). An unknown shape **stops the build**.

[I] Failing closed is right. However, a general `br x18` stub can load K18 into a scratch register and must then branch through some register it cannot restore afterwards. Table recovery exists to avoid that. A liveness proof for x16 or x17 at the target would replace many of the pattern matchers, and is worth trying early.

### 1.7 Cost of the stubs

[D] One large title has 17,181 slot references in `sdk` and 29,288 in `main` (`PORTING.md:169`). Another has 34,322 sites in `main` (`rewriter.md:298`).

[I] The key page exists because Apple's pthread key offsets are known only at run time. On Android the offsets are the constants 0, 8, 0x10 and 0x18 (`PORTING.md:126`). An Android-only porter can use immediates and drop `adrp`, `ldr` and `add` from every stub.

## 2. Output, loading and start-up (Q2)

### 2.1 Output

[V] The output is a raw memory image, `<module>.patched.bin`, not an ELF. Text tables sit beside it: `fixups` (layout and slots), `gates` (return address → kind and argument), `sites`, `cuts`, `obs`, `changed`, plus `orig.bin` (`patch_nso.py:2947-3035`).

### 2.2 Mapping

[V] `loader.c`:

1. Reserve one `PROT_NONE` arena for all start-up modules, back to back in load order, with a 1 MiB tail (828-843).
2. Map each module's part as anonymous RW and copy the file in (847-854, 921-947).
3. Install the key page and optional patches, then `mprotect` text and patch area to RX (935-951).
4. After that, only data is written. Code is never writable and executable at once.

NROs get mappings of their own (844-848). A memfd-backed arena is used only for hook-module packs (830-839).

[V] There is no SELinux workaround for the normal path. [I] It relies on Android allowing app processes to turn private anonymous memory executable (`execmem`). An ahead-of-time porter could avoid the dependency by emitting **real ELF `.so` files** that the system linker maps file-backed RX. This also shares and pages code cleanly. It needs a prototype for a huge bss, a front patch area, and modules that must stay adjacent.

### 2.3 Relocation and imports

- [V] Handles `RELATIVE`, `ABS64`, `GLOB_DAT`, `JUMP_SLOT` and `DT_RELR` (`loader.c:380-467`).
- [V] Import order: forced host table → loaded modules in load order → ordinary host table and libc passthrough → named stub. An undefined weak symbol becomes 0 (`loader.c:414-433`, `hle.c:58-94`).
- [V] There are up to 4,096 named stubs. Each logs once and returns 0 (`hle.c:10-28`).

[I] Returning 0 usually reads as success, which hides missing features. A new host should offer a strict mode that stops on the first unknown import or SVC, and use it in all tests.

### 2.4 Start-up

[V] `main.c:17-44`, on a plain pthread: thread slots → gate stack → main thread handle → `_init_libc0` → `nnosInitialize` → `_init_libc1` → `nninitInitializeSdkModule` → `SetHostArgc/Argv` → `nninitStartup` → `_init_libc2` → each module's `DT_INIT` → `nnMain`. The host does by hand what Horizon's `rtld` and the game's `Start` would do.

### 2.5 TLS and stacks

- [V] The guest never touches the real `tpidr_el0` or `x18`. Four values live in a per-thread block pointed to by Bionic's `TLS_SLOT_APP`, `[tpidr_el0 + 0x10]`, guarded by a magic number (`plat_android.c:221-249`). There is **no TLS swap** at host calls.
- [V] The guest gets an 8 KB TLS block and a 0x200-byte thread-local region, with the thread object at +0x1F8 and the thread ID at +0x110 (`thread.c:1-31`).
- [V] SVCs run on a separate 1 MB gate stack, with at most 1,024 threads. The gate saves x0-x30, q0-q31, NZCV, FPSR and FPCR (`entry.S:51-159`, `thread.c:33-60`). It finds the SVC by hashing its return address (`hle.c:106-164`).
- [V] Host functions run on the **caller's guest stack** unless registered as `HLE_FORCE_BIG`, which switches to a 512 KB host stack. [D] Guest stacks can be 4-8 KB (`memory.md:457-465`).

[I] Three simplifications for a new design:

- Switch stacks for *every* host call by default, with an opt-out for proven leaf functions.
- Have the stub load the SVC number into the gate frame, which removes the return-address hash.
- Keep the shipped rule for scratch spills (section 2.7). The first scratch register has nowhere to go except the stack, because reaching the slot block itself needs a register.

### 2.6 Address space

- [V] The guest block is reserved at `0x4000000000` with `MAP_FIXED_NOREPLACE`, moving up in 64 GiB steps on conflict. It stays under 39 bits (`plat_android.c:118-138`).
- [V] Order inside it: 256 MB offset, alias, stack, heap (`hle_svc.c:60-103`). It is usually about 5 GB. Titles with a 39-bit layout get a 64 GB alias region.
- [V] The SDK is told that pages are 4 KB (`hle_svc.c:1005`), while physical mappings are rounded to 16 KB (`memory.md:352`).
- [D] All anonymous maps in the block must use identical flags, or the kernel never merges them. One test ends with 2 maps when they match and 193 when they do not (`memory.md:626-631`).

### 2.7 Signals

- [V] SIGSEGV, SIGBUS, SIGILL, SIGTRAP, SIGABRT and SIGALRM are handled in `crash.c:303-332`. SIGURG preempts, SIGUSR2 pauses (`hle_thread.c:819-863`), and `SIGRTMIN+2` suspends (`plat_android.c:270-288`).
- [D] ART's `libsigchain` runs first and passes on faults it does not own (`PORTING.md:100`).
- [V] Stubs park registers up to 24 bytes below `sp`, or 112 for some sp forms. Linux has no red zone, so **every handler that can hit a guest thread must use `SA_ONSTACK`** (`PORTING.md:137`). This includes handlers installed by drivers and libraries.
- [D] Heap pointer tagging must be off, because host pointers reach the guest (`PORTING.md:101`).

## 3. The host API boundary (Q3)

### 3.1 Two layers

[V]

1. **SDK symbol level.** Service-facing `nn::` functions are replaced by mangled name. libc++ and most of `nn::os` stay the game's own SDK code (`hle.h:45-49`).
2. **Kernel level.** SVCs made by that SDK code are implemented on pthreads and mmap.

IPC exists only as a narrow fallback for named services whose clients a game links itself (`hle_sf.c:1-7`). It hooks the SDK's `SendSyncRequest` *function* (`hle_sf.c:141`), not the SVC.

### 3.2 Counts

| Item | Count | Status |
|---|---|---|
| Distinct names registered with `HLE`, `HLE_FORCE`, `HLE_FORCE_BIG` | 1,038 | [V] grep over `dm/host`, `dm/gfx`, `dm/peanuts`; macro-generated families are extra |
| libc passthrough entries in `hle_table.c` | about 63-75, by counting method | [V] |
| SVC numbers with a `case` | 41 | [V] |
| Named stub capacity | 4,096 | [V] |

SVCs handled: `01-12`, `16-1E`, `25-27`, `29`, `2C`, `2D`, `32-35`, `45`, and `73-75` (hook packs only). **Any other SVC logs once and returns success** (`hle_svc.c:1042-1044`). That includes `1F` ConnectToNamedPort and `21` SendSyncRequest.

Hooks by file, largest first: misc 136, offline 127, hid 109, sdk16 80, fs 77, audio 67, oe 56.

### 3.3 Smallest subsets

**(a) Freestanding test program.** Loader, `RELATIVE` relocations, the four slots, the gate, and SVCs `27` OutputDebugString and `07` ExitProcess. Add `1E` GetSystemTick, `0B` SleepThread, and `08`-`0A` for a thread test. No imports. [I]

**(b) Simple homebrew.** [I] This is a *different boundary*. Homebrew built on open toolchains contains its own runtime and talks to services through SVCs `1F`/`21`, shared memory and transfer memory. It has no `nn::` symbols to hook. It needs:

- the NRO start-up environment;
- memory: `01`-`06`, `13`-`15`, `29`;
- threads and synchronisation: `08`-`0D`, `11`, `12`, `16`-`1D`, `45`;
- real IPC: `1F`, `21`, and a session manager serving at least applet, input, file system, time and display services.

Peanuts Native cannot serve as a model for that IPC layer. Our own homebrew-like tests should therefore link a small shim library whose symbols our host provides. Real homebrew should be a separate, later decision.

**(c) Typical retail game.** [V for the mechanism, I for the grouping]

- Kernel: the 38 non-hook SVCs. `1A`-`1D`, `34`, `35` and `18` need exact semantics.
- SDK start-up: `nnosInitialize`, memory information (`29`), and thread-local region fields.
- Host symbols: applet/oe, account, file system and save data, input, audio out and renderer, time, settings, add-on content, network answers for "offline", and error or keyboard dialogs.
- Graphics: covered by another report.

I could not determine how many of the 1,038 symbols one game uses without game data. A strict-mode import listing would answer it per title.

## 4. Dependence on per-game profiles (Q4)

[V] Counts over `dm/games` (282 profiles):

| Item | Profiles | Share |
|---|---|---|
| `mem_reserve`, `mem_alias`, `modules` | 282 | 100% |
| `app_pool` | 235 | 83% |
| `aspect_plan` | 113 | 40% |
| `mem_used` | 72 | 26% |
| `patches.tsv` (code edits) | 33 | 12% |
| `address_space` | 25 | 9% |
| `patches.py` | 1 | 0.4% |

- Most memory values cluster. `app_pool` is `0xCD500000` in 215 of 235. `mem_alias` has two main values (136 and 69 profiles). `sys_resource` is 0 in 111 and 16 MB in 86.
- Most patch rows are not compatibility fixes. The `step_*` kinds, which concern frame rate, make up the largest group (502 `step_word`, 112 `step_reloc_site`). There are 391 `cut` and 237 `obs` rows.
- Engine-wide fixes have been moving from address lists into shape rules. For example, 131 cuts in one Unity 2018 game became one rule plus a count check (`threads.md:176-178`).

Examples:

- One title needs its thread-pool tidy cut out, because of a race in the game's own code (`threads.md:206`).
- One needs a recursive lock added around two device methods (`threads.md:181`).
- One needs the `core_preempt lock` setting for a boot race.

[I] Roughly nine titles in ten need configuration but no code edits. Much of that configuration could be derived from the title's own metadata: address-space type, system resource size and main stack size. This share describes *supported* games, so it understates the difficulty of unseen ones. Plan for a small, versioned profile format from the start.

## 5. What needs assembly or C (Q5)

[V] `entry.S` is 173 lines. The hand-written parts are few:

| Piece | Why a normal function cannot do it | Evidence |
|---|---|---|
| SVC gate | Must save every register, switch stacks, and preserve flags and FP state | `entry.S:53-159` |
| Named stubs | Load an index, keep x0-x8 | `entry.S:10-32` |
| Thread entry | Sets `sp` and branches | `entry.S:161-173` |
| Big-stack switch | Moves `sp`; forwards x0-x8, d0-d7 and two stack arguments | `hle_bigstack.c:45-101` |
| Per-function trampolines | Load the target into x16 before the switch | `hle.h:57-63` |
| Read `tpidr_el0` | One `mrs` | `plat_android.c:227` |
| Instruction-cache flush | `dc` / `ic` loop or compiler builtin | loader |
| Signal handlers | Ordinary C ABI, but async-signal-safe code that reads and edits `ucontext` | `crash.c`, `hle_thread.c:820` |
| Unwinding out of a thread | `pthread_exit` from inside the gate | `thread.c:36` |

**Blood today:**

- [V] A search of its `.blood`, `.md` and `.c` files found no inline assembly or naked functions.
- [V] It has `@c_fn(…, signal_safe: true)` for signal handlers, C function addresses as `CFn<F>`, raw pointers behind `std.Unsafe`, all five atomic orderings, and an `aarch64-unknown-linux-android28` target with `cdylib` output (`docs/targets.md:30`, `docs/guide/ffi.md`, `std/sync/atomic.blood:5`).
- [V] Its docs say shared callees of a signal handler are not checked for signal safety (`references/traps.md`).
- [V] It can compile C sources through `Link.c_sources`, but that would break the "all Blood" goal.

**[I] Recommendation:** treat all of the first six rows as *output of the porter*. The Blood encoder writes these thunks into a runtime code section of the generated library, with exported symbols that take or return C-ABI pointers. No assembler or C file is needed, and the encoder's tests cover the thunks too.

Two risks remain:

- Blood's trap handling uses `longjmp` (V, `references/traps.md`). A trap must never unwind across guest frames.
- Any per-thread runtime state must work on threads whose `sp` is a guest stack.

## 6. The hardest problems and evident bugs (Q6)

Ranked by how much they should shape the design. Symptoms and causes are **[D]** unless marked.

1. **Horizon scheduling on parallel pthreads.** Horizon runs one thread per core, strictly by priority. Games depend on that: a waker pinned to a core does not continue until the higher-priority thread it woke blocks. Bugs: freed objects read, black screens, stuck loads (`threads.md:58-73`). The fix grew into handoff epochs, an optional core lock and preemption signals (`hle_thread.c:60-140`). It is still described as cooperative, "not a complete asynchronous guest scheduler".
2. **Weak memory ordering.** Code that worked on Cortex-A57 fails on stronger out-of-order cores: unfenced lock acquires, Dekker handshakes, a store followed by `ldar` (`threads.md:170-204`). These appear as rare hangs. A shape-based pass should exist from the first release.
3. **`br x18` jump tables.** `rewriter.md` has 20 entries on jump tables and other indirect uses of x18 (lines 56-222), mostly forms that stopped the rewrite of a real game.
4. **Exclusive windows.** Bugs: exits emitted in the wrong order, so a successful store took the failure path (82 windows in one game); windows spanning two sequences; branches into a window; `adrp` inside one (`rewriter.md:223-258`). The missing-unwind case in section 1.5 is still present **[V]**.
5. **Garbage collectors.** They need truly paused threads, complete register contexts, and *unmodified memory below `sp`* during an SVC. The original gate wrote its frame there, and live objects were freed (`threads.md:44-57`).
6. **Memory layout.** Address-region sizing, alignment and system-resource answers differ by SDK and engine. This is the largest source of profile keys (`memory.md:105-340`).
7. **`vm.max_map_count`.** Split mappings reach about 65,530 during long sessions, and then drivers fail (`memory.md:562-633`).
8. **Small guest stacks.** Host code overflowed 4-8 KB stacks (`memory.md:457-465`).
9. **Lock handoff latency.** Condition-variable wake-ups cost 200-350 ms stutters in one title with 1,500-2,500 lock SVCs a second (`threads.md:231-236`).
10. **Data in text and huge functions without unwind data** (`rewriter.md:332-361`).
11. **Small ABI and platform traps:** SDK 22 reading the thread ID at +0x110 (`threads.md:223`), non-UTF-8 thread names aborting ART on some phones (`threads.md:147`), 8-byte malloc alignment on one device (`memory.md:321`), and disassembler register aliases (`rewriter.md:169`).

## 7. Proposed modules and milestones (Q7)

All of this section is a proposal **[I]**.

### 7.1 Modules

| Module | Side | Job |
|---|---|---|
| `a64.decode`, `a64.encode` | build | Typed decoder and encoder for the needed subset; every other word is "opaque, moved by nobody" |
| `image` | build | Neutral module image: segments, dynamic table, symbols, unwind ranges |
| `analyse` | build | Site scan, exclusive windows, jump tables, data ranges, liveness |
| `rewrite` | build | Stub templates, patch-area layout, reach solving |
| `thunks` | build | Gate, thread entry, stack switch and import stubs, as encoded bytes |
| `emit` | build | Output container (raw image first, ELF `.so` if the prototype holds) and tables |
| `verify` | build | Re-decode the output; every changed word must belong to a known site |
| `rt.map`, `rt.link` | device | Mapping, permissions, relocation, binding |
| `rt.thread`, `rt.sync`, `rt.mem` | device | SVCs on pthreads, futexes and mmap |
| `rt.fault` | device | Signals, crash report, pause and context |
| `hle.*` | device | Host symbols by service |
| `profile` | both | Versioned per-title configuration |

### 7.2 Design rules drawn from the findings

- Fail closed: an unknown jump table, an unresolved exclusive sequence or an undecodable word inside a known function stops the build.
- Find exclusive windows without relying on unwind data.
- Use fixed slot offsets in stubs; no key page.
- Never write below the guest's `sp` beyond a small documented spill area. Require `SA_ONSTACK` everywhere.
- Run host calls on a host stack by default.
- Unknown imports and SVCs are fatal in strict mode, and logged with an explicit error result otherwise.
- Use one constant for the flags of all guest-block mappings.
- Test on both 4 KB and 16 KB page hosts.

### 7.3 Milestones

Every test module is our own AArch64 assembly or C, built with the NDK's clang and wrapped by our own packer. "Differential" means running the original and rewritten sequences and comparing registers and memory.

| # | Deliverable | Concrete test |
|---|---|---|
| M0 | Decoder and encoder | Assemble a corpus with clang; decode → encode gives identical words, and fields match `llvm-objdump` |
| M1 | Rewriter for `svc`, TLS, counters, plain x18 | The module from section 1.2: exact expected set of changed words, all others identical |
| M2 | Loader, slots, gate, thunks | A module fills x0-x30 and q0-q31 with patterns, makes an SVC, and checks all registers, NZCV, FPCR and 256 bytes below `sp` (minus the documented spill) |
| M3 | Control flow | Compiled C `switch` statements with x18 forced as index, base and target; every case hit; one deliberately opaque table must be **refused** |
| M4 | Exclusives | Eight threads increment one counter through windows that use x18, with and without unwind entries; exact total, and no store inside any emitted window |
| M5 | Reach | Synthetic modules with 100 MB, 126 MB and 140 MB of text and a 2 GB bss; each branch checked, sites at both ends executed |
| M6 | Relocations and imports | Two modules with `RELATIVE`, `ABS64`, `GLOB_DAT`, `JUMP_SLOT`, `RELR`, a weak undefined and a duplicate symbol |
| M7 | Threads and synchronisation | Mutex, condition variable and address-arbiter stress; timeouts; a same-core priority handoff with the woken pthread delayed by 1 ms and 20 ms, as `t_preempt.c` does |
| M8 | Signals, pause, context | A thread holds known values only in registers and below `sp`; a second pauses it and reads them; random signals during stub-heavy loops change nothing |
| M9 | Memory SVCs | Map, unmap, shrink and query sequences against a model; map count stays bounded over 10,000 rounds |
| M10 | Ordering pass | Lock, Dekker and release/`ldar` litmus tests on a real phone, before and after the pass |
| M11 | Host services | A C program against our own shim symbols: files, input, time and audio, with 4 KB thread stacks |
| M12 | First user-supplied title | Strict-mode import and SVC report, run locally by the owner; nothing from it enters the repository |

M0, M1, M3 and M5's static checks need no device. M2 onward needs arm64 execution. **This machine currently has neither `qemu-aarch64` nor an arm64 device.** QEMU user mode would cover most of M2-M9. M10 needs real hardware, because emulation does not reproduce weak ordering faithfully.

Peanuts Native has useful precedents for tests without game data: `test_exclusive_window.py`, `test_acquire_lock.py`, `test_nro_header.py`, `t_svc_memory.c`, `t_condvar.c`, `t_preempt.c` and `t_bigstack.c`. Its launcher was also run with a made-up pack (`PORTING.md:171`).

## 8. Open questions

- Will Android's linker accept generated `.so` files with a multi-gigabyte bss and code before the nominal base?
- How often is x16 or x17 provably dead at a `br x18` target in real modules?
- Does Blood's Android `cdylib` runtime work on threads running on foreign stacks, and can its traps be made to abort instead of unwinding?
- Does `cntfrq_el0` (left native) disagree with the 19.2 MHz guest clock on phones with another counter rate? The host answers 19.2 MHz whatever the phone reports, so any game that reads the register directly would be wrong there.
- Licensing: Peanuts Native is GPL-3.0-or-later. Copying its code or closely translating it carries that licence. Decide this before anyone ports a routine.
