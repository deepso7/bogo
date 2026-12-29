# switch.sdk

What the Switch's SDK would ask the system's services for: files, saves, controllers, sound, the user, the time and the network. A program brings the SDK itself, with its locks, threads and memory. Only the functions that need a service are replaced, by name.

| File | Job |
|---|---|
| `sdk.blood` | The records, how a call finds its answer, and what the answers share |
| `files.blood`, `paths.blood` | `nn::fs`: mounts, files, folders |
| `missing.blood` | What the program asked for that isn't there, for the report |
| `saves.blood` | Saves that are always whole |
| `applet.blood` | `nn::oe`: news, focus, operation mode, language |
| `controllers.blood` | `nn::hid`: the one controller, and vibration |
| `sound.blood` | `nn::audio`'s outputs. The renderer and Opus are in `systems/switch/audio` |
| `time.blood` | `nn::time`: clocks, dates, time zones |
| `fonts.blood` | `nn::pl`: one of Android's fonts in place of the system's |
| `sensors.blood` | Motion, touch, keyboard and mouse, none of which is there |
| `sessions.blood` | Services that a program talks to itself |
| `renderer.blood` | The messages of `audren:u`, for SDKs that leave sound to the console |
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

These have one fixed answer, as on a console in that state: one user called Player; no network, no sockets, no microphone, no add-ons, no other modules, no local wireless, no amiibo reader, no friends, no album. The controller lies still. No name counts as a bad word. The system's own windows, such as the keyboard, can't be opened. A program that asks for a socket, a module or a clock speed is noted in the log once.

## Docked or handheld

`Options.handheld` says where the program hears that the console is, for the whole run. So there is never news about a change.

| The program asks for | Docked, the usual | Handheld |
|---|---|---|
| Operation mode, performance mode | 1, 1 | 0, 0 |
| Default resolution, and Vulkan's surface | 1920 by 1080 | 1280 by 720 |
| The controller, if the program knows every style | A whole one, as controller 1 | The console itself, 0x20, unless the program names the controllers it takes and leaves that out |
| Touches | None, as on a television | From the app, in points of 1280 by 720, with the marks for the first and the last state of each |
| The sound device that plays | The television | The console's speakers |

`switch.audio` and `switch.vulkan` have the same option, and `new_sdk` passes it on to sound. How many pixels a program then draws is up to the program. The performance configuration is asked for by mode, so it is the same in both. Homebrew that talks to `systems/switch/services` always hears handheld.

Everything in `STAND_INS` and `offline.blood` does nothing. The log says so once for each function, and why that is all right.

## Files

Names go through `host.Root`, which opens one folder at a time and follows no link. `..` above the root is refused.

`rom` is read where it is. Many threads can read at once: the lock is only held to find the file.

A file or folder that the program asks for and that isn't there is named in the report, `sdk: not found: NAME`, once. After 256 names only their number is noted, each time it has doubled, with the last name. Such lines are normal, since programs try names that never were. They matter if the program crashes: its files may not be complete.

A save is worked on in `save.work`, a copy. `Commit` copies that to `save.part` and renames it to `save.new.`, a number from the clock, and a digest of every name and byte in it. From then on the new save counts, and the program goes on. If a write fails, the next commit fails too, instead of storing half of it.

The copy is made again only if something may have changed since the last commit, or if a file of the save is still open: some programs mount and unmount their save for every file they look at. Every call that can change the copy goes through `with_change`, which notes it first, under the lock that a commit and a mount take too. Unmounting without a commit gives up what was written since.

What is promised once `Commit` has answered that it worked:

| What happens then | What the next start finds |
|---|---|
| The program crashes, or is killed | That commit. Linux still has every byte, on the disk or not |
| Android kills the app, in the background or for its memory | The same: it is a kill like any other |
| The device loses its power or Android itself crashes | That commit, or the one before it if this one wasn't on the disk yet. Never an older one, a damaged one, or files of both |
| The disk refuses to store it, which the log says | Kept as long as Android runs, and tried again at the next commit or start. Losing the power can then cost every commit since the disk began to refuse |

Why nothing can do worse. These hold after every single step, whatever fails or stops:

