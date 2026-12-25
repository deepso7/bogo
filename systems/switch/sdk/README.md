# switch.sdk

What the Switch's SDK would ask the system's services for: files, saves, controllers, sound, the user, the time and the network. A program brings the SDK itself, with its locks, threads and memory. Only the functions that need a service are replaced, by name.

| File | Job |
|---|---|
| `sdk.blood` | The records, how a call finds its answer, and what the answers share |
| `files.blood`, `paths.blood` | `nn::fs`: mounts, files, folders |
| `saves.blood` | Saves that are always whole |
| `applet.blood` | `nn::oe`: news, focus, operation mode, language |
| `controllers.blood` | `nn::hid`: the one controller, and vibration |
| `sound.blood` | `nn::audio`'s outputs. The renderer and Opus are in `systems/switch/audio` |
| `time.blood` | `nn::time`: clocks, dates, time zones |
| `fonts.blood` | `nn::pl`: one of Android's fonts in place of the system's |
| `sensors.blood` | Motion, touch, keyboard and mouse, none of which is there |
| `sessions.blood` | Services that a program talks to itself |
| `offline.blood` | Local wireless, amiibo, friends, news, reports, the album: what a console without them says |
| `vsync.blood` | The event for a new picture |
| `system.blood` | The user, the network, the screen, the system's windows, and all the stand-ins |
| `online.blood` | Loading a library of the program's own, and Epic Online Services, the one that bogo answers for |
| `signals.blood` | The thread that signals the program's events |
| `results.blood` | Result codes |

```blood
let s = sdk.new_sdk(sdk.Options { rom, save, language, zone, devices })?
options.functions = sdk.functions(s)      // for host.Options
let p = host.load(dir, options)?
sdk.connect(s, p)?                        // before host.run
sdk.pad_changed(s, pad)                   // any thread; never waits for the program
sdk.focus_changed(s, in_front)
```

Each file has a table of linker names and an `enum`, and a `match` answers each. To add a function, add a line.

## Real, and stand-ins

These do what they say: files, saves, folders, the controller, vibration if the device has it, sound, news about focus, clocks and dates, random numbers, the language.

These have one fixed answer, as on a console in that state: docked, 1920 by 1080, more performance; one user called Player; no network, no sockets, no microphone, no add-ons, no other modules, no local wireless, no amiibo reader, no friends, no album. The controller lies still, and nobody can touch the screen, as on a television. No name counts as a bad word. The system's own windows, such as the keyboard, can't be opened. A program that asks for a socket, a module or a clock speed is noted in the log once.

Everything in `STAND_INS` and `offline.blood` does nothing. The log says so once for each function, and why that is all right.

## Files

Names go through `host.Root`, which opens one folder at a time and follows no link. `..` above the root is refused.

`rom` is read where it is. Many threads can read at once: the lock is only held to find the file.

A save is worked on in `save.work`, a copy. `Commit` copies that to `save.part` and renames it to `save.new.`, a growing number, and a digest of every name and byte in it. From then on the new save counts, and the program goes on. If a write fails, the next commit fails too, instead of storing half of it.

The copy is made again only if something may have changed since the last commit, or if a file of the save is still open: some programs mount and unmount their save for every file they look at. Every call that can change the copy goes through `with_change`, which notes it first, under the lock that a commit and a mount take too. Unmounting without a commit gives up what was written since.

What is promised once `Commit` has answered that it worked:

| What happens then | What the next start finds |
|---|---|
| The program crashes, or is killed | That commit. Linux still has every byte, on the disk or not |
| Android kills the app, in the background or for its memory | The same: it is a kill like any other |
| The device loses its power or Android itself crashes | That commit, or the one before it if this one wasn't on the disk yet. Never an older one, a damaged one, or files of both |
| The disk refuses to store it, which the log says | Kept as long as Android runs, and tried again at the next commit or start. Losing the power can then cost every commit since the disk began to refuse |

Why a loss of power can't do worse:

- `save` is only replaced as a whole folder, never changed. The old one stays until the disk has the new one's files, its name and the exchange.
- A commit that was cut off doesn't match the digest in its name, and is removed.
- A commit first puts the one before it on the disk, so two are never in danger at once.

