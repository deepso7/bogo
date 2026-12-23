# x86-64 Windows programs to ARM64, ahead of time

An experiment, for reference only. It translates a small PE64 program to ARM64 before it runs, then runs the original on this machine and the translation under qemu, and compares them. What it means for the project is in `docs/research/06-windows.md`.

```
run.sh [RANDOM_CASES] [SEED]
```

This builds everything in a temporary folder, runs the three programs in `programs/` at `-O1`, `-O2`, `-O3` and `-Os`, then random single instructions. The header of `run.sh` lists the tools it needs.

| File | Job |
|---|---|
| `x86/pe.blood` | Reads PE64 files; writes the small ones the random tests use |
| `x86/decode.blood` | x86-64 decoder, and which flags each instruction reads, writes and defines |
| `x86/flow.blood` | Finds code, jump tables, and which flags are needed where |
| `x86/translate.blood`, `x86/vector.blood` | Integer and SSE2 instructions |
| `x86/emit.blood` | Lays out blocks, calls, returns and the way into the host |
| `x86/arm.blood` | ARM64 encodings that `pkg/a64` lacks |
| `x86/image.blood` | The translated file |
| `x86/host.blood` | Loads both forms and provides five `kernel32` functions |
| `x86/cases.blood` | Random instructions, and the comparison |
| `x86/survey.blood` | Compares the decoder with `llvm-objdump` on a larger program |

`x86 measure FILE.exe` translates what it can find of a larger program and reports sizes. It never runs or keeps the result.

## What it doesn't do

It refuses, naming the offset: x87, MMX, SSE3 and later, AVX, `gs:`, `cpuid`, `std`, thread-local callbacks, 32-bit programs, and flags from `shld` and `shrd`. It has no threads, exceptions or stack unwinding.

These differences from a real x86 processor are known and not refused:

- **Memory order:** loads and stores are plain, unless `ordered` is given. `ordered` stops with a bus error on some unaligned accesses.
- **NaN:** an invalid operation gives a NaN with the other sign, and of two NaNs the other may be kept.
- **Flags across calls:** they are assumed dead, as in the Windows calling convention. The adjust flag isn't kept.
- **Denormals:** they are kept, which is the default. Programs that change this with `ldmxcsr` are refused.
- **Unknown jumps:** a computed jump to code that wasn't found stops the program with status 70.
