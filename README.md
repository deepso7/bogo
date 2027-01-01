# bogo

A Switch game's code is already ARM64. So is your phone. bogo doesn't emulate the processor.

bogo is an experimental native porter. It takes a Switch 1 program you own, prepares its code ahead of time, and runs it directly on Android arm64. It works on real hardware today: Hades (base version) runs at 60 frames a second at 1080p in the menu and a short play session, and shareware Doom runs at 35. It is also very early. Only one commercial game and one real device have been tested so far.

![bogo's own 3D demo](docs/images/scene3d.png)

## How it works

Because the instructions already speak the phone's language, bogo does not translate or interpret game code at run time. It patches the code ahead of time, replacing only the few instructions that cannot run as they are on Android:

- System calls
- Uses of the `x18` register, which Android reserves
- Thread pointer and counter reads

After patching, a separate check has to prove that the result is safe. If it cannot, bogo refuses the program and reports where it failed.

Keeping the game's code means replacing what is around it: system calls, files and saves, controllers, vibration, sound, graphics, and one offline user. Games that use Vulkan have their calls passed on to the device's own driver. For games that use NVN, Nintendo's graphics library, there is an early replacement that translates shaders at run time. No game has used it yet.

Shared code knows nothing about any one system. Everything about the Switch lives in `systems/switch/`. Windows games are an idea for later; nothing is started.

bogo is written almost entirely in [Blood](https://github.com/anomalyco/blood), a young, pre-alpha language, and doubles as a test of how far Blood can go. The Android app has no Java.

## What works today

| Program | Status |
| --- | --- |
| Hades (base version) | Starts, plays, saves, and loads on a KONKR Pocket FIT (Snapdragon G3 Gen 3, Android 14) at 60 frames a second at 1080p, in the menu and a short play session. Long sessions have not been tested. Only commercial game tried so far. |
| Doom (IZDOOM homebrew, shareware episode) | Playable with sound, controller, and saves at its normal 35 frames a second on the same device. |
| libnx homebrew (CPU-rendered) | 84 console programs pass patching and the check. The example programs that were run gave the right results within what bogo supports. |
| bogo's own 3D demo | 60 frames a second at 1080p on the same device. |

![Doom running in bogo](tests/homebrew/doom.png)

## What doesn't

- One real device tested. One commercial game tested.
- No game has run through the NVN layer; features are missing.
- Homebrew that drives the GPU directly (SDL2 with OpenGL, deko3d) doesn't run.
- No online play. The network always looks switched off.
- Games show Switch button names. Buttons go by position: the right face button is A, and the bottom one is B.
- Some system functions are stand-ins that do nothing; each says so once in the log.

## What you need

bogo has no games and no keys, and it can't decrypt anything. It only takes files you extracted yourself from games you own.

- **Device**: An arm64 Android device with Vulkan. Only Android 14 on the KONKR Pocket FIT has been tested.
- **Build host (Linux)**: Blood 0.0.19, the Android SDK and NDK, clang 19 or newer, and Python 3.
- **Game files**: An `exefs` folder and a `romfs` folder, already decrypted, extracted from a game you own.

## Usage

Build the command line tool, inspect a game, pack it, and install it to a device:

```sh
blood build bogo.main --release -o bogo-cli
./bogo-cli inspect EXEFS
./bogo-cli pack EXEFS ROMFS -o GAME
apps/android/install.sh SERIAL GAME
apps/android/install.sh SERIAL --report
```

- `inspect` lists what a game asks for and which parts bogo handles.
- `pack` checks the folders, says what is missing or still encrypted, and writes a playable folder.
- `install.sh` builds the app, copies the game, and starts it. `SERIAL` is what `adb devices` lists. An interrupted copy resumes where it left off.
- `--report` fetches `report.txt`: what was missing, frame times, memory, and any crash.

### Doom homebrew

Fetch, build (needs Docker), and run Doom with the shareware episode:

```sh
tests/homebrew/fetch.sh FOLDER
tests/homebrew/build.sh FOLDER
tests/homebrew/doom.sh SERIAL FOLDER
```

### Tests

```sh
BOGO_NEED_VALIDATION=1 LAYER=FOLDER tests/units.sh
tests/run.sh
```

`tests/units.sh` runs the unit tests with `blood test --release` and says whether Vulkan's validation layer watches them. Without it nobody notices mistakes in the use of Vulkan or things left behind, and with `BOGO_NEED_VALIDATION=1` that is a failure. The layer is in Debian's `vulkan-validationlayers`. `LAYER` is the folder with `VkLayer_khronos_validation.json`, and isn't needed if the package is installed.

`tests/run.sh` runs tests for qemu, the adb shell, and the app. In qemu it needs the layer whenever `VULKAN` is set.

## Layout

| Path | Contents |
| --- | --- |
| `pkg/` | Shared: patcher, checker, loader, graphics |
| `systems/switch/` | Everything about the Switch |
| `apps/bogo` | The command line tool |
| `apps/android` | The app |
| `tests/` | Test programs and scripts |
| `docs/DESIGN.md` | The design and its rules |
| `docs/research/` | The research behind it, with measurements |

## Credits and licence

MIT licence, in [LICENSE](LICENSE).

Adapts code and facts from [nxnative](https://github.com/seedds/nxnative) (MIT) and [libnx](https://github.com/switchbrew/libnx) (ISC). [NOTICE](NOTICE) has the details, and is in the app too.

Not affiliated with or endorsed by Nintendo or any game's makers. Names belong to their owners.
