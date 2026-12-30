# NVN: what it needs, and how we'll meet it

Written 2026-12-23, without a copy of any game. NVN is the Switch's own graphics interface. Most games use it; Hades doesn't. The games meant here are Link's Awakening and Animal Crossing: New Horizons.

**[N]** is measured or stated by nxnative (MIT, commit `90b7cef`), in the file named. **[M]** is measured here. **[S]** is read in another source, linked at the end. **[G]** is a guess until we see a real game.

`02-graphics-and-shaders.md` looked at the same problem before we had a translator or `pkg/gfx`. This file replaces its section 1 and milestones; its notes on formats and layouts still hold.

## Verdict

- **Answer NVN's functions by name.** Don't run the SDK's driver and emulate the GPU underneath it.
- **Record small commands into the game's own command memory, and turn them into `pkg/gfx` commands when they are submitted.** The size of a record is visible to games, so it may not exceed what the real driver writes.
- **Our run-time shader translator is the largest gain over nxnative.** It takes away the search for shaders in game files, and the facts it lacks are known at the draw.
- **What we have fits.** Clearing, drawing, textures, uniforms and showing a picture need no change to `pkg/gfx`, `textures` or `maxwell`, and only an opening in `graphics`.
- **The hard part is still ahead of us: memory that is a texture and a buffer at once, and sparse pools.** Neither can be judged without a game.

## What the two games ask for

| | Link's Awakening 1.1.0 | Animal Crossing 3.0.3 |
|---|---|---|
| SDK, NVN version | 8.2.0, 53 [N] | 20.5.4, 55 [N, G for the version] |
| Shaders in its files | 9,698 [N] | 9,766 [N] |
| Compiles shaders while it runs | It has the compiler (`subsdk0`), but up to the house, beach and menus every shader was in its files [N] | No [N] |
| Known pipelines after a short run | 172 lines in nxnative's list, shaders included [N] | 967 [N] |
| Speed on the Switch | 60, cutscenes 30 [N] | 30 [N] |
| Window origin | Lower left, NVN's default [N] | Not stated |
| Depth range | 0 to 1 [N] | Not stated |
| Also needs | Compute (light culling), storage buffers, stencil in copies, scaled and mirrored copies, 16-bit float shadow and foliage inputs [N] | Render conditions around its clears: wrong ones made every frame black [N]. Movies |
| Doesn't work in nxnative | 2 pixel shaders | 8 geometry shaders, behind the keyboard |

Sources: the README of each in nxnative's `dm/games`. A copy of a game will add to this list.

## The options

### A. Answer NVN's functions by name

A game imports a single function, `nvnBootstrapLoader`. It answers the address of `nvnDeviceGetProcAddress`, and the game asks that for every other function by name. [N: `dm/gfx/nvn/hle_nvn.c`] So the whole interface passes through one place, and `host.address_of` already answers names this way. [M]

nxnative knows 743 names and implements about 420, some of them for the Switch 2. [M, counted in `names.txt` and `hle_nvn.c`] Our first part, a clear and a lit scene, had 139; there are 326 now. [M]

### B. Run the SDK's driver, and emulate the GPU

The driver is in the game's `sdk` module. It asks the system for memory and channels through `nvdrv` and hands over lists of register writes for the GPU. We would answer the first and run the second.

| Part | Size | Public source |
|---|---|---|
| `nvdrv` devices: `nvhost-ctrl`, `nvmap`, `nvhost-as-gpu`, `nvhost-ctrl-gpu`, `nvhost-gpu` | Some 60 calls, with events and a GPU address space | Switchbrew [S] |
| 3D class | 2,558 definitions in NVIDIA's header [M] | open-gpu-doc and Mesa, MIT [S] |
| Compute, 2D and the two copy classes | 1,020 more [M] | The same |
| Small programs the driver loads into the GPU's command reader, which our side would have to interpret | Unknown without the driver | deko3d has its own, zlib [S] |
| Which registers NVN really uses, and how it relies on them | Unknown | None that we may use: the emulators that know are GPL |

### C. Answer by name, but record real GPU commands

It would make record sizes exact by construction. But we'd write commands only to read them back, and no source says exactly what NVN writes for each call. Nothing is won over A with a limit on sizes.

### Compared

