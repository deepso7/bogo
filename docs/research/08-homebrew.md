# Homebrew for the Switch

Which programs of other people bogo can run, what they ask of the system, and how to answer. Written on
2026-12-23 from libnx 4.12.0 (commit `7644c9b`, ISC), switchbrew.org's pages on IPC and on each service, and
the sources of the programs below.

## How a homebrew program starts

An NRO is one module: code, constants, data and, behind the image, an icon and a RomFS with files. `crt0`
finds its own `MOD0`, relocates itself, and tells two ways of starting apart:

| | x0 | x1 |
| --- | --- | --- |
| started by a homebrew loader | the loader's list of services, handles and paths | -1 |
| started as an NSO by the system | 0 | the first thread's handle |

A loader's list can replace services and carries `argv`. The other start needs nothing that bogo doesn't
already do for every program, so we use it. It has two effects:

- `romfsInit` doesn't read the NRO file but asks `fsp-srv` for the program's own files (command 200).
- Leaving `main` ends in `ISelfController.Exit`, not in a jump back to the loader.

libnx asks `set:sys` for the system's version and takes other paths for newer ones. We answer 5.1.0: later
versions add shared memory for the clock (6.0), more of the applet services (7.0), a second message format
for `sm` (12.0) and file attributes (16.0), all of which do the same things in another way.

## What a program asks for

Before `main`, libnx opens these, in this order, and aborts if any but `set:sys` fails:

| Service | Used for | Commands seen |
| --- | --- | --- |
| `sm:` | finding the others | register, get service |
| `set:sys` | the version | 4 |
| `apm` | docked or handheld | the session, performance mode |
| `appletOE` | focus, messages, exit, the window's owner | about 20, on 8 interfaces |
| `hid` | shared memory with buttons and sticks | the memory, activation, which controllers |
| `time:u` | the date | 4 clocks and the time zone |
| `fsp-srv` | the SD card | open, read, write, list |

What a program then uses:

| Service | Used for |
| --- | --- |
| `vi:m` or `vi:u` | the display, a layer, and a binder that passes Android's `IGraphicBufferProducer` parcels |
| `nvdrv` | `nvmap`, which gives picture memory a number. A program that draws itself needs nothing else of it |
| `audout:u` | a queue of 48 kHz stereo buffers |
| `audren:u` | a mixer with its own command lists. SDL2 uses it; none of our programs does |

## Messages or functions

| | Answer messages | Replace libnx's functions |
| --- | --- | --- |
| What must be found | nothing: a message goes through system call `0x21` | every function in a static binary, by pattern, for each version of libnx and each compiler |
| What must be written | about 100 commands on 25 interfaces | about 150 functions, and libnx's own state with them |
| Works for | libnx, and every other library that uses the services | only what the patterns know |
| Cost | a system call and a copy, some 10 µs. A game sends about 10 a frame | none |

Homebrew has no imports: libnx is linked in and has no names left. **We answer messages.** This is also where
games made with Nintendo's SDK meet the system, so what is written here isn't only for homebrew. It doesn't
replace [the function approach for the SDK](05-real-code.md): there names exist, and one call into the
graphics API is worth hundreds of messages.

Everything in a message is chosen by the program. So sizes and offsets are checked before anything is read,
every address goes through the host's `can_read` and `can_write`, and a command nobody has written stops the
run with its number.

## Graphics

| Way to draw | Who uses it | What bogo needs |
| --- | --- | --- |
| The CPU writes a framebuffer | libnx's console and `framebuffer.c`, some ports | block-linear pictures: `systems/switch/textures` has the layout |
| OpenGL through Mesa's nouveau | devkitPro's SDL2, most ports, RetroArch | the GPU itself |
| deko3d | newer homebrew, hbmenu | the GPU itself |

GPU homebrew is **far away**. Mesa and deko3d are static libraries that write the Maxwell GPU's own command
stream and hand it to `/dev/nvhost-gpu`. Running them needs address spaces (`nvhost-as-gpu`), channels and
sync points, a decoder of the command stream, the 3D, copy and inline-memory engines with their registers,
tracking of memory that the program changes, and shaders made at run time. We have two parts: the shader
translator, which would also have to run on the device, and the texture layouts. The rest is a GPU emulator,
which bogo is built to do without: games that call NVN are caught one level higher, at the API. deko3d has a
C API of a similar level, but it is linked statically without names. A port that is built from source could be
linked against a deko3d or SDL2 of ours instead; that would be a port, not this program running.