**What that rests on:** the disk keeps what `fsync` said is kept, and names in a folder change in order or when the folder is synced. ext4 does; f2fs is meant to but wasn't tested.

**How it was tested:** the unit tests make every folder state that a commit can stop in, with files cut short or changed. Also, an emulator (ext4) was killed 12 times while a program saved. Every save was whole; one was the commit before the newest, and one run had not saved yet. A killed emulator loses what Android hadn't written, but not what a real disk may still have in its own memory. No device has had its power cut.

A thread, "bogo saves", puts the new save on the disk with `fsync` and then in its place: `save.next`, `save`. If the next commit comes first, it does that itself. The old way did all of it on the thread that asked. In the app on the emulator, five commits a second of two files of 64 KB and an empty one:

| | The thread that asked, middle and worst | The disk |
|---|---|---|
| All on that thread, as before | 8 to 9 ms, 89 ms | |
| Now | 2 to 3 ms, 57 ms | 10 ms on the other thread |

Commits without a pause between them take 11 ms instead of 6, because each waits for the one before. Games don't save like that. The working copy could also be in the app's own storage, but that only made 2.6 ms into 2.1. No phone has measured any of this yet.

Before, a commit was on the disk when `Commit` answered; now the loss of power can cost the newest one. The log says how long the program waited, and the report how long the disk took.

The step from `save` to `save.next` has a moment without a `save`, so `recover_save` must run before anyone looks whether there is one.

## Sound

The program's buffer is copied when it is handed over, and counts as played when the device has taken its last frame. The device's audio thread posts a semaphore, and `signals.blood` tells the program. Nothing is added to the delay except the program's own buffers. Without a device, the clock plays.

48 kHz only, with one, two or six channels. Six are mixed to two.

## The network

It always looks switched off. Hades has a thread that asks for it without a pause, so a thread that asks more than 72 times in a tenth of a second sleeps 10 ms with each further question.

A game that brings Epic Online Services loads it with `nn::ro` and stops if that fails. bogo says that it is loaded, and then `EOS_Initialize` answers "no connection". Nobody is logged in, and no request gets an answer. `docs/research/07-hades.md` compares this with loading the library.

## Services that a program asks itself

Some programs bring the client of a service and only use the SDK to send its messages. `sessions.blood` gives them a session if the service is in `SERVED`: every request succeeds, and all that comes back is 0. A service may only be there if that is true. `olsc:u` is, because "no save is backed up online" is 0 for every user. Other services are refused, as if they weren't there, and the log names them. A session's message must fit into the 256 bytes that every thread has for it.

If the SDK itself asks for a service that bogo should have answered for, its name appears in the same place.

## Fonts

Nintendo's fonts can't be given away, so all six are the same one of Android's, Roboto. The signs for the console's buttons aren't in it, nor are Chinese, Japanese and Korean. Android has those in a collection of fonts, which would have to be taken apart first. Games bring fonts of their own for nearly everything.

## What was compared

- **nxnative** (`dm/host/hle_*.c`) replaces the functions at the same place. Most names, many layouts and the order of `nn::oe` messages are from there; see `NOTICE`.
- **Its saves** clone the folder and swap two names in one step. Android's shared storage can do neither, and doesn't allow hard links. Renames in a fixed order and a digest give the same promise.
- **Its events** are made in the SDK's own layout. We have the program's own `CreateSystemEvent` make them, so that layout can differ from game to game.
- **Its sound** asks the device how much is left. Ours counts frames, and wakes when the device takes some.
- **switchbrew.org** gave the result codes, button bits, controller styles and message numbers.
- **Android's guides** gave the rest: a buffer of two bursts that grows when it runs empty, an exclusive stream, no waiting in the audio thread.

## Not there

- More than one controller, real motion, touch, separate halves.
- `nn::audio`'s inputs. Its renderer is in `systems/switch/audio`.
- Error dialogs, the keyboard, web pages, choosing a user.
- Loading modules while the program runs.
- Limits on the size of a save: a program hears of 256 MB.
