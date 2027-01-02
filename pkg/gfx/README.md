# gfx

Draws recorded graphics commands with Vulkan 1.1 or later. It knows nothing about the system the commands come from.

```blood
provide { gfx.C, std.Unsafe } { provide { vk.Calls, gfx.WatchCalls, gfx.Tiling.None } {
    let g = gfx.Gpu.open(gfx.Options {})?
    g.add_memory(gfx.Memory { span, host })?          // guest memory, and where the host sees it
    let program = g.add_program(vertex, .Some(fragment))?
    g.submit(commands)?                               // checks the list, then runs it
    g.wait(signal)?                                   // or `is_done`, `wait_all`
    let pixels = g.read(slice)?
    g.close()
} }
```

A system provides:

- **Commands:** `Command` values with guest addresses (`records.blood`).
- **Shaders:** SPIR-V with the slots and locations it uses (`gfx.Shader`).
- **A `Tiling` layer**, if its textures aren't linear. `systems/switch/textures` is an example.

What to know when recording:

- Guest memory is compared with what the GPU last got, once per submitted list and range. The guest may change it between lists, but not while a list that uses it runs.
- Commands see what those before them did, however they did it: draws, dispatches, copies and indirect records wait for each other where they have to.
- `set_quiet` names memory the guest promises not to write. Copies of it are only compared after commands wrote there.
- `Options.watcher` can tell that nobody wrote a page since a copy was made of it, and then it isn't compared (`watch.blood`). Several copies can be in one page, so each keeps the number of its own last look. With mode 2 everything is compared all the same, and the watcher hears whether it was right. Off unless the host gives one.
- `work` counts draws, bytes and the time of each kind of work, to find out what a picture costs.
- What shaders write to buffers is in guest memory once a later `Signal` is done. What they change next to the guest's own writes is merged byte by byte.
- With `Options.early`, those bytes go to guest memory right behind the last write of a list, and `has_results` says when they are there, though the GPU may still draw. A guess says which write is the last; a signal waits for the last copy that was really recorded, whatever was guessed. An early copy without memory is made at the signal instead. If the driver refuses to begin, end or take any submission, the GPU counts as lost, after the copies to guest memory that it already had. What shaders wrote without one yet is lost, even if the driver took their submission. Without memory for the copy at a signal, it is made in small parts with what is there. `Early.Check` copies again at the signal and compares. Early copies whose memory is used again before that are set aside, at most 16 MB. What it couldn't compare is counted by reason (`early.blood`).
- With `Options.cut_passes`, a long pass is sent in parts, at most three times for each picture, if the GPU has nothing left to do and most of the last pictures took longer than `set_pace` says. Call `set_pace` before each new picture. Passes with several samples, with targets that shaders read, or with different images in the same memory are never cut, nor are draws with a condition, or counted ones on a GPU that can't count exactly. See `cutting.blood`.
- What the GPU draws, or writes to images, goes back to guest memory only when a command uses that memory in another way, or with `CopyFromTexture`. That includes depth and stencil. Targets that overlap are kept in order of age, so one that is cleared before anybody reads it never goes back.
- A target or texture in memory where the GPU drew something else takes over those bytes on the GPU, with a small compute shader, if the layout has a formula (`Tiling.steps`). Volumes, stencil and textures with several samples still go through guest memory, and so does everything the guest wrote to as well.
- `CopyFromTexture` and `WriteCount` have written their bytes when a later `Signal` is done.
- `SetConstants` brings a uniform buffer's bytes with the command, for what isn't in guest memory.
- `SetCondition` compares two numbers in guest memory when a draw or clear is recorded. While the GPU still has to write one of them, a draw goes ahead and a clear waits.
- Several colour targets can be in the same memory, as one texture or as textures with other formats or sizes, if each draw writes only one of them. The pass has just that one, and starts again when another is written. A draw that writes two of them is left out, and the list goes on; `take_skipped` says which.
- `CopyTexture` scales, mirrors, and converts between colours. Depth can be scaled and mirrored too, but only into the same format. Between formats that have no colours in common (whole numbers and fractions, compressed blocks and plain texels, depth without stencil and colours), it copies the bits if blocks are as large, without scaling. It can copy inside one texture, but not onto what it reads. Bits that go into depth can be any number only on GPUs with `VK_EXT_depth_range_unrestricted`; others refuse them.
- `Announce` writes or adds a number when everything before it is done.
- Textures with several samples exist only on the GPU, and start as 0. `Resolve` turns them into ordinary ones.
- `add_memory` can cover memory that is known already, and `remove_memory` takes back any part. Guest memory then has all that the GPU did there. It only waits for the GPU if something used that part.
- A target whose memory something else used last gets that first, which costs a move on the GPU. If the next draw surely paints all of it, that is left out (`covers.blood`). `set_covering` turns that off, or has each such draw checked.
- When `is_lost` says the GPU stopped working, nothing works any more but `remove_memory` and `close`. Open a new `Gpu` and give it everything again.
- Restarting strips in lists of points, lines and triangles needs `VK_EXT_primitive_topology_list_restart`. Without it, the highest index is an ordinary one there.
- ASTC, BC and D24S8 textures are converted on the CPU for GPUs that lack them.