So we start with programs that draw with the CPU.

## Programs

From GitHub searches for libnx programs with `framebufferCreate`, read one by one.

| Program | Licence | Draws with | Sound | Data | |
| --- | --- | --- | --- | --- | --- |
| [switch-examples](https://github.com/switchbrew/switch-examples) `6697868`: `hello-world`, `simplegfx`, `read-controls`, `playtone`, `touch-screen`, `barrier` | none given | console, framebuffer | `audout` | none | **chosen** |
| [IZDOOM](https://github.com/byizmysh/IZDOOM) `6ff8dbc` | GPL-2.0 | 1280×720 framebuffer, widescreen | effects and OPL music through `audout` | Doom's shareware episode | **chosen** |
| [nxquake](https://github.com/fgsfdsfgs/nxquake) `fb7287f` | GPL-2.0 | OpenGL; the software renderer has no video file | `audout` | LibreQuake would do | needs the GPU |
| [doomswitch](https://github.com/samar-01/doomswitch) `177af05` | GPL-2.0 | framebuffer | none | any WAD | needs sockets, no sound |
| programs with SDL2 | many | devkitPro's SDL2 2.28 has only an OpenGL ES back end, even for `SDL_Surface` windows | `audren` | | needs the GPU |

switch-examples has no licence file; we only run it and copy nothing.

IZDOOM is id Software's Doom with a file of its own for libnx: sticks and triggers, menus for a
handheld, saves on the SD card. `doom1.wad`, the shareware episode, may be passed on freely: its repository
includes John Carmack's mail about that in `LICENSES/DOOM1-SHAREWARE.txt`. The project now targets the
Switch 2 with another library, libounce. Our recipe takes its sources and its preparation of the data
unchanged, and builds them with libnx for the first Switch's processor. `native/switch.c` still supports that.

`tests/homebrew` fetches and builds all seven at these commits. Neither sources nor programs are kept here.

All seven run, in `bogo run` under qemu and in the app:

    tests/homebrew/fetch.sh FOLDER && tests/homebrew/build.sh FOLDER && tests/homebrew/run.sh FOLDER

`tests/homebrew/doom.sh SERIAL FOLDER` installs Doom on a device as an app of its own, to be played.

### IZDOOM's crash at the end

Leaving IZDOOM by its menu crashed in `_lseek_r`, at address `0x30`. That is the game's bug. It calls
`romfsExit()` while its WAD file is still open. That takes the RomFS out of newlib's table of devices. `exit`
then closes all open files, and newlib calls through the empty place in the table. The same steps in a program
of 30 lines crash in bogo at the same address, and don't if the file is closed first. They do exactly the same
in a plain arm64 Linux program with devkitPro's newlib under qemu, with nothing of bogo in it. So `build.py`
leaves that one call out: the system closes everything anyway.

### The other examples

We also tried the rest of switch-examples that don't need the GPU, once each. `barrier`, `user_events`,
`user_timers`, `sdmc`, `time` and `vt52-demo` run and show the right thing. `romfs` was
tried only without its files, and `exception-handler` crashes on purpose, but bogo doesn't call its handler. The
others stop with the name of what is missing:

| Missing | Example |
| --- | --- |
| `audren:u`, the sound mixer | `audren-simple` |
| `audin:u`, `hwopus` | `echo`, `hwopus-decoder` |
| `hid` 66 and 203: motion, vibration | `sixaxis`, `vibration` |
| `hid:dbg` | `abstracted-pad` |
| `acc:u0`, `set`, `pl:u`, `psm`, `ns:am2`, `pctl:a` | accounts, language, shared font, battery and others |
| `fsp-srv` 61 | `save` |
| system call `0x4B` | `jit` |
| commands of the applet services | `light-sensor`, `lockexit`, `recording`, `screenshot-overlay` |

`audren` is the one most ports would need, but nearly all of those need the GPU too.

![Doom in bogo](../../tests/homebrew/doom.png)
