# switch.audio

`nn::audio`'s renderer and the Switch's Opus decoder. On a Switch both are services with a processor of their own. A program's SDK also has both for the main processor, so the program does the work itself, and bogo asks for it at the right moments and plays the result. `docs/research/11-audio.md` compares this with a mixer of our own.

| File | Job |
|---|---|
| `audio.blood` | The records, the table of functions, and how a call finds its answer |
| `renderer.blood` | Opening, updating and closing a renderer, and the thread that renders |
| `own.blood` | The same for a program whose SDK can't render: `switch.audren` does it |
| `list.blood` | Finds the finished frame in the SDK's memory |
| `line.blood` | Mixes everything that plays, in time, and hands it to the machine |
| `resample.blood` | From 32 kHz to 48 kHz |
| `size.blood` | What a program's parameter says, and how much memory the system would ask for |
| `devices.blood` | The devices' names and volumes |
| `opus.blood` | The decoder |

`switch.sdk` uses it: `new_line`, `new_audio`, `functions`, `connect` before the program runs, and `tell` and `tick` from a thread that may write to the report.

## A renderer

- **Asking for it.** Two numbers in a copy of the `AudioRendererParameter` make the SDK render inside the program, one frame of 5 ms for each call. It works in memory of ours, because it needs more than the program was told to set aside. Only calls from other modules come to us, so the SDK's own calls and ours still reach the original.
- **The thread** is one that the SDK makes, because the SDK's locks ask which thread it is. Its record, stack and lock are in the memory that the program set aside. It has the highest priority a program can have, and Android's for sound.
- **The lock** goes around the program's updates and our frames, which may not overlap.
- **Updates** take back the event's signal, as the SDK does with its own event, so that the program then waits for a frame that has what it passed. Without that, two updates could come without a frame in between: the SDK then forgets that an effect is new and later reads address 0. An update never renders a frame itself and never waits for one. A program that adds an effect and updates twice without waiting still crashes.
- **The result** is found by its form, never by a version: a list of commands that agrees with the rate, the samples and the channels, and whose commands end exactly where its header says. The device's command names the channels. Nothing is written there.
- **The event** belongs to the program alone. We keep only the handle that signals it. If there can't be one, opening fails, because the program would wait for it forever.
- **Stopped,** a renderer computes nothing and its event stays silent, as on a Switch. Its voices go on where they were.
- **The SDK's memory** is freed when the renderer closes or can't open.

## A renderer of bogo's own

An SDK without `ExecuteAudioRendererRendering`, such as 0.12.14, can't be asked. It writes down what the program wants and sends it to the service `audren:u`. bogo answers for that service, but only for such a program: nothing changes for the others.

- **Opening** is passed on to the program's SDK, with the program's own memory. While it is at it, it connects to the service, and the thread it comes on says which renderer is meant.
- **The program's event** is made by us, as for the others. The SDK opens the renderer without one.
- **The thread** is one of the host's, and so is the lock: the program's memory belongs to the service while the renderer is open. The pace, the lead, fading and the line in the report are the same.
- **Updates** come as messages. `switch.sdk` reads them, and `switch.audren` takes them under the lock, which also takes back the event's signal.
- **Handles** have 8 bytes there, not 16. What is behind one is never touched.

A program that wants what `switch.audren` can't do gets the silent renderer below.

## In time

The thread stays 15 ms ahead of what is heard. Each time a frame comes too late, it is half as many more, up to 200 ms. Every half hour it goes back to what the worst moment of the last two half hours needed and 5 ms more, but never below 15 ms. So a machine that stalls now and then keeps the lead that covers it. What runs out in the first half second after a pause makes it longer only until that half second is over, and again for the first half second after the next pauses. After 100 to 150 that needed less, it is only as long as they needed. Three things say nothing about the lead: frames of silence, a gap before the first frame after a pause, and a frame during which the program was paused, all the time or for a part of it. While it is paused, no more than one lead is made, and a silent renderer builds none, because the voices would move on without the program. The clock sets the pace, one frame every 5 ms, and a tenth more or less keeps the distance. So a device that takes much at once doesn't make frames come several at once, and other sound that waits already doesn't hold them up. Frames that the thread missed because it woke late follow at once. If the machine takes nothing for a tenth of a second, frames are dropped until it does. They go by the clock then too: only a new lead, or what the thread missed, is ever made at once, and never more than 200 ms of it.

Starting, stopping and closing fade over one frame. The app fades too when it pauses or runs out.

Every five seconds of sound, and when a renderer closes, the report gets a line:

    sound: renderer 0 made 1000 frames of 5 ms in 0.4 ms each, longest 2.1, 0 late, 0 gaps, 15 ms ahead

"Late" are frames that came after the sound had run out. "Gaps" are the times that the machine had nothing to play, whoever's fault it was. Those that nobody could hear, because the renderer was stopped or silent, aren't late, and are told apart: `0 late, 1 more in silence, 1 gaps`. Nor are those late that come while a new lead is being built. If the sound ran out in the first half second after a pause, or before the first frame after it, the line goes on with the first time that it did:

    , a gap until frame 1 after a pause, 21.3 ms after it

Frame 1 means that the sound had run out before the renderer made anything, so no lead that is built after the pause could have helped.

## When the SDK can't do it

If a function is missing, the parameter isn't one we know, or the SDK refuses, the program gets a renderer that accepts everything, sends its events in time and plays nothing. The log says why. It has no thread: the one that calls `tell` calls `tick` too. The same goes for a result that can't be found.

## Not there

- SDKs older than 8 that can render themselves, but whose lists have another form. The log says so. `switch.audren` could do their sound too, but nothing sends it there yet.
- A program that renders by itself, or records what others play: passed on to its SDK, and not heard.
- Opus for several streams at once, `nn::codec`'s C++ classes, and the forms new in SDK 21.
- Sound for more than two loudspeakers. Six channels become two.
- Homebrew's `audren:u`. `switch.audren` could answer it; `switch.services` doesn't use it yet.