| | A, by name | B, the driver |
|---|---|---|
| Work before the first picture | 86 functions, as our fixture has it | The devices, address space, command reader, its programs, and most of the 3D class |
| Object layouts and record sizes | We must keep to the SDK's sizes, and find what games touch directly | Right by themselves |
| New SDK versions | New names, sometimes smaller objects | Mostly nothing |
| What a call means | Plain: "bind this texture" | Must be worked out again from registers |
| Cost of a call | One trip to the host | None: the game's own code writes the commands |
| Cost of a draw | State is known as objects | Every register write is decoded, and state hashed from registers |
| Programs that bring their own driver, such as deko3d homebrew | No | Yes |
| Testable without a game | Yes, with our own C program | The reader, yes. The driver itself, no: we may not ship one |
| When something is missing | The log names a function | The log names a register |

**Choice: A.** B's advantages are real, but its unknowns sit exactly where we have no permitted source and nothing to test with.

**Changes our mind:** a game that spends its frame on calls (see below), one that patches objects in ways we can't follow, or a wish to run homebrew. B would reuse everything below `pkg/gfx` commands.

## How it fits what we have

```
game ─ NVN calls ─► records in the game's command memory
                        │ nvnQueueSubmitCommands
                        ▼
      switch.nvn: follows bindings, pools and programs
                        │ the commands of switch.graphics
                        ▼
      switch.graphics: render thread, translation and its cache, fences, window
                        ▼
      pkg/gfx ─► Vulkan
```

| NVN | Ours |
|---|---|
| Memory pool, buffer address | `add_memory`. The GPU address is the game's own address, as in nxnative |
| Texture, view | `gfx.Texture`, `gfx.View`, with the block-linear layout of `textures` |
| Texture and sampler pool, handle | A table in the pool's memory: number to texture or sampler. Looked up when a list is submitted |
| Program | `graphics` translates it as soon as `nvnProgramSetShaders` is called |
| Uniform slot *r* | `c(3 + r)` in the shader [N: `dmsh_abi.h`], uniform slot `3 + r` in `graphics` |
| Texture slot *r* | The handle at byte `0x20 + 8r` of `c2` [N], so handle word `8 + 2r` in the translator and `graphics` |
| Separate texture *r*, sampler *r* | Bytes `0x168 + 8r` and `0x568 + 8r` of `c2` [N]. Joined when a draw needs them |
| Storage buffer *r* | Address and size at `0x110 + 16r` of `c0` for vertex and `0x510 + 16r` for pixel shaders [N]. Compute shaders have theirs at `0x310 + 16r`, the counts at `0x200`, and addresses of uniform buffers at `0x210 + 16r` |
| The program's own constants, `c1` | The part of its code that the control section points to [N], as a uniform buffer |
| Depth from -1 to 1, NVN's default | `maxwell.Options.signed_depth`, there already. `graphics` passes it on |
| Lower-left origin, NVN's default | A viewport turned around, and the front face with it |
| Sync, events | Fences of `graphics` |
| Window | The game's own textures. `present` of `graphics` shows and paces |

Nothing shared learns about NVN.

## Where ours is better or worse than nxnative's

| | nxnative | Ours | |
|---|---|---|---|
| Shaders | Translated before the game starts. It has to find them in the game's files, with 3,550 lines for the splitter alone and more for each kind of archive, and a missing one draws nothing [N: `dm/gfx/tools`] | Translated when the game hands them over | **Better.** Also for shaders the game compiles itself |
| Facts missing in machine code, such as whole-number attributes | Guessed, with tables for each game: 32 and 33 lines for these two. A wrong guess lost Link's palm trees [N] | Taken from the state at the draw | **Better** |
| First use | Ready, apart from the pipeline | One translation, once on each device | Worse, a little: see below |
| Shader coverage | Ryujinx's translator, used on hundreds of games | Ours, tested on our shaders and Mesa's | **Worse**, until games have shown us what is missing |
| Memory | Textures written by the GPU and read as buffers, sparse pools, large pools: years of cases [N] | One owner for each range, no sparse pools | **Worse** |
| Record sizes | At or below the driver's for the common calls [N: `docs/reference/memory.md`] | The same limit, from the start | Equal |
| Calls | C, called directly | Through our gate, 45 ns on a fast core [M] | Worse in games with very many calls |
| Portability | Metal, with Apple's memory model | Vulkan | Different jobs |

### Measurements

