# switch.audren

The renderer behind the Switch's `audren:u`: voices, mixes, effects and sinks. On a Switch it is a service with a processor of its own. An SDK from 1 on to today's sends it the same kind of message, with the number of its revision, so one renderer does for all of them, and for homebrew.

`switch.audio` uses it for programs whose SDK can't render on the main processor. It brings the thread, the time, the event and the messages. This package only knows memory, and has no lock: one call at a time.

| File | Job |
|---|---|
| `core.blood` | The records, `open` and `close` |
| `update.blood` | `update`: what a program sends, and what it is told |
| `voices.blood` | A voice's frame: waves, ADPCM, the step to 48 or 32 kHz, filters, volumes |
| `frame.blood` | `render`: voices, mixes, effects and sinks |
| `tables.blood` | The weights for samples between others |

## What a program waits for

A program frees its memory, plays its next wave or takes out an effect only when it is told that the last one is over. So these are right even where nothing is heard:

- **Played samples and finished waves** of each voice. A wave is finished once its last sample was read, a loop never. A stop gives all waves back and starts the count again. Until a new voice has run, it is told 0, not what the last one in its place did.
- **Pools** are attached at once, and detached once no voice and no Aux uses them.
- **Effects** are off after the first frame that saw them off, or at once if the renderer is stopped.
- **Sizes and order** of all parts of the answer, which the SDK compares, and errors for memory that isn't the program's.

## Memory

Sound is read where the program has it. Whether the program may read there is asked when it says so, and again before each read, because it may be gone. Then the wave counts as finished.

## Unlike the console

- Samples are numbers with a fraction from the first step to the last, and are never rounded between.
- The place between two samples is a whole number of 1/2^24, so that no error adds up.
- A voice that runs out of waves fades like one that stops. On the console it clicks.
- Voices are never dropped for want of time.

## Not there

- Revisions after 6. `problem_with` says so.
- Effects but Aux: reverbs, delay, filters as effects, mixes as effects. The sound passes as it is, and `take_strange` says that one was asked for.
- Splitters, which send a voice or a mix to several others. Such a voice is silent.
- What a frame cost: the program is told 0 measurements.
- The two better tables of weights that a voice may ask for since revision 8.
