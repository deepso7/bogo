# The audio renderer: what it needs, and how we'll meet it

Written 2026-12-24, before Animal Crossing ran in bogo. C has since been built, in `systems/switch/audio`, whose README says how it works now. It was run with a stand-in for the `sdk`, and with a small program of ours on the real `sdk` of Hades and of Animal Crossing: a voice with a tone of 200 Hz came out at its exact level at 48 kHz, and at 32 kHz within what a filter adds. No game has played through it yet.

**[N]** is stated by nxnative (MIT, commit `90b7cef`) in `dm/host/hle_audren.c`, `docs/reference/audio.md` or the game's README. **[L]** is read in libnx (ISC, `7644c9b`), **[S]** on switchbrew. **[M]** is measured or read here, in Hades' `sdk` 9.3.0, in Animal Crossing's 20.5.4 or in bogo. **[G]** is a guess.

## The problem

`nn::audio`'s renderer has two halves. The client, in the game's `sdk`, keeps voices, mixes, effects and sinks as records and hands all of them over in one buffer, `RequestUpdate`. The server, in the system, turns them into a list of commands for each 5 ms frame, and a processor of its own runs the list. The game waits for an event that comes with each frame.

Animal Crossing imports 176 functions of `nn::audio` that bogo doesn't answer: voices, sub mixes, splitters, memory pools, aux buffers, delay, two reverbs, biquad filters, device and circular buffer sinks, performance figures. It also imports a light limiter and a resampler that work on the game's own memory. [M, `bogo inspect`]

## A third way

We set out to compare two ways, A and B. nxnative uses neither.

**The `sdk` in the game contains the server too, and a version of the signal processing for the main processor.** `AudioRendererParameter` has a field for the device (`+0x2c`, 1 is the main processor) and one for the mode (`+0x30`, 1 is by hand). With both set, `OpenAudioRenderer` makes the server inside the program and asks no service, and each call of `ExecuteAudioRendererRendering` computes one frame. [N, M]

- nxnative has run games with SDK 3 to 22 this way. One of them is Animal Crossing 3.0.3, SDK 20.5.4, with sound up to the arrival on the island. [N]
- Hades' `sdk` 9.3.0 has the same server and command processor. [M] It doesn't use them.

## The options

- **A. Answer the service.** The `sdk`'s client runs; we read its update buffers and mix ourselves.
- **B. Answer `nn::audio` by name.** We keep the records and mix ourselves.
- **C. Let the `sdk` render.** We change two fields, call for a frame every 5 ms and play what it gives.

| | A, the service | B, by name | C, the `sdk`'s own |
|---|---|---|---|
| Work | Every section of the update buffer, command order, and a mixer with all effects | 176 functions and their objects, and the same mixer | Open, close, update, a thread, the output, the device's names |
| Depends on the SDK | On the revision of the buffer: 18 are known, and they change sections, wave buffers, effects and filters [S] | On names and on the size of each object | On two public fields, and on where a frame's result is |
| Correct | Voices, mixes and filters can be exact [G]. For the reverbs, delay and limiter Ryujinx has the algorithm (`src/Ryujinx.Audio`, MIT), which this comparison didn't know | The same | The console's own code for the main processor. nxnative names no audible difference |
| Played samples, used buffers, errors | Ours to get right | Ours to get right | The server's own |
| Tested without a game | Yes, with a client of ours | Yes, most easily | The parts around it, with a stand-in for the renderer. The mixing, only with a user's own copy |
| Cost of a call | One system call for each update | One trip to the host for each function, hundreds each frame [G] | None beyond the update |
| Cost of a frame | Ours to measure | The same | 0.02 ms on nxnative's machine [N] |
| Untrusted input | We check every address, size and index | The same | The game's code reads the game's memory. We check the few pointers we use |
| Programs without this `sdk`, such as homebrew | Yes, with revisions 1 to 6 [L] | No | No |

## Choice: C, for games

It is the least work, follows each game's own SDK, and is the only way to exact reverbs. It is also how bogo treats the rest of the `sdk`: the program brings it, and only what needs a service is replaced.

A with a mixer of our own is for programs that lack this code. That is homebrew which plays through `audren:u`, mostly SDL2 ports, and `08-homebrew.md` says that nearly all of those need the GPU too. B has no advantage left except simple fixtures.

**Changes our mind:** a game whose `sdk` lacks the server, or a phone on which a frame costs too much.

**When a mixer is needed.** A program whose `sdk` lacks the renderer for the main processor, or whose lists have a form that bogo doesn't know, and homebrew with `audren:u`. The log says what is missing.

**Since 29 December 2026 there is one,** `systems/switch/audren`, because SDK 0.12.14 has no renderer for the main processor. It is way A: the service at its messages, for revisions 1 to 6, with Aux as its only effect. `switch.audio` uses it for a program whose `sdk` lacks `ExecuteAudioRendererRendering`, and for no other. By name, way B, would have been 75 functions for the game that needed it, whose objects change from SDK to SDK. Unknown lists and homebrew don't use it yet.

