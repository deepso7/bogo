# The rewriter on real programs

Measured 2026-12-23 with `tests/real-code/run.sh`, which fetches pinned sources, builds them in a container and repeats everything about open source programs below. One commercial game, the user's own copy of Hades, was measured on 2026-12-24; nothing of its content is here.

## Verdict

- **Every program was accepted: 85 console programs, 210 MB of code, as NRO and as NSO.** `verify` passes on all of them, and so do 36 Linux programs compiled normally.
- **All six modules of Hades are accepted too**, after two gaps in `verify` were closed. The rewrite itself was right before.
- **A real game does jump through x18: 26 times in Hades.** Our open source programs never do, whether built with devkitPro's GCC 15, Debian's GCC 12 or clang 19. So following such jumps, the hardest part of the rewriter, is needed.
- **One real defect, since fixed: a data word in every libnx program was patched as if it were code.** The cause was in `systems/switch/formats`, described below.
- **Time and memory are no concern.** ScummVM, 87 MB of code, is rewritten in 0.4 s and verified in 0.9 s.
- **Not shown here:** that a game compiled with Nintendo's SDK behaves the same throughout, or anything about memory ordering and caches. None of these measurements ran on arm64 hardware. Hades, rewritten, does reach its title screen on the KONKR.

## Results

Text in MB, generated code and memory in KB and MB, times in ms on a busy 8-core x86 server. `Svc`, `Tpidrro` and `Counter` are the other kinds of site. All were accepted and verified; none has a jump through x18. The NSO of each program gives the same counts.

| Program | Text | x18 | Svc | Tpidrro | Counter | Code KB | Rewrite ms | Verify ms | Memory MB | `bogo pack` s | its memory MB |
|---|---|---|---|---|---|---|---|---|---|---|---|
| homebrew/scummvm | 87.5 | 65,639 | 30 | 311 | 18 | 1,731 | 384 | 870 | 265 | 1.65 | 414 |
| libraries/ffmpeg | 14.8 | 39,784 | 127 | 757 | 17 | 1,056 | 91 | 236 | 62 | 0.32 | 107 |
| libraries/games | 9.0 | 7,733 | 127 | 802 | 20 | 224 | 36 | 76 | 36 | 0.15 | 50 |
| homebrew/JKSV | 7.4 | 8,754 | 30 | 355 | 18 | 239 | 42 | 68 | 30 | 0.13 | 42 |
| libraries/mesa | 6.3 | 2,220 | 127 | 781 | 17 | 77 | 29 | 81 | 35 | 0.12 | 47 |
| libraries/mupdf | 3.8 | 2,688 | 127 | 546 | 17 | 84 | 38 | 42 | 98 | 0.29 | 147 |
| libraries/text | 3.6 | 1,421 | 127 | 733 | 17 | 55 | 15 | 50 | 17 | 0.06 | 24 |
| homebrew/Checkpoint | 3.5 | 1,550 | 31 | 368 | 24 | 49 | 16 | 46 | 15 | 0.06 | 21 |
| libraries/media | 3.3 | 9,586 | 127 | 546 | 17 | 263 | 20 | 42 | 19 | 0.07 | 27 |
| libraries/archives | 2.8 | 4,585 | 127 | 718 | 17 | 136 | 24 | 54 | 11 | 0.05 | 16 |
| clang-O2/bullet | 2.5 | 1,800 | 127 | 546 | 17 | 63 | 8 | 21 | 10 | 0.04 | 15 |
| libraries/runtime | 2.2 | 337 | 127 | 2,307 | 33 | 52 | 12 | 21 | 11 | 0.03 | 15 |
| clang-Os/bullet | 2.1 | 659 | 127 | 546 | 17 | 32 | 12 | 40 | 9 | 0.04 | 13 |
| homebrew/nx-hbmenu | 1.8 | 1,370 | 29 | 244 | 17 | 41 | 8 | 16 | 8 | 0.04 | 12 |
| clang-O2/sqlite | 1.5 | 1,056 | 127 | 546 | 17 | 43 | 11 | 13 | 7 | 0.03 | 9 |
| libraries/net | 1.4 | 864 | 127 | 735 | 18 | 40 | 8 | 12 | 7 | 0.02 | 11 |
| clang-O2/compression | 1.3 | 6,730 | 127 | 718 | 17 | 194 | 12 | 18 | 7 | 0.03 | 10 |
| clang-Os/compression | 1.1 | 5,107 | 127 | 718 | 17 | 151 | 5 | 38 | 7 | 0.03 | 10 |
| clang-Os/sqlite | 1.1 | 276 | 127 | 546 | 17 | 22 | 4 | 12 | 7 | 0.02 | 8 |
| clang-O2/lua | 0.7 | 185 | 127 | 546 | 17 | 20 | 3 | 13 | 7 | 0.02 | 6 |
| clang-Os/lua | 0.6 | 41 | 127 | 546 | 17 | 16 | 2 | 7 | 7 | 0.01 | 5 |
| 64 examples together | 52.3 | 32,329 | | | | 1,163 | | | | | |

