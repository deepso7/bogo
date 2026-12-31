# switch.nvn

NVN, the Switch's own graphics library, on top of `switch.graphics`. Programs find its functions by name, and we answer all of them here. `docs/research/09-nvn.md` says why.

| File | Job |
|---|---|
| `system.blood` | Starting, how a call arrives, and the log |
| `calls.blood` | Every function we have, and what it does with its arguments |
| `version.blood` | The version of NVN that the program expects |
| `unsupported.blood` | The names of those that do nothing yet |
| `making.blood` | Devices, pools, textures, samplers and programs |
| `sparse.blood` | Virtual pools: addresses that get memory later, in pages of other pools |
| `recording.blood` | Command buffers: records in the program's memory |
| `submit.blood` | Submitted lists: following what they bind, counters, events, syncs |
| `drawing.blood` | Draws and dispatches, with the state they need |
| `resources.blood` | Where shaders find buffers, textures and images |
| `copies.blood` | Copies and clears of textures and buffers |
| `showing.blood` | Windows |
| `textures.blood` | Textures and views: their layouts, and how records hold them |
| `objects.blood` | The objects as they lie in the program's memory, and formats |

```blood
let n = nvn.new_nvn(graphics)?            // a switch.graphics.System
options.functions = nvn.functions(n)      // for host.Options
nvn.connect(n, program)                   // once it is loaded
```

To add a function, move its name from `UNSUPPORTED` to `Function` and `FUNCTIONS`, and give it a line in a `match`.

## How a frame goes through

1. A call to a command buffer writes a small record into the command memory that the program gave it. The control memory gets a list of the pieces.
2. `nvnQueueSubmitCommands` reads the records on the program's thread and follows what they bind. A draw passes on what changed since the last one, and of buffers and textures only what its shaders use.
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

## What a game still needs

A game's first run writes the list. Whatever isn't supported is left out and logged once for each kind, never guessed:

```
nvn: not supported yet: nvnCommandBufferDrawTexture
nvn: not supported yet: vertices that stay for 4 instances
nvn: warning: a shader uses texture number 300, which isn't registered
```

`grep 'not supported yet'` finds what we lack: a function when it's called, not when it's looked up, since games look up all of them; and an argument when a draw uses it. A name that nobody knows is logged when it's looked up, because the program gets no function then. A `warning` is something the program did wrong, or that we understand wrong. Shaders that the translator refuses are in the lines of `switch.graphics`: `grep 'was refused'`.

The log holds 1,024 different lines, and the rest are dropped.

## What was compared

- **nxnative** (`dm/gfx/nvn`, MIT) answers the same functions by name, for Metal. From it: sizes, the device's numbers, the block heights, where shaders find what is bound, what many calls mean, and the names in `unsupported.blood`. `NOTICE` has the credit. No code is copied.
- **Its records** refer to its own copies of textures. Ours hold everything themselves, so nothing has to live as long as a list.
- **Its texture pools** are tables on the host's side. Ours are in the program's memory, at 32 bytes an entry as on the console, so two pool objects over the same memory agree and nothing has to be freed.
- **Sending each call straight to a list of `switch.graphics`** costs 49 ns a command, and lists can be submitted many times, which those can't.
- **Finding the function by its name** in each call took 6 ns with 326 of them, and by its place in `Function` 3. The names still say what each line does.

For each feature:

| Feature | Choice, and what else there was |
|---|---|
| Texture views | A view is worked out when it's registered or recorded, and the result is stored. Keeping the view's address would break games that reuse the object |
| Copies | One command of `pkg/gfx` for each layer. The other way, a draw with a shader of ours, is only needed for scaled slices of volumes, which are left out |
| Stencil | `pkg/gfx` had it. Reference and masks are bound apart from the rest, as in NVN |
| Storage buffers | The translator finds the address's place in a constant buffer, and we bind a Vulkan buffer there. Passing raw addresses needs an extension, and would hide from us which memory a shader changes. If the address comes from a game's own buffer nobody says its size, so 64 KB are bound |
| Syncs | A queue's sync is done when the GPU is, or with `switch.graphics.Options.early` when what shaders wrote to buffers is in memory: the GPU may still draw then, from our own copies. `nvnQueueFinish`, a window's texture and freeing memory always wait for the GPU. A look without waiting says "done" early only if a wait for this sync or a later one did. That promises less than NVN does for condition 0, "all commands of the GPU done": a program can notice by the time it takes, and by nothing else that we know of (`switch.graphics.Wanted` goes through it case by case). So it is a setting, and off by default. Conditions that we don't know wait for the GPU. The report says which ones a program uses |
| Compute | The same tables. An indirect dispatch reads its counts on the GPU, but a shader that asks for the counts gets those of the submission |
| Counters | Samples are counted by the GPU; the time is the CPU's at submission. The GPU's own clock would need a conversion that no game showed a need for |
| Render conditions | Decided on the CPU when the draw is recorded, if the numbers are there. If the GPU still has them, a draw goes ahead, as too much is better than a black picture, and a clear waits |
| Present intervals | The thread that presents waits until the last picture has had its turns of 1/60 second. Counting the screen's own turns would make a program twice as fast on a screen with 120 Hz |
| Multisampling | Vulkan's own samples and `Resolve`. The samples are never in the program's memory |
| Separate textures and samplers | The two handles are joined when a draw needs them |
| Transform feedback | Left out: nothing in nxnative's notes says that either game uses it |