Not supported, and refused with an error: sampling a depth texture while testing against it, and resolving depth. There is no way to ask for alpha to coverage or sample masks.

## An app's window

`gfx.Screen` shows an app's pictures in a window that turns, changes its size and goes away. `screen.blood` has the rules for threads and lifetimes:

```blood
let screen = gfx.Screen.start()?                // once; it has a thread of its own
screen.open_window(.Android(window))            // onNativeWindowCreated
screen.window_resized()                         // onNativeWindowResized and onConfigurationChanged
screen.show(pixels, width, height)              // any thread; RGBX without gaps, copied before it returns
let (width, height) = screen.size()             // the window, to find what is under a finger
screen.close_window()                           // onNativeWindowDestroyed; waits until the window is free
let why = screen.problem()                      // not empty if the GPU can't be used
```

A thread that draws with its own `Gpu` needs a `Screen` without a thread. The app's side stays the same, except for `show`:

```blood
let screen = gfx.Screen.without_thread()?       // once
let again = screen.follow(mut g)?               // drawing thread, before every frame; true if the last frame must be shown again
g.submit(commands)?                             // with a `Present`
screen.leave(mut g)                             // drawing thread, when it ends or fails, before `g.close()`
```

One `Gpu` owns the window at a time, and others are refused until it leaves. `close_window` waits for the owner to follow or leave, so the drawing thread must not call it.

A program that called `show` can start to draw with its own `Gpu` later: `screen.hand_over()` ends the thread of `Screen.start`, and when it returns, nothing uses the window until the program's thread follows. The app needn't open the window again. There is no way back, except to `stop` this `Screen` and start another.

`systems/switch/gfx_tests/card` is a small app that does this. Build it like `scenes` below, as `gfx_tests.card.main`, with `cc-app` and `build_apk` from `tests/run.sh`.

## Tests

`blood test --release pkg/gfx` draws with whatever Vulkan driver there is. To have the Khronos validation layer check every call as well, which the tests then require to stay silent, install it or point to it:

```sh
export VK_LAYER_PATH=<folder with VkLayer_khronos_validation.json> VK_LAYER_VALIDATE_SYNC=1
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json   # Mesa's software driver
```

`systems/switch/gfx_tests` draws scenes with the Switch's shaders and texture layout. Its `main` runs them on Android, with an extra test of an `ANativeWindow`:

```sh
BLOOD_CC=<cc-android, as in tests/run.sh> blood build --release --target android-arm64 -o scenes gfx_tests.main
adb push scenes /data/local/tmp/ && adb shell /data/local/tmp/scenes
```

`gfx_tests.speed.main` measures frames of 4,096 simple draws, and of a picture with as much in it as a game's, in the same way, or on Linux with `blood build --release -o speed gfx_tests.speed.main`. `Gpu.times` splits the time of the drawing thread into recording, submission and waiting.

`astc_tests.blood` compares the ASTC decoder with hashes of what Arm's `astcenc` 5.2.0 makes of the same random blocks.

Clang must be 19 or later: the NDK's own is too old for what Blood 0.0.19 writes for `Map`.

## The Vulkan binding

`vk/` is generated. Add names to `gen/wanted.blood`, get the `vk.xml` that `gen/main.blood` names, and run:

```sh
blood run gfx.gen.main -- vk.xml pkg/gfx/vk check.c
aarch64-linux-android31-clang -fsyntax-only check.c    # compares every struct with the C headers
```

Blood 0.0.19 refuses to run a `main` in a package that another package of the workspace depends on, so do this in a copy whose `workspace.blood` only has `pkg/gfx` and `pkg/spirv`.