The groups under `libraries` are devkitPro's prebuilt libraries linked whole, so that all their code is measured. They are never run.

`bogo inspect` reads all 170 files. `bogo pack` accepts all but `sysmodule`, whose text and data share a 16 KB page. That limit is the packer's, not the rewriter's.

### Checked with another decoder

`check.py` compares the result with what llvm-objdump makes of the same bytes: every instruction that needs a stub has one, no other word changed, and the generated code uses neither x18 nor an unknown instruction. nx-hbmenu, Checkpoint, JKSV, ScummVM and the FFmpeg group: 28.8 million words, none wrong.

`data-in-text.py` uses the compiler's own marks to find data that was treated as code. In every console program it found one word, the defect below, since fixed, and in the Linux programs none.

### Measured again after the change for Hades

On 2026-12-24 `measure` and `check` ran again with the changed `verify`, on everything except ScummVM, which is too large to build beside other work. All 84 console programs are accepted, as NRO and as NSO, and so are the 36 Linux programs compiled normally. Of the 11 in `clang-O2-jumps`, the same 2 are refused as before. Site counts are as in the table, less the one false `X18` site described below. The slowest, the FFmpeg group, takes 0.21 s to rewrite and 0.29 s to verify on a busy machine.

`check.py` on nx-hbmenu, Checkpoint, JKSV and the FFmpeg group: 6.9 million words, none wrong, and `data-in-text.py` no longer finds any data treated as code. The programs were not run again under qemu, because `rewrite` itself didn't change.

## Hades

The base version, build 34817. Units as above; `survey measure` runs every step in one process, so its memory covers them all.

| Module | Text | x18 | Jumps through x18 | Other sites | Code KB | Rewrite ms | Verify ms | Memory MB |
|---|---|---|---|---|---|---|---|---|
| main | 6.6 | 5,159 | 7 | 122 | 171 | 46 | 75 | 27 |
| sdk | 5.5 | 11,176 | 5 | 167 | 311 | 35 | 73 | 54 |
| subsdk0 | 0.4 | 234 | 0 | 0 | 13 | 1 | 3 | 7 |
| subsdk1 | 16.7 | 10,763 | 12 | 0 | 312 | 112 | 302 | 77 |
| rtld | 0.006 | 0 | 0 | 4 | 1.5 | <1 | <1 | 2 |
| EOSSDK-Switch-Shipping.nro | 11.5 | 11,838 | 2 | 10 | 344 | 364 | 161 | 50 |

`check.py` finds nothing wrong in any of them: 10.2 million words, 39,473 sites.

`verify` first rejected 3 of the 7 jumps in `main`, in two functions. All three are ordinary: a `switch` inside a loop, with a table of bytes and a check of the index before it. `rewrite` had found the right targets, but `verify` couldn't show it. Two general causes, both fixed:

- **A bound was lost in a long loop.** When a value keeps changing from turn to turn, `verify` gives up on following it exactly, or it would never finish. It gave up the upper bound entirely, and with it that the upper half of the register is zero. Now it falls back to "fits in 32 bits" first.
- **A way that can't be taken was followed.** Where the only index known so far fails the check, control never reaches the table. `verify` went there anyway, with an index it knew nothing about, and read a jump to any of 256 places. Now it leaves that way out until a value arrives that can take it.

Nothing is skipped, and neither change knows about Hades. Both shapes are in `tests-exec/shapes.s` and `rewrite_tests.blood`, written by us, together with near misses that must still be refused: a check that lets one index too many through, no check, the wrong side of it, and a check of only half the register that is used.

## Running it

Linux programs, built as static PIEs, run under qemu as a Cortex-A57, original against rewritten. Output, files and exit status must match. The rewritten form includes the whole C library.

| Built with | Programs | Text MB | Jumps through x18 | Commands with equal results |
|---|---|---|---|---|
| gcc-O2 | 12 | 17.1 | 0 | 37 |
| clang-O2 | 13 | 22.6 | 0 | 38 |
| clang-Os | 11 | 11.1 | 0 | 36 |
| clang-O2-jumps | 11 | 12.7 | 250 | 33 (3 more need the two refused programs) |

The programs' own tests are used where they have them: Lua, QuickJS, zstd's fuzzer, box2d, Jolt Physics (513,072 assertions), nlohmann/json, SQLite's speedtest1. box2d and json-tests exit with a failure of their own in this setup, in the original too, and the same one.

In `clang-O2-jumps` every `switch` and computed jump goes through x18 (`glue/jumps-through-x18.sh`), so that the analysis meets real code.