On this PC in a release build, unless it says otherwise. [M]

| | |
|---|---|
| Write a 32-byte record, first use of its memory included | 10 ns |
| Read it back and follow the binding | 4 ns |
| One command through a list of `graphics` (lock, copy, check) | 49 ns |
| Record a draw with its own uniforms in `pkg/gfx` | 0.40 to 0.55 µs |
| Translate a small vertex and fragment shader | 70 µs |
| Translate and store the demo's ten programs, on the target device | 4.6 ms |

What follows from them:

- **Calls.** nxnative counts 1,100 calls a frame in one game's quiet scene, 19,000 in another, and 82,000 to 287,000 in the heaviest. [N] At 45 ns for the gate and 10 for the record, 19,000 calls take 1.0 ms of a fast core. 287,000 take 16 ms, a whole frame at 60. We don't know the number for our two games.
- **Record first, `graphics` at submission.** Many calls replace a binding that no draw used. Following them in 4 ns and passing on only what a draw needs is cheaper than sending each through a list at 49.
- **Translation.** At 0.5 ms a program, a thousand programs take half a second of a thread of their own. They are kept on disk after that.

If calls turn out to be the limit, the cure is to record without leaving the game's side: a few common functions as generated code that writes the record itself. That's an addition to A, not another design.

## Rules the layer must keep

All found by nxnative on real games. [N: `docs/reference/nvn-objects.md`, `memory.md`]

1. **Objects live in the game's memory, at the SDK's size,** which shrank over time: a texture has 0x80 bytes, a texture view 16. What doesn't fit goes elsewhere.
2. **Games copy small state objects** (blend, depth, vertex layout). They hold values only, never our addresses.
3. **Games write into objects without calling.** Buffers have their offset at 0x18 and size at 0x20. The byte at 0x10 of a command buffer is the game's.
4. **Games read objects back.** One copies its samplers through the getters. A getter that is missing doesn't fail there: the program goes on with whatever its stack had, and makes samplers from that. So a missing function that should write something is worse than one that draws nothing.
5. **Virtual pools come first.** Textures and buffers are made in them, and even recorded, before a page is mapped. A list must be read with the pages of the moment it's submitted.
6. **Games hash objects.** Equal samplers must have equal bytes from byte 8 on, so every byte is written.
7. **`GetCommandMemoryUsed` sizes heaps.** Limits, from the driver or, for the texture, from what nxnative found to be enough:

   | Call | Bytes at most |
   |---|---:|
   | Draw, instanced | 16, 24 |
   | Draw with indices | 24 |
   | One uniform buffer | 20 |
   | One vertex buffer | 24 |
   | One texture | 24, with the handle 16 bytes in: one game changes it there |

8. **Booleans define only their low 8 bits.**
9. **A sync that was never used counts as finished,** and a finished one stays finished.
10. **`nvnDeviceGetInteger` must answer the console's numbers,** the version included: some games refuse to start.
11. **The crop may be set on the display layer** instead of the window. Link's Awakening in handheld mode draws 1280x720 into 1080p textures that way. Another large game sets the window's crop to 1280x720 at 0, 0 in handheld mode, and its window's textures stay 1920x1080.
12. **Targets share memory within a picture.** One large game puts shadow maps, the depth buffer and small blur targets of different sizes at the same addresses, inside one virtual pool. Each must be cleared or read back in the right order, or parts of an older picture show through. The clears are sometimes left out by a condition, so a target can start with the bytes of another format and size. Rearranging those on the GPU saves a wait and a trip through guest memory for each.
13. **`CPU_NO_ACCESS` is a promise worth using.** Pools with it hold that game's targets and most of its textures. Without looking for changes there, a picture needs 25 MB compared instead of 228.
14. **Clears can hang on a render condition.** The game clears a target only if something drew there since the last clear: the program writes one number, a timestamp report puts 0 in the other. A timestamp report's count is 0, not the time.
15. **Depth first, then colour where the depth is equal.** The two passes use different vertex shaders, so both must work out exactly the same position. Vulkan only promises that for positions marked `Invariant`. Software drivers do it anyway, so they can't show that the mark is missing. We haven't seen a real GPU go wrong without it: the picture that led here was wrong for another reason.
16. **One small volume can empty a whole scene.** The pass that puts that game's 3D picture on screen has no texture coordinates of its own: it takes them from the pixel's position, and looks colours up in a small volume that was drawn the same way, eight slices at once. So the screen is one plain colour if the position, the volume or reading it is wrong, though the scene itself is fine. The next item says how that happened. `tests/fixtures/nvn` draws to eight slices of a volume, one by one, at once, and with colours from private memory, and says for each whether the slices and a sampler's view of them are right.
17. **Asking for flushed denormals can cost the pixel's position.** Maxwell instructions say whether denormals count as 0 (`Ftz`), and Vulkan has `DenormFlushToZero` for a whole shader. Qualcomm's driver offers that. But in fragment shaders that ask for it, `FragCoord` reads as 0, in x and y. Measured on an Adreno 750, driver 512.762.24, with 48 variants of two shaders: all that ask are wrong and all others right, with and without the driver's optimiser, in volumes and flat images. `SignedZeroInfNanPreserve` is harmless. So `pkg/gfx` doesn't offer flushing on that driver, whatever the version, and the driver decides about denormals. It says that it can't keep them. Nothing in the translator relies on the mode: 16-bit denormals and products rounded toward 0 are done with whole numbers. If a driver did keep denormals, a tiny number would not count as 0 in a comparison or a division. Other versions and other inputs aren't measured.
18. **Slots keep textures that the next shader doesn't expect.** The speech bubbles' shader looks into a flat texture where the colour volume is still bound. It gets 0, and the log says so.

