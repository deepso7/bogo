# switch.nvn

NVN, the Switch's own graphics library, on top of `switch.graphics`. Programs find its functions by name, and we answer all of them here. `docs/research/09-nvn.md` says why.

| File | Job |
|---|---|
| `system.blood` | Starting, how a call arrives, and the log |
| `calls.blood` | Every function, by name |
| `making.blood` | Devices, pools, textures, samplers and programs |
| `recording.blood` | Command buffers: records in the program's memory |
| `submit.blood` | Submitted lists: following what they bind, draws, syncs and windows |
| `objects.blood` | The objects as they lie in the program's memory, and formats |

```blood
let n = nvn.new_nvn(graphics)?            // a switch.graphics.System
options.functions = nvn.functions(n)      // for host.Options
```

To add a function, add its name to `NAMES` and a line to a `match`.

## How a frame goes through

1. A call to a command buffer writes a small record into the command memory that the program gave it. The control memory gets a list of the pieces.
2. `nvnQueueSubmitCommands` reads the records on the program's thread and follows what they bind. A draw passes on what changed since the last one.
3. `switch.graphics` does the rest on its own threads: translating, drawing, fences, showing.

What a queue has bound stays from list to list. It's kept in our memory, because the object has no room.

Texture handles are looked up when a list is submitted, not when it's recorded: programs register textures later, and one is known to change handles in the command memory.

## What programs can see

- **Sizes.** No object and no record is larger than the SDK's. A test holds the limits.
- **Bytes.** Buffers have their offset and size where programs write them. Equal samplers have equal bytes.
- **Memory.** When command or control memory runs out, the program's callback is asked. The two are never asked from inside each other. If it gives nothing, the command is left out, with a warning.

## Which way is up

NVN starts with the origin at the lower left: a texture's first row is the bottom of the picture. Clip space points up either way.

| | Lower left | Upper left |
|---|---|---|
| Viewport | As it is | Turned around |
| Front faces | Swapped | As they are |
| Showing a picture | Upside down | As it is |

A queue learns the mode for its front faces when it's made; viewports and windows use the device's mode at the call. Whether depth starts at -1 or 0 is fixed when a program gets its shaders.

## Where checking ends

Objects are read and written without asking whether the program could. The driver doesn't ask either: it's part of the program, and a bad pointer crashes there. What the GPU gets is checked by `pkg/gfx`, and records are checked when they are read, since a program may have written over them.

Whatever isn't supported is left out and logged once. Nothing is guessed.

## What was compared

- **nxnative** (`dm/gfx/nvn`, MIT) answers the same functions by name, for Metal. From it: sizes, the device's numbers, the block heights, where shaders find what is bound, and what many calls mean. `NOTICE` has the credit. No code is copied.
- **Its records** refer to its own copies of textures. Ours hold everything themselves, so nothing has to live as long as a list.
- **Its texture pools** are tables on the host's side. Ours are in the program's memory, at 32 bytes an entry as on the console, so two pool objects over the same memory agree and nothing has to be freed.
- **Sending each call straight to a list of `switch.graphics`** costs 49 ns a command, against 10 to write a record and 4 to read it. Lists can also be submitted many times, which those can't.
- **Finding the function by number instead of by name** in each call saves 1.4 of 2.7 ns, next to 45 for the way from the program to the host. Names read better.

## Not there

Texture views and swizzles, linear and multisampled textures, volumes and arrays, stencil, clears of some channels only, copies other than a whole level to a buffer, storage buffers, compute, counters, events, separate textures and samplers, sparse memory, vertices that stay for more than one instance, 8-bit indices, and present intervals above 1.

`docs/research/09-nvn.md` has the order in which to add them.

## Tests

`blood test switch.nvn` makes the calls on a PC and checks pixels, sizes and memory limits. `tests/fixtures/nvn` is a C program that finds the functions by name and has its memory asked for in pieces. Both draw with shaders of ours. No game has run on this yet.
