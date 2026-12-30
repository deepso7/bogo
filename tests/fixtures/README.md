# Fixtures

Our own programs, built to look like Switch modules. They contain no Nintendo code, names or data.

```
bogo fixture program -o <dir>         main, sdk (LZ4-compressed NSO) and main.npdm
bogo fixture program-plain -o <dir>   the same, uncompressed
bogo fixture nro -o <dir>             main.nro and sdk.nro
```

This needs clang and `ld.lld` from the Android NDK (found through `ANDROID_HOME`), or another pair named by `BOGO_CLANG`. Run it from the project's root, or pass `--source`.

| File | Contents |
|---|---|
| `main.c` | Imports from `sdk` and the host, and checks itself |
| `sdk.c` | A library whose functions wrap system calls |
| `start.S` | The first bytes of a module, and its module header |
| `module.ld` | Three segments, with writable data at least 16 KB after text |

## Running `main`

Load both modules, bind them, then call offset 0 of `main` as a C function with no arguments. It returns 0, or the number of the first failed check in `enum check` in `main.c`.

The host must provide:

| What | Behaviour |
|---|---|
| `svc #0x0b` | `x0` is a time in nanoseconds; 0 only yields. May change `x0` and `x1`, and nothing else |
| `svc #0x1e` | Returns a counter in `x0`: never 0, never lower than before |
| `svc #0x27` | Prints `x1` bytes at `x0`. Returns 0 in `w0` |
| `tpidrro_el0` | Points to at least 0x100 bytes the program may write to |
| `tpidr_el0` | Holds whatever the program puts there |
| `cntvct_el0`, `cntpct_el0` | Not 0, and `cntvct_el0` never goes backwards |
| `bogo_host_add(a, b)` | Returns `a + b` |
| `bogo_host_call(f, v)` | Calls the guest function `f(v)`, which itself calls the host, and returns its result |
| `bogo_host_absent` | Must stay unbound, so that a missing weak symbol is seen as 0 |

## Programs that test the host

`tests/run.sh` builds and runs these. Each folder has a `main.c` and an `sdk.c`; build one by copying it, `*.h`, `start.S` and `module.ld` into a folder for `--source`. A failed check prints its line. The result is 0, or the number of the test that failed.

