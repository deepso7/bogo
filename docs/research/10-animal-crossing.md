# Animal Crossing: New Horizons: what it needs, and how we'll meet it

Written 2026-12-24, before the game ran in bogo; what its first runs showed is in the last section. It is version 3.0.3 with SDK 20.5.4, its owner's own copy.

**[N]** is stated by nxnative (MIT, commit `90b7cef`), which runs the same build (the build ids of `main` agree), in `dm/games/01006F8002326000/README.md` and `dm/host`. **[M]** is measured or read here, in the copy or in bogo. **[S]** is on switchbrew. **[G]** is a guess until it runs.

`09-nvn.md` has the graphics, and the audio renderer has a note of its own.

## Verdict

- **Every function the game imports exists, but 141 of them lead to a system service, which we don't have.** [M] So the question is not what is missing but where to cut.
- **We cut where we did for Hades: the game keeps its SDK, and bogo answers the functions that would ask a service, by name.** Those that only work on the game's own memory stay the SDK's.
- **One new thing: the game brings the client of two services itself**, and stops if it can't connect to one. [N, M] That needs sessions, a small one-file answer.
- **It plays in nxnative on an iPhone, at 30 pictures a second**, as on the Switch. [N] Nothing we found stands in the way of the same here.

## How the cut was found

The imports are 1,554. Direct calls were followed from each one through the SDK until a system call that sends a message. [M]

| Leads to a service | Functions |
|---|---|
| Yes | 141 |
| Not by direct calls | 844 |
| No code here: data, and an optional shader compiler | 30 |

Calls through tables of functions can't be followed that way. nxnative's list of answers filled those in: about 110 more names, most of them for sockets, SSL and local wireless. [N, M]

## The choice for each group

| Group | What the game does with it | Choice |
|---|---|---|
| Sessions, `nn::sf::hipc` | Asks `olsc:u` whether saves are backed up online, and turns that off. Stops if it can't connect. Also has a client for `npns` [N, M] | **Ours.** `olsc:u` answers "nothing" to everything, which is "no backup". Every other service is refused and named in the log |
| Time | The game's days follow the adjustable clock. Also asks for the place of the time zone, loads its rules and compares two moments | **Ours**, from Android's clock and zone. Without a network, the network's clock was never set |
| Files | Only mounts the *device* save, extends it, commits several mounts at once [N]. 103,400 files [M] | **Ours**, there already but for four functions |
| Fonts, `nn::pl` | Waits at the start until all are loaded | **Ours**: one of Android's. Nintendo's may not be given away |
| Random numbers | Also when the C library opens a file | **Ours**, real ones |
| Controller | Buttons, sticks, vibration, light and colours | **Ours**, there already. Motion lies still |
| Touch | Only in the hand, and we say that it is on a television | None |
| Vibration files, `VibrationPlayer`, `VibrationNode` | Plays them itself | The SDK's own. They end in functions we answer |
| Account | One user; a Nintendo account for playing online | One user, no online account |
| Friends, news (`bcat`), reports (`prepo`), local wireless, amiibo, the album | Each has a branch for failing | **Ours**: what a console without them says |
| The objects for such requests, `AsyncContext`, `DeliveryCacheProgress` | Makes one, then asks | The SDK's own. No request ever starts, so they stay empty, and their code copes with that [M]. nxnative replaces most of them |
| Parental controls | Asks whether playing with others is allowed | Yes, because there are none. nxnative says no |
| Bad words, `nn::ngc` | Checks names | None is found: the list is the system's |
| Sockets and SSL | Two sets, for C++ and for C, used by `curl` and the game's network library | No socket ever opens. The start of both succeeds, because the network library stops without it [N] |
| Sound: renderer and Opus | All sound | The audio branch: `docs/research/11-audio.md` |
| Movies, in `subsdk0` | One, after a new game's first talk [N] | Later. Not needed for the title |
| JPEG, `nn::crypto`, `nn::font`, `nn::g3d`, `nn::ui2d`, `nn::os`, `nn::mem` | | The SDK's own, or the game's |

Result codes: the public list [S] where it has one. For amiibo and local wireless it doesn't, so we use the codes that the game itself compares with. [M]

## The kernel

The locks of this SDK use system call `0x36`, SynchronizePreemptionState. [M] It lets a thread finish that was asked to stop while a core was held for it. We never hold a core, so it does nothing.

The game reserves no memory for the system, so the SDK asks for one heap, 3.09 GB in nxnative. [N] The KONKR has 11 GB. [M] A program gets 3,285 MB, as on a Switch: with the 3 GB it got before, the game stopped, because one of its own heaps is 1.97 GB. [M]

## What nxnative met, and we should expect

| It saw | For us |
|---|---|
| A black screen of 40 s at the start and 77 s after the movie: a thread that calls `YieldThread` for each square of the island was slowed down as if it only waited | Ours only slows a thread down whose registers don't change, so it shouldn't happen [M, in our tests] |
| Every picture black, because the game's clears depend on whether something was drawn | For the graphics branch |
| 51 jump tables that no other game had | For the patcher branch |
| The first save comes at the end of the first day | Any test of saving takes that long |
| 1.85 GB of memory, and 1.15 GB for graphics, in play | Fits |

## Files on the device

103,400 files in 243 folders, 9.8 GB, half of them below 8 KB. [M] They stay files. A single file with an index would save little on the KONKR [M]:

| | Files | One file |
|---|---|---|
| Copying 5,000 of them | 3.4 s | 2.2 s |
| Copying 30,000 into one folder | 7.9 s | |
| Opening and reading 2,000 of them, over `adb` | 1.65 s | |

For all of them that is about half a minute at the first copy.

## What the first runs showed

All of this is measured, in qemu with software Vulkan and the first part in the emulator too.

- The three modules load in about 2.2 s in the emulator. `main` is 91 MB packed.
- The game also asks for `ectx:aw`, which notes the circumstances of errors. A stand-in is enough.
- It waits for ever if there is no font. Roboto fits the space it gives its font reader.
- It makes about 2,900 shader programs before the first picture.
- It ties threads to a core without preferring one, and numbers its workers by the core they say they are on. Each must be told the core it is tied to.
- It lends the GPU so many pieces of memory that 4,096 blocks of memory weren't enough. A Switch has 20,000 for a program.
- It met a fault in our condition variables: a thread's wait has to be visible before its lock is free.

## Not known

- Whether the game goes on when the user has no picture.
- What its pictures look like, how fast it is on a real GPU, and anything after the title.
