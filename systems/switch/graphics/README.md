# switch.graphics

Lets a program draw. Its calls become commands for `pkg/gfx`, and its Maxwell shaders become SPIR-V while it runs.

| File | Job |
|---|---|
| `records.blood` | The structs a program passes, and `decode`, the only place that gives their numbers a meaning |
| `commands.blood` | What other packages record instead: everything `pkg/gfx` can do |
| `lists.blood` | Command lists, jobs and fences in memory that all threads share |
| `programs.blood` | The threads that translate shaders as soon as the program hands them over |
| `translate.blood` | One translation, and its file in the cache |
| `capture.blood` | What each pass of a chosen picture left in its targets, for errors that only one GPU has. Off unless a file asks for it |
| `render.blood` | The thread that owns the GPU: runs lists, shows pictures, starts over after a lost device |
| `system.blood` | Starting, the C functions the program calls, and what the app calls |

```blood
let g = graphics.new_graphics(graphics.Options { cache: folder, screen })?   // no thread or GPU yet
options.functions = graphics.functions(g)                                    // for host.Options
graphics.open_window(g, .Android(window))                                    // for an app with a `gfx.Screen`
graphics.close_window(g)                                                     // before the window goes away
```

## What a program calls

`tests/fixtures/gfx.h` declares it for C. It isn't the Switch's own graphics library: it is the smallest set that such a library can be put on.

| Function | Meaning |
|---|---|
| `bogo_gfx_memory(at, size)` | Lets the GPU use whole pages. The program can't unmap or protect them afterwards |
| `bogo_gfx_program(vertex, size, fragment, size)` | Takes Maxwell code with its headers, and answers a number at once |
| `bogo_gfx_begin()` | A new command list |
| `bogo_gfx_<command>(list, struct *)` | Adds a command: `targets`, `viewport`, `scissor`, `use_program`, `vertex_layout`, `vertex_buffer`, `index_buffer`, `uniform`, `texture`, `state`, `clear_color`, `clear_depth`, `draw`, `draw_indexed`, `read_texture` |
| `bogo_gfx_submit(list)` | Sends it, and answers a fence |
| `bogo_gfx_wait(fence, ns)` | 0 once the GPU got there, 1 if it takes longer |
| `bogo_gfx_present(texture *)` | Shows a texture, and answers a fence. Waits while the program is two frames ahead |

All answer -1 for arguments that make no sense, and always if there is no GPU. Any thread may call them, on any stack. A list belongs to one thread at a time. State stays from list to list.

Uniform slot N is `cN` in the shader. Texture slot N is the handle in word N of `c15`; only the slot counts, the handle isn't read.

`use_memory` and `leave_memory` are for packages that put a library on this one. Ranges may share memory; it's lent once, and given back with the last of them. Both are jobs in the order of the lists, and `leave_memory` waits until the GPU is done and the program's memory has the results.

Packages such as `switch.nvn` don't use those structs. They get a `Writer` from `new_list`, which takes the types of `pkg/gfx` and writes to the list without a lock. `needs` says which buffers, textures and images a program's shaders use, and `origin_of` where each shader finds its address or handle.

A mistake that only shows when a list runs, such as a texture outside the GPU's memory, is logged once. That command is left out and the rest of the list runs.

## Shaders

A program's shaders are translated on their own thread, so a draw waits only if it comes sooner than that. What a shader needs to know but doesn't say, such as attributes that hold whole numbers, is known at the draw; such a variant is translated on the render thread. The driver then compiles the result at the first draw that uses it.

Translations are kept in the cache folder by a hash of the shaders, those facts, what the GPU promises about floats, and `VERSION`. Raise `VERSION` when the translator changes: a test fails until you do. The driver's own compiled code is kept next to them.

A refused shader is logged with every problem and its offset, and its draws are left out.

One thread translates what a program makes while it runs, as fast as it can. When it starts, a program may make thousands at once, and a thread that fills a phone's fastest core for seconds makes it hot: 95 °C on a Snapdragon 8 Gen 3. So from 100 waiting programs on, up to three threads share the work. All stay off the fastest cores, and rest after each program, longer after a larger one. On a PC with 8 equal cores, 2,075 real programs take 1.2 s that way instead of 2.1, with each thread busy for 60 % of the time. The heat that Android reports isn't used: it follows the case, which stays at 44 °C meanwhile.

The driver's compiled code is written two seconds after the first new pipeline, with all that came until then. Compiling happens on the render thread, so a pipeline that wasn't kept costs a pause again in the next run. The apps end without notice, so waiting for a quiet moment would lose them all.

## Losing things

- **The window:** the render thread owns it from the first `bogo_gfx_present` on. `close_window` wakes that thread and returns once it has let go, whatever the program does: the render thread never waits for the program's, so those may be paused, asleep or stuck. Lists still run without a window, and `present` shows nothing. The next window gets the last picture again.
- **The app's own pictures:** a program can first show pictures through a `Screen` with a thread. Its first `bogo_gfx_present` ends that thread, and there is no way back.
- **The GPU:** it is opened again, up to three times in a row without a good frame. State and programs come back. What only the GPU had, such as a target drawn earlier, is gone.

## Not connected yet

The C functions have no compute shaders, storage buffers, images, stencil or samples; a `Writer` has.

## Tests

`blood test --release systems/switch/graphics` needs a Vulkan driver, and checks with the validation layer if there is one: see `pkg/gfx/README.md`. `tests/run.sh` draws with real guest programs.