- A copy of the save is the folder `save`, or one with a number. It is never changed, and only `save.part`, once it is complete, becomes one.
- The last commit is the newest copy that is whole: the highest number first, then `save`. One that was cut off doesn't match the digest in its name. If a copy can't be read, no older one is taken for it: the mount fails, and the next try looks again.
- A number is the time in nanoseconds, or one more than the highest there is, so none is used twice; a process also remembers the highest it has used. If somebody sets the clock back and then the power goes, a copy that the disk still has under a higher number can win over a newer one that wasn't confirmed yet.
- A copy is confirmed once `fsync` has worked for its files, and then for the folder that has its name. Until then nothing older is removed or renamed. So there is always a confirmed copy, except of a save that never had one.
- What has to go is renamed to `save.new.gone`, which nobody reads, and then deleted. What is left of that, and of `save.part`, goes before anything else is done, and then each copy that doesn't match its digest, whatever else fails: they may take the room that the program needs to start. For each of those, the log says once that it is gone, and what the save is now, as far as that can be told.
- When the last commit is confirmed, the others are removed, and then it is renamed to `save`. If another one had a number, the disk has to confirm their removal before that, since `save` counts as the oldest.

| What is there | The last commit | Confirmed |
|---|---|---|
| `save` | `save` | `save` |
| `save`, a number | The number, if it is whole | `save`; the number once `settle` has said so |
| `save` or none, several numbers: the disk refused for a while | The highest that is whole | At least one of them, or `save` |
| A number: stopped just before the rename | The number | The number |
| `save.next`, `save.old`: from an older bogo | In this order: a number, `save.next`, `save`, `save.old` | As that version left them. They are only read, and go at the next commit |

While the disk refuses, a commit removes the one before it if this process made that one and the disk never confirmed it, or the storage would fill up. A disk that always refuses keeps one more copy for each start.

Storage that can't sync a file or a folder at all says so with EINVAL or the like. What it answers first counts for the whole run: once it has worked, such an error is a failure like any other.

**Names beside `save`:** `save.work`, `save.part`, `save.next`, `save.old` and all that begin with `save.new.` belong to bogo, which may replace or delete them. Nothing else in that folder is touched. With another name for the save, they begin with that one.

**Who opens the save without the SDK:** the test program's file functions and the SD card's service open the folder `save` itself. Before a program starts, `recover_save` finishes what the last run left and answers what they may open. Where there is no save yet, `bogo run` and the runner for a phone's shell have it make an empty one if the folder around it is there, so a wrong path given to `--save` may get an empty folder instead of an error, and `IsSaveDataExisting` always answers yes. The app makes nothing: the answer is no until the program makes its save, and the SD card is there from the start after that. If the last commit can't be put in its place, that is nothing: the log says so, the program starts, and the SDK's functions find the commit where it is. A program that uses only its SD card has no such commits, so it gets what is at the path, a link to a folder too, unless the folder around it can't be read twice in a row. If a link is in the place of a commit that is whole, the SDK's functions use the commit, and the others get nothing.

**What isn't covered:** after `fsync` failed with EIO, Linux may answer the next one with success, although the data never got there. The older copy is removed then. If the power goes before Linux has written the data some other way, the save is damaged. It was the same before saves had numbers, and takes a disk that fails and a loss of power.

**What that rests on:** the disk keeps what `fsync` said is kept. Names in a folder may change in any order until then.

**How it was tested:** `saves_tests.blood` runs all of this on a disk that is made up. At every call for it the program is killed, the call fails once or all calls like it do, and the power goes, with every combination of what the disk may have kept. The same content is committed twice, and earlier content again. It starts from every state that this bogo or an older one leaves. The tests each look at a fixed share of that; `Share.Deep` there also goes on from what it finds, for minutes: use it after a change of `saves.blood`. Real programs were killed too, in qemu and in the app. No device has had its power cut.

A thread, "bogo saves", puts the new save on the disk with `fsync` and then in its place, `save`. If the next commit comes first, it does that itself. The old way did all of it on the thread that asked. In the app on the emulator, five commits a second of two files of 64 KB and an empty one:

| | The thread that asked, middle and worst | The disk |
|---|---|---|
| All on that thread, as before | 8 to 9 ms, 89 ms | |
| Now | 2 to 3 ms, 57 ms | 10 ms on the other thread |

Commits without a pause between them take 11 ms instead of 6, because each waits for the one before. Games don't save like that. The working copy could also be in the app's own storage, but that only made 2.6 ms into 2.1. No phone has measured any of this yet.

Before, a commit was on the disk when `Commit` answered; now the loss of power can cost the newest one. The log says how long the program waited, and the report how long the disk took.

Between the removal of the others and the rename there is no `save` for a moment. `IsSaveDataExisting` waits for that, and `recover_save` finishes it at the start. If the disk refuses even then, the SDK still finds the commit under its number.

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