## What rests on nxnative alone

We have no game and no driver to compare with. If one of these is wrong, our tests are wrong in the same way:

- Every number of NVN's: enumerations, bits of flags, orders of arguments.
- Where shaders find things: the tables in `c0` and the handles in `c2`, for compute shaders too. Mesa puts them elsewhere, so our shaders were moved there by hand.
- The form of a compute shader's code and control sections.
- Sizes of objects, records and textures, block heights and depths, and the step between rows of linear textures.
- What counters write (a number and a time, 16 bytes), and that a condition compares two of them.

What is ours, and could be wrong differently: in D24S8, the depth is in the low 24 bits and the stencil in the high 8. nxnative doesn't say. Which copies between formats keep the bits instead of the colour is a guess too: see note 35 in `docs/research/09-nvn.md`.

Not from nxnative: the block-linear layout itself and the machine code, which `textures` and `maxwell` compare with public sources.

## What it costs

On a PC in a release build, `llvmpipe` as the GPU, for a frame of 2,000 draws, each with two uniform buffers, a texture, a vertex buffer and indices, and another program after every ten: 10,200 calls.

| | |
|---|---|
| A call that records, without the way from the program to the host | about 50 ns |
| Recording the frame | 0.5 ms |
| Submitting it, on the program's thread | 0.37 ms, or 0.19 µs a draw |
| A call that does nothing | 3 ns |

The way to the host adds 45 ns a call on a fast core of the KONKR, measured before: 0.46 ms for this frame. The render thread's part isn't in the table, because a software GPU hides it; `pkg/gfx` takes about 0.5 µs a draw. Nothing here was measured on a phone.

## Not there

- Geometry and tessellation shaders. A program with one is made, but what it would draw is left out.
- Transform feedback, indirect draws, `DrawTexture`, sparse textures and textures whose pages in a virtual pool are apart, advanced blending and logic operations.
- Clears of some channels only, copies of layers or slices to fewer or more of them, shaders that read a stencil, copies between formats of whole numbers and of fractions that scale or have texels of another size.
- Counters other than samples and times. They write zeros.
- Vertices that stay for more than one instance, 8-bit indices, polygons drawn as lines, more than one viewport.
- Buffers of texels that don't start at a multiple of 256.

`nvnTextureReadTexels` reads the program's memory. What the GPU drew is only there after a copy to a buffer, or another use of that memory: see `pkg/gfx`.

## Tests

`blood test --release systems/switch/nvn` makes the calls on a PC and compares every pixel with what the shaders should give.

| Feature | What is compared, in `feature_tests.blood` |
|---|---|
| Stencil | A shape that only shows where an earlier one marked the stencil; with actions, masks and both sides |
| Copies | Parts, twice the size, mirrored each way, through another format, bits between formats without colours in common for each layout, a texture's own levels and layers, buffers with gaps between rows, clears, and depth at half the size |
| Views | A level, a layer, another format, and swapped channels, of the same texture |
| Kinds of textures | Arrays, volumes, cubes, lines, buffers of texels, linear rows, and blocks a program chose: each texel has a value of its own |
| Samplers | Shadow comparison, borders, separate handles, and handles in a uniform buffer |
| Storage and compute | The numbers that 8 threads wrote, from two uniform buffers and the program's constants; an image and a buffer that a later draw reads |
| Counters and conditions | The number of pixels, times in order, and draws that a condition leaves out |
| Virtual pools | Textures made before there are pages, pages that change between lists, and requests that don't fit |
| Getters | What samplers and views were given, and nothing beside it |
| Comparing | Samplers and textures made twice are the same; with any one thing changed they aren't |
| Events, values, syncs | The numbers in memory after each |
| Multisampling | Edges through the middle of pixels, averaged from four samples |
| State | Blend colour, depth offset and range, discarding, strips that start again |
| The log | Each kind once, and unsupported functions when called |

28 changes that break one of these on purpose each make a test fail. `nvn_tests.blood` has the scene, the sizes and the memory limits. `tests/fixtures/nvn` is a C program that finds the functions by name, has its memory asked for in pieces, and calls a function that isn't supported.

The shaders are machine code in `shaders_tests.blood`, two from Mesa and the rest from the assembler in `maxwell`'s tests. No game has run on this yet.