19. **A picture is two lists, and one of them has nearly all the work.** That game shows the last picture in a list of its own, which becomes three small submissions, and then sends one large list. With only three submissions under way, the large list couldn't be recorded before the GPU was done with the last large one, so each always waited for the other. `pkg/gfx` allows eight now. The program itself still waits when it is two pictures ahead.
20. **Shared memory is mostly a corner.** Small blur targets lie at the start of the shadow map's memory, and seven of them take over from it in each picture. Copying older images whole took 94 MB a picture, of which 56 were the shadow map seven times over; the shared bytes are 17. The images differ in format, size and arrangement, so they can't be one Vulkan image or views of it. The game says nowhere that it doesn't need the old contents: it never calls the functions for that.
21. **What a draw costs mustn't grow with the scene.** A scene with 2,000 draws in 64 passes took 70 ms to record on a phone, 35 us for each draw, while 4,096 draws of a simple scene took 0.7 us each on a PC. A made-up picture with as much in it (640 textures, 150 vertex buffers, 60 targets) showed why: for every texture and buffer of every draw, `pkg/gfx` went through everything the GPU had drawn to, to find what shares its memory. That was three quarters of the time. Now a count goes up when anything changes what copies hold, what was looked at since then isn't looked at again, and a draw only gets ready what was set since the last one. On the same PC that made 6 ms of 84. `gfx_tests.speed.main` measures it.
22. **Programs can wait for the list they just sent.** That game sends the large list of a picture, shows the picture, and waits for the list's fence before it sends the next one. So recording, the GPU and the program's own work come one after the other, however many submissions may be under way. The fence can't come earlier, but the GPU can: `pkg/gfx` sends what it has between two passes when the GPU has nearly nothing left to do.
23. **A clear belongs to the draw after it.** Post-processing clears a target and then samples the one drawn just before, which first needs a barrier. No barrier can be inside a render pass, but one that waits to be opened with its clear needn't be opened for it: that costs an empty pass, and the target is stored and loaded once for nothing. In the made-up picture it was one more pass for every small one. A clear that waits is easy to forget, though: nothing says yet that the memory of its target is old. So whatever a draw, dispatch or copy looks at comes after the clear, if it shares memory with the target, be it a texture, an image, a buffer, vertices, indices or the numbers of an indirect draw. A program may also set no targets at all. The console then turns them off, runs the draws and writes no pixels (deko3d's `dkCmdBufBindRenderTargets`, and the null target in Mesa's nvc0). Ours leaves such draws and clears out, one by one, and must not let them reach the targets from before.
24. **Memory with several images needs one order, and a test that doesn't know it.** Of all images in the same memory, the last one written is right, so everything that writes one says so in one place, and a copy that was only made to be read is old as soon as its source is written. Going through the code by hand still missed cases. `random_tests.blood` makes up clears, draws, copies, resolves, shaders and guest writes on ten textures and buffers in 10 KB, compares them with a simple model, and leaves out steps until only those remain that a mistake needs. It found five: the order above, rows landing under their own texture, a clear done while images were on their way to guest memory, the same draw twice that reads its own target, and a buffer that missed what landed while it was looked at. One command can also write the same memory in two ways, as a target and as an image or buffer of its shader. That counts as written only once the draw is recorded, and then the shader's image is the newer one. For two images it can't be decided by the pixel, so what a draw left in its target is lost where such an image has pixels, even if the shader didn't write those.
25. **A draw over everything needs nothing of what was there.** Post-processing draws one large triangle, but nothing says that it covers the target, and moving older contents there first can cost as much as the pass. `covers.blood` proves it: the vertex shader runs on the CPU for the three vertices as the GPU has them, with bounds for how differently a GPU may round, and the middle of each pixel must be a quarter of a pixel inside. The draw is then the same as one after a clear. That holds for one triangle without blending, depth or stencil test, write mask or anything else that leaves pixels out, a position that needs no branches, and a target with one layer that nothing else in the draw shares memory with. All else is moved. Uniforms count too, as the GPU reads them from a copy that nothing writes afterwards. The proof reads that copy, within what is bound, and holds only as long as the draw uses the same one. Infinities, NaN and floats so small that a GPU may take them for 0 prove nothing. Of a target with several levels, the others still have to be right, so only the drawn one is left out of the move. Nor does a counter notice: moves and clears aren't counted. Games like to put the triangle right on the far plane, with a depth calculated as (1 + 1) / 2, and there a bound of any size would be past it. So a sum, difference or product of exact floats stays exact if it fits a 32-bit float: Vulkan has them "correctly rounded", the infinitely precise result rounded so as to be representable (Precision of Core SPIR-V Instructions, in the appendix Vulkan Environment for SPIR-V). That needs `NoContraction`, and floats that no GPU may take for 0.
26. **Tried and left out: waking the program at the fence, and telling Android how long a picture takes.** On an Adreno 750, a thread that waits for the GPU's timeline and wakes the program the moment it's done, and Android's performance hints for the threads that draw, each gave the same rate as without, 19 to 20 pictures a second in one place and 22 in another, over at least four turns of each. The GPU waited longer for work with the waking, 8 ms a picture instead of 6. Leaving out moves gave 4 to 5 % more pictures and took 4 % off the GPU's time in the same runs.
27. **An Adreno isn't clocked by how late a picture is.** Its usual governor looks at how much of the time the GPU is busy. In runs of 440 s it kept 310 MHz at 78 % and 366 MHz at 75 % of a possible 1,050, with no heat limit set. Published measurements of another phone with an Adreno 750 show the same, 310 to 422 MHz at 73 to 83 %. A program that waits for the GPU and then lets the GPU wait for it always looks as if there were time to spare.
28. **A texture that doesn't fit its shader mustn't cost the draw.** Programs bind any small texture where a shader has one that it doesn't look into this time. One large game's particle shaders compare with a shadow map only if a bit in a uniform buffer is set. The bit was never set in the scenes seen, and with the map open an Rgba8 texture is bound there, so a console runs these dispatches as if nothing were wrong. Vulkan wants a texture with depth even then. The same goes for any other shape, kind of number or count of samples than the shader has there. The shader then gets a small texture of `pkg/gfx`'s own in the right shape: depth 1 where it compares, and 0 in all parts elsewhere. Of the program's sampler only the comparison stays, as a border could answer otherwise. A warning says so once. **What a console gives if the shader does look is a guess here.** NVIDIA's class headers have the comparison as a switch in the sampler and say nothing about formats. Mesa's driver for older chips notes that it must be off for textures without depth, so the hardware probably compares the first part of whatever is there. Depth 1 is then what a white texture would give.
29. **An image says which formats it is seen as.** Qualcomm's guide warns that an image which Vulkan may show in any format isn't compressed, and ours all allowed it. They needn't: a texture in another format than sRGB's has an image of its own, and only shaders that write an image need more. Each image now keeps the list it was made with, and a view in a format that isn't there is refused. On an Adreno 750 this took 4 to 5 % off the GPU's cycles for a picture in two places. Its driver doesn't say what it compresses.
30. **A pass that only fills depth leaves its colour targets out.** Games draw depth first with the colour targets bound and every channel masked. The GPU would load and store them for nothing. When a draw is about to open a pass and writes no colour, the rest of the list is looked at, up to where the pass must end anyway: another set of targets, a dispatch or a copy. Only if nothing there draws or clears colour does the pass open without the colour targets, and a fragment shader that does nothing but give colours stays out as well. If something writes colour after all, the pass ends and another one with colours goes on, so the picture is the same; the log says so. Mesa's software driver (26.2.4) has a bug nearby: after a pipeline without colour targets, it takes the first target's channel mask for all of them. SwiftShader doesn't.
31. **A draw can read the target it draws to.** NVN takes a texture that is also a colour target; Vulkan leaves undefined what a shader then sees. A game's camera does it: one draw with one program for all its filters reads the finished picture, an `Rgb10a2` target, from the target itself. Without that draw only what comes after it was seen, such as darker edges. **Known:** NVIDIA's OpenGL extension for this (`NV_texture_barrier`) promises that a shader sees what earlier draws wrote if there is a barrier between them, and each pixel is then written once at most. **Guesses:** that NVN's texture barrier means the same, that programs which do this set one, and that nobody relies on what triangles of one draw see of each other. Whether the camera's program reads only its own pixel or others too isn't known. The copy is right for both. So such a draw gets a copy of the target, which is right wherever that promise holds, and once an NVN queue has seen a barrier it turns on `ShareOwnTargets` so draws share a copy until the next barrier, change of targets, clear, copy, update or dispatch (including across command handles, internal list splits and pass-by-pass captures). One large game's decals need that: over 100 draws in one pass read two or three of the targets without a barrier between them, and a copy for each draw ended the pass every time. Queues that never set a barrier and direct `pkg/gfx` callers keep sharing off, so each draw sees what the one before it wrote. The copy is of the one level and layer the shader sees. A view of several is taken to look at the others, which is how programs make smaller levels. Depth that the draw also writes, images without a sampler, several samples and volumes are still refused, and the log says which slot and target it was. The copy ends the render pass, so the work line counts them.
32. **A copy isn't always bit for bit.** On an Adreno 750, Qualcomm's driver rewrites NaNs when it copies half-float images: 7C01 and 7C06 come back as 7E00. So a check that compares an image with one that was copied once more must allow for that first, and other data can lose bits if it goes through such an image.
33. **Some jumps are only taken together.** NVIDIA's compiler sets bit 7 of `BRA` in some pixel shaders; Mesa calls it `allWarp`, envytools `u`. It doesn't say that the threads agree, but that the jump needs all of them: in one game's shaders, code behind such a jump tests the same predicate again, which it otherwise wouldn't have to. So what follows is right for a thread that wanted to jump, and jumping saves time. Which threads share a warp is up to the hardware, so a program has to be right both ways. We never take one. Asking the quad was wrong: in a branch that some pixels don't reach, `OpGroupNonUniformQuadSwap` reads pixels that aren't there. And each pixel for itself would be wrong where the code samples a texture, because those that left are missing from the derivatives. 163 of 9,577 pixel shaders of that game have one: 226 jumps, all forward. Run with random inputs in an evaluator, a thread that wanted to jump got the same colours either way at all 134 that were reached; 84 can't be wanted (a plain jump with the same guard comes before) and 8 weren't reached. Where one is wanted, not jumping costs 5 or 6 instructions more and no texture. One that goes back is refused, as a loop could wait for the others with it.
34. **Programs deduplicate.** One searches its sampler pool with `nvnSamplerCompare`, and registers a new sampler only if none is equal; `nvnTextureCompare` guards a texture's entry the same way. [M, from its code] Two textures are the same if all that was chosen is and the texels are at the same address, swizzle included. [N]
35. **A copy converts where it can, and keeps the bits where it can't.** `nvnCommandBufferCopyTextureToTexture` between two colour formats gives the same colour. Between whole numbers and fractions, or compressed blocks and texels as large as a block, there is no such colour, and the console's copy engine only knows blocks of bytes [S, deko3d], so the bits stay. That NVN chooses this way between them is a guess. [G] Such a copy goes through a buffer, the only way that Vulkan allows for every pair.
36. **`nvnDeviceWaitForError(device, nanoseconds, info)`** blocks until the GPU reports an error, or the time is up, and answers 0 then. [S, S2Arm's notes on a driver that a game brought] A thread may call it in a loop, so an answer at once would keep a core busy.
37. **A program can draw compressed blocks.** One large game compresses on the GPU at its start: it draws to one slice of a BC4 volume through a view as `RGBA16UI`, a texel for each block. NVN's rule for the size of such a view isn't known here; one texel for each block is a guess, the same as Vulkan's rule for views of compressed images. Vulkan could only view them that way with a flag that not every image format allows, so ours is a second image over the same memory, and the compressed one takes its bytes before it's sampled. It has only the first levels: the last ones of a compressed texture are all one block, more of them than a texture of so few texels can have, and with sides that aren't powers of two the sizes stop matching earlier.
38. **Colour targets can have gaps.** `nvnCommandBufferSetRenderTargets` takes null pointers among its textures. One large game passes one for each number that a pass doesn't use, and counts up to the last that it does. The others keep their numbers, which are those of the shader's outputs, and the depth target stays. What a draw writes to a gap goes nowhere; that a clear of one does nothing is a guess.
39. **Buffer bindings can run past the end of their memory pool.** One large game binds a 288-byte piece at offset `0x1a00` of an 8 KB pool with a declared size of 1,872 bytes (`0x750`), sticking 336 bytes past the pool's end, and its shaders only read within the allocated piece. `nvn` clamps buffer bindings (`real_part`) that start inside a registered memory pool to the end of contiguous registered memory; addresses outside every pool are left unclamped so `pkg/gfx` still refuses them. Vulkan's `robustBufferAccess` returns zero for any read past the clamped end.

## Shared memory: what is still wrong

Rare, and no worse than before images had an order. None was seen in a game.

- A condition asks for a number that the GPU wrote, other than a count: with a shader, a copy or a draw. If it's known to be on its way, a draw goes ahead without looking. If it's still in an image, or a clear waits, the old number in guest memory counts. On the console the GPU looks when it gets there. Waiting for such numbers needs care: an image with several samples never gets to guest memory, copied rows have gaps between them, and a draw mustn't wait for a count because of either.
- One command writes the same word as a pixel and through a buffer: either can win.
- A shader's image and the target of the same draw overlap: see 24.
- A texture with several samples isn't used for 600 submissions while a new texture takes over its memory: resolving it later gives zeros.
- A texture whose format the GPU can't store as it is, filled only by copies on the GPU, isn't used for 60 submissions while a new texture takes over its memory: its contents are lost. Found by reading, not tested.

## What can be tested without a game

| | How |
|---|---|
| Object sizes, record sizes, hashes, lookup by name | Unit tests |
| Every call's effect on a picture | Our tests make the calls and compare pixels on a PC, with the Vulkan validation layer |
| Real shaders | Mesa compiles our GLSL to the same machine code; its handles are moved to where NVN's compiler puts them |
| Calls from ARM64 code, on its own threads and stacks | A C program of ours, on the emulator and the device |
| Record sizes against the driver | Only nxnative's numbers |
| Which functions a game asks for, and in what order | **Needs a game.** What isn't supported is logged once, when it's called |
| NVIDIA's compiler: what it writes that Mesa doesn't | **Needs a game** |
| Memory used as texture and buffer at once; sparse pools | Our own cases can be tested; which ones matter **needs a game** |

## Order of work

1. **Done:** device, pools, buffers, textures, programs, command buffers, queue, sync, window: a clear and a textured, lit scene, from our own program. Depth from -1 to 1 in `graphics`. See `systems/switch/nvn`.
2. **Done:** storage buffers, stencil, compute, multisampling.
3. **Done:** views, copies, clears of textures, events, counters, render conditions.
4. **Done:** separate textures and samplers.
5. With a game: its first run logs every function and kind of argument that isn't supported. Fill the gaps in the order it meets them.

## Sources

- nxnative: https://github.com/seedds/nxnative, MIT.
- NVIDIA's class headers: https://github.com/NVIDIA/open-gpu-doc, MIT. Mesa carries the same files.
- deko3d: https://github.com/devkitPro/deko3d, zlib. A homebrew library for the same GPU, by people who studied NVN.
- S2Arm: https://github.com/jhaizhou-ops/S2Arm, Apache 2.0. Only for note 36; nothing copied.
- Switchbrew: [NV services](https://switchbrew.org/wiki/NV_services).
- Not used: emulators under the GPL.
