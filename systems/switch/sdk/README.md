# switch.sdk

What the Switch's SDK would ask the system's services for: files, saves, controllers, sound, the user, the time and the network. A program brings the SDK itself, with its locks, threads and memory. Only the functions that need a service are replaced, by name.

| File | Job |
|---|---|
| `sdk.blood` | The records, how a call finds its answer, and what the answers share |
| `files.blood`, `paths.blood` | `nn::fs`: mounts, files, folders |
| `saves.blood` | Saves that are always whole |
| `applet.blood` | `nn::oe`: news, focus, operation mode, language |
| `controllers.blood` | `nn::hid`: the one controller, and vibration |
| `sound.blood` | `nn::audio`'s outputs |
| `system.blood` | The user, the network, the time, the screen, modules, and all the stand-ins |
| `signals.blood` | The thread that signals the program's events |
| `results.blood` | Result codes |

```blood
let s = sdk.new_sdk(sdk.Options { rom, save, language, devices })?
options.functions = sdk.functions(s)      // for host.Options
let p = host.load(dir, options)?
sdk.connect(s, p)?                        // before host.run
sdk.pad_changed(s, pad)                   // any thread; never waits for the program
sdk.focus_changed(s, in_front)
```

Each file has a table of linker names and an `enum`, and a `match` answers each. To add a function, add a line.

## Real, and stand-ins

These do what they say: files, saves, folders, the controller, vibration if the device has it, sound, news about focus, the time, the language.

These have one fixed answer, as on a console in that state: docked, 1920 by 1080, more performance; one user called Player; no network, no sockets, no add-ons, no other modules. A program that asks for a socket, a module or a clock speed is noted in the log once.

Everything in `STAND_INS` does nothing. The log says so once for each function, and why that is all right.

## Files

Names go through `host.Root`, which opens one folder at a time and follows no link. `..` above the root is refused.

`rom` is read where it is. Many threads can read at once: the lock is only held to find the file.

A save is worked on in `save.work`, a copy. `Commit` copies that to `save.part`, puts every byte on the disk, and renames it to `save.next`. From then on the new save counts; the two renames that follow are finished at the next start if need be. So a program that is killed has either the last save or the new one, and what it didn't commit is gone. If a write fails, the next commit fails too, instead of storing half of it.

A commit takes as long as the disk needs, tens of milliseconds, on the thread that asked for it. The log says how long.

## Sound

The program's buffer is copied when it is handed over, and counts as played when the device has taken its last frame. The device's audio thread posts a semaphore, and `signals.blood` tells the program. Nothing is added to the delay except the program's own buffers. Without a device, the clock plays.

48 kHz only, with one, two or six channels. Six are mixed to two.

## The network

It always looks switched off. Hades has a thread that asks for it without a pause, so a thread that asks more than 72 times in a tenth of a second sleeps 10 ms with each further question.

## What was compared

- **nxnative** (`dm/host/hle_*.c`) replaces the functions at the same place. Most names, many layouts and the order of `nn::oe` messages are from there; see `NOTICE`.
- **Its saves** clone the folder and swap two names in one step. Android's shared storage can do neither, and doesn't allow hard links. Three renames with a fixed order give the same promise.
- **Its events** are made in the SDK's own layout. We have the program's own `CreateSystemEvent` make them, so that layout can differ from game to game.
- **Its sound** asks the device how much is left. Ours counts frames, and wakes when the device takes some.
- **switchbrew.org** gave the result codes, button bits, controller styles and message numbers.
- **Android's guides** gave the rest: a buffer of two bursts that grows when it runs empty, an exclusive stream, no waiting in the audio thread.

## Not there

- More than one controller, motion, touch, separate halves.
- `nn::audio`'s renderer and inputs. Hades mixes its own sound.
- Error dialogs, the keyboard, choosing a user.
- Limits on the size of a save: a program hears of 256 MB.