| Folder | What it tests |
|---|---|
| `threads` | Locks and condition variables under contention, that a waiter is marked before its lock is free, wake order, timeouts, events, cancelling, address waits, host calls and callbacks on 4 KB stacks, ending a thread inside a callback. Loops that read the clock: one that waits must sleep, and jobs with a profiler, work until a deadline and a contested spin lock must not. Each takes turns with the same loop with a call in each round, which never sleeps, and a sleep makes it lose clearly more than that, on a busy machine too |
| `jobs` | Three threads take jobs from one queue under a lock without acquire, as games have. No job may be taken twice, and the lock must have got its acquire: only a real processor can show the first, and few do. The host's argument says for how many seconds |
| `watch` | Watching memory for writes, as graphics does: that two copies of the same memory miss nothing while threads write to it and files are read into it, and that memory can stop being watched meanwhile. With 1 it jumps into watched memory, with 2 it crashes while memory is watched, and with 3 it writes to its own code. Needs `bogo_host_watch`, which only our tests get. Under Android translation we instead check that asking for the watcher leaves it off and `program` runs normally |
| `memory` | The heap, permissions, attributes, mappings, the fixed address ranges of old SDKs, queries, GetInfo and bad pointers |
| `functions` | Host functions called from both modules, callbacks between them, and files. Needs `rom` as `rom:/` and an empty `save:/` |
| `start` | Starting a program made with the SDK, at `nnMain`, a host function in place of one of the program's own, and every function of `switch.sdk` that Hades is known to call, with wrong use too. With 1 it saves until something kills it, with 2 it checks that save, and with 3 it says what the controller does. 4 saves more slowly. 5 and 6 are like 1 and 2 with a save of 22 MB and a backup of the one before. 7 and 8 measure how long a save of 22 and of 97 MB takes. 9 saves until the disk is full, which should be a small one, and 10 checks that save on the next start. 11 commits while so many files are open that it fails, and needs a place that allows only a few hundred. A number from 100 up does random work on a save, with that number as its seed |
| `audio` | `switch.audio`, with an `sdk.c` that leaves its result where the real SDK does: pace, updates and their event, stopping, both kinds of sound at once, several renderers, 32 kHz, closing and opening again, no handle left, wrong use, and Opus. With 1 it plays a tone, with 2 the result can't be found, and with 3 the SDK can't render |
| `renderer` | `switch.audren` behind `audren:u`, with an `sdk.c` that can't render and sends its messages, as SDK 0.12.14 does: waves one after the other and what the program is told of them, a loop, memory pools, stopping, 32 kHz, several renderers, closing and opening again. With 1 it plays a tone, and with 2 it wants a revision that bogo's renderer doesn't have |
| `movie` | `switch.movies`, with an `sdk.c` whose movie library works as the real one does: every picture of a VP9 and a VP8 movie, times, the end, events, stopping halfway, flushing, holding all pictures, several decoders, wrong use, and nothing left behind. With 1 it plays them until the app is closed, and with 2 and 3 it asks for video that isn't supported. The movies are our own, made by `make-movie.sh` |
| `endings` | Every way to end other than returning. The host's argument picks one |
| `crash` | The report of a crash among four threads that run, wait for a lock, get no signals and have a wrong frame pointer. With 1 and 2 it also spoils what the report needs to find them, and with 3 and 4 the program ends while the crash is reported. Needs `bogo_host_spoil`, which `bogo run --faults` and a file `faults` in the app's folder give to it and nobody else |
| `missing` | An import nobody provides, and an unknown system call |
| `bench` | The cost of one system call and one import call |
| `scene` | The Android app: pictures, touch, keys, a gamepad, sound and pausing. A small game by itself; with 1 or 2 as the host's argument it follows the steps in `tests/scene.py`, 2 with a gamepad |
| `graphics` | The GPU interface: bad arguments, one picture's exact pixels, fences, four threads at once on 4 KB stacks, a refused shader, a refused target between two pictures, and lists that are full. With 1 it shows one picture and sleeps, and with 2 it crashes while it draws: an app must give up its window all the same |
| `scene3d` | A lit island at sunset: shadows, a mirror and bloom drawn to textures, a block-linear texture with levels, blending. 0, 1 and 2 as for `scene`; 3 draws fixed moments for `tests/pictures.py` |
| `nvn` | NVN as a game uses it: functions by name, command memory from a callback in small pieces, a lit and textured picture's exact pixels, one triangle over what another texture left in the same memory, a clear of one of two layers there, a shader with a texture it can't use and doesn't, two draws that read their own target, one drawn after depth alone, more commands at once than fit in one of bogo's lists, a window, both origins. With 1 it goes on showing the picture, and with 2 it only draws that triangle again, on the far plane and just past it |
| `vulkan` | Vulkan as a game made with the SDK uses it: `nnMain`, SPIR-V, a swapchain, files, a save, a controller and sound. 0, 1 and 2 as for `scene`; 3 checks pixels, threads and rows of odd length; 4 measures |

`app.h` declares what the app adds: the picture, input and sound. `gfx.h` declares the GPU interface of `systems/switch/graphics`. `steps.h` and `music.h` are what both scenes share. `calls.h` wraps the system calls, and `sync.h` declares a mutex and condition variable made from them.

The shaders of `scene3d` are our own, in `shaders/`. `build-shaders.sh` says how they became the Maxwell code in `shaders.h`.

`load` does as much as a recorded minute of Hades did, for as many seconds as its number says: 825 Vulkan calls a frame, 16 threads, 31 pipelines and 1,450 reads a second, four buffers of sound, and three saves. Then it says how even its frames were and what the slow ones waited for. Add 1000 to have the drawing thread make the pipelines, and 2000 to draw only a corner, for emulators. What the recording doesn't say, such as which thread does what and how large files are, is a guess and marked so in its `main.c`. It gives the GPU far less to do than a game would. The thread that updates waits for each frame by reading the clock without a pause, as the game does; the run fails if the host leaves it awake for more than 1 ms and a twentieth of each wait.

`nvn/nvn.h` declares the functions of NVN that its fixture calls. The shaders are our own, compiled like those of `scene3d`.

The shaders of `vulkan` are our own GLSL, in its `shaders/`, compiled by its `build-shaders.sh`. Vulkan's headers come from the NDK.