## How it fits what we have

What was planned. Some of it became simpler, see below.

1. **Calling what we replace.** The host's `overrides` overwrites the function's first instruction, so the original can't be called any more. [M, `pkg/host/replace.blood`] We need a second kind that only redirects calls between modules, which is a change to `bind.blood` alone. The `sdk`'s own open with an event calls the one without through the same kind of link in some versions [N], so our function must notice a call that comes from inside itself.
2. **The thread** has to be the program's own kind, because the `sdk`'s locks ask for the current thread. We let the `sdk` make it, with a function of ours that the host gives an address (`by_address`). It then pauses with the program like any other. [M: both exist]
3. **Pace.** It renders whenever the output has room, so the device's clock sets the pace and nothing drifts. The bell of `signals.blood` already says when sound was played. Without a device the program's clock does it.
4. **Updates and frames may not overlap.** nxnative takes the server's own lock, whose place moves between versions. We can put a lock of the program's own kind around both public calls instead, and need no place. The game then waits for at most one frame's work.
5. **One frame between two updates.** Otherwise an effect that is new never gets prepared, and the limiter reads address 0. nxnative renders one extra frame and queues it. [N] So must we.
6. **The result** is in the mix buffers that the device sink names; its command does nothing on the main processor. [N, M] In SDK 20 its handler has a name of its own and might be replaced. [M] Older ones, Hades' among them, have it inside `Process` [M], so there the list has to be walked, as nxnative does.
7. **The event** the game passes in may live on its stack, so the renderer gets one of its own and the game's is bound to the same kernel event. [N]
8. **The work buffer.** The renderer on the main processor needs more than the system's. nxnative tells the game the system's size and brings its own memory. [N] Its formula can be ported, with its notice.
9. **Answered by name:** the device's names, channels and volume, the notification that it changed, and `GetAudioOutPlayedSampleCount`.
10. **32 kHz** needs a step to 48 kHz of ours: the `sdk` makes its own only for the other processor. [N]

`nn::codec`'s hardware Opus decoder, eight functions, is a service as well. The `sdk` has a decoder in software with the same steps, to which nxnative passes the calls on. [N] `systems/switch/audio` does the same.

## What building it changed

- **The user id.** With both fields set, the `sdk` asks for the applet's user id and ends the program if it is 0, in 20.5.4 [M] as nxnative says [N]. bogo answers 1, and checks the answer before it opens a renderer.
- **The result (6)** is found by searching our memory for a list whose every number agrees, not at an offset. The header's size includes its own 32 bytes in both versions. [M]
- **The event (7)** is never shown to the `sdk`'s renderer. The program's own `CreateSystemEvent` makes it, and bogo signals its handle.
- **The lock and the thread's stack** are in the memory that the program set aside, because the kernel can't map memory of ours a second time as a stack.
- **Updates and the event (5, 7).** nxnative took its extra frames out again: they halved the frame rate of films whose player updates without waiting, and the real cause of the crash was a signal from before the update. [N, commit `a898028`, `docs/reference/audio.md`] Both `sdk`s' `AudioRenderSystem::Update` clears the renderer's event under the lock that also guards the frame, only if the update succeeded: at `0x2291f8` in 20.5.4, `0x160b48` in 9.3.0. [M] That is the `sdk`'s own event, so bogo clears the program's itself. Two updates without a frame right after adding a limiter still crash 20.5.4 at `0x256954`. [M]
- **A stopped renderer** makes no list, moves no voice and signals nothing but its own end: `SendCommandToDsp`, `0x229a44` in 20.5.4 and `0x161058` in 9.3.0. [M]
- **Pace (3).** The clock sets it, not the room in the output. A device that takes several frames at once had them made at once, and Animal Crossing's voices crackled. [N, the same commit]
- **Both kinds of sound.** Animal Crossing uses the renderer and `AudioOut`, so both go through one line that mixes them.

## Not known yet

- What a frame costs on the phone with this game's voices and effects.
- Whether it works with a game: of the effects only the limiter was tried on a real `sdk`, 20.5.4. Sub mixes and many voices at once were not. SDKs other than 9.3 and 20.5 were not looked at.

## Sources

- https://github.com/seedds/nxnative, commit `90b7cefd1d572ab05859c73930b436c4040cd25c`, MIT. Where it says so, the notes of commit `a8980282b96fa2ba1f7f6b0d98fab1dd86ad3867`
- https://github.com/switchbrew/libnx, commit `7644c9b`, ISC: `audren.h`, `audren.c`, `audio/driver.c`
- https://github.com/ryubing/ryujinx, commit `a33bbeead07cfdfed54f5a18f72392c688d8e280`, MIT: `src/Ryujinx.Audio/Renderer`
- https://switchbrew.org/wiki/Audio_services, read 2026-12-24