## The defect: the module header is longer than we thought

Fixed after these measurements: `describe.blood` now marks libnx's records too. The `X18` counts above are one too high for each console program. Checked on nx-hbmenu's own v3.6.1 release, whose records are now left alone.

`describe.blood` marked 0x1C bytes of the MOD0 header as data. libnx adds three records after them, starting with the tags `LNY0`, `LNY1` and `LNY2`. The tag `LNY1`, read as an instruction, uses x18, and was replaced by a branch in all 85 programs:

```
118: 4c 4e 59 31    "LNY1", or adds w12, w18, #1619, lsl #12
```

libnx looks for that tag when a program starts (nx-hbmenu, `__nx_dynamic`):

```
ldr   w1, [x8, #0x28]
mov   w0, #0x4e4c
movk  w0, #0x3159, lsl #16
cmp   w1, w0
b.ne  return
...
bl    svcSetMemoryPermission
```

When it doesn't match, libnx silently leaves the relocated data writable. Programs keep working, but not as on the console.

The rewriter can't tell this word from an instruction, so whoever reads the format must say so. Newer SDKs may write a longer MOD0. Nothing states its length, so any extra fields are still read as code.

## Refusals

Ordinary code: none, before or after this work.

With every jump sent through x18, 4 of 11 programs were refused, each for one jump. Now 2 are, both for the same SQLite function. Counting every computed jump in a program as if it went through x18, the C library's included:

| Program | Jumps | Refused before | Now |
|---|---|---|---|
| lua, clang | 117 | 54 | 21 |
| sqlite3, clang | 309 | 54 | 22 |
| quickjs, clang | 197 | 54 | 21 |
| sqlite3, GCC | 242 | 63 | 31 |
| zstd, GCC | 118 | 55 | 23 |

Fixed, each with tests in `pkg/rewrite`:

- **Jumps to labels kept in memory**, as in an interpreter or `printf`. Only labels whose address is taken can be reached, so it is enough to know what those read.
- **`csel` between two targets.** Both are followed.
- **An index loaded from a table and then checked.** `rewrite` accepted it, and `verify` did not follow the check.
- **`verify` could run forever** on some loops with several switches, as in Lua's `sort` built with GCC. No accepted program hit this.

### What is still refused

A call that never returns. The index is checked, but `abort` looks as if it could come back, and then the index is unknown (GCC, QuickJS):

```
b.ls  1f
bl    abort
1: ldrh  w0, [x21, w0, uxtw #1]
adr   x1, 2f
add   x0, x1, w0, sxth #2
br    x0
```

A pointer that spent a call on the stack. Nothing shows that the called function left the slot alone (clang, SQLite's `updateMapping`):

```
str   x4, [sp, #8]
bl    nodeRelease
ldr   x4, [sp, #8]
...
br    x4
```

A pointer called in the middle of a function that has not put everything back, as in glibc's `_init` and `_dl_runtime_resolve`. Something could still rely on x16 or x17.

All three could only be accepted by assuming something the code doesn't show.

## Large functions and many switches

- `verify` on 50 MB with 12,208 switches takes 3.5 s, down from 7. It now copies its state only where a branch tells it something.
- One function's cost grows with its size and its number of switches: with switches of about a thousand cases each, 34 KB with 6 takes 0.9 s and 113 KB with 24 takes 5.1 s.
- Functions over 1 MB with a jump through x18 are refused. The largest function in the corpus is 272 KB, a test, and the largest in a console program is 101 KB, so the limit stays.

## Versions and licences

The sources are fetched, never copied into this repository.

| Source | Version | Licence |
|---|---|---|
| switch-examples | v20260201 | see each example; no licence file at the top |
| nx-hbmenu | v3.6.1 | ISC |
| Checkpoint | v5.3.0 | GPL-3.0 |
| JKSV | 12/02/2025 | GPL-3.0 |
| ScummVM | v2026.4.0 | GPL-3.0 |
| SQLite | 3.51.0 | public domain |
| Lua | v5.5.1 | MIT |
| zlib, Bullet | v1.3.2, 3.25 | zlib |
| zstd | v1.5.7 | BSD-3-Clause or GPL-2.0 |
| Brotli, box2d, Jolt Physics, nlohmann/json | v1.2.0, v3.2.0, v5.6.0, v3.12.0 | MIT |
| QuickJS | commit 6daaa0f | MIT |

Exact commits are in `tests/real-code/fetch.sh`. The console libraries come from the devkitPro image pinned in `tests/real-code/Dockerfile`: devkitA64 r29.2, libnx 4.12.0, FFmpeg 7.1, Mesa 20.1.0, MuPDF 1.17.0 (AGPL-3.0), SDL 2.28.5 and others, each under its own licence.
