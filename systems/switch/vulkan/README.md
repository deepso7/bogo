# switch.vulkan

Vulkan for programs that bring the Switch's own driver for it. Their calls go to this machine's driver.

| File | Job |
|---|---|
| `layer.blood` | The records, and the list of functions a program can call |
| `pass.blood` | Calls that go to the driver as they are, and finding the driver's functions |
| `own.blood` | What we answer ourselves: starting Vulkan, what it can do, queues, memory, pipelines |
| `swapchain.blood` | The swapchain and surface the program sees |
| `presenter.blood` | The real window, and the copies into it |
| `cache.blood` | What the driver compiled, kept from run to run |
| `table.blood` | Vulkan 1.1's 165 commands and 26 of their old names, made by `make_table.py` |

```blood
let v = vulkan.new_vulkan(vulkan.Options { cache: folder })?   // nothing touches Vulkan yet
options.functions = vulkan.functions(v)                        // for host.Options
vulkan.open_window(v, .Android(window))                        // any thread, at any time
vulkan.close_window(v)                                         // before the window goes away
```

## Passed on

Both sides follow the same rules for 64-bit Arm, so the driver reads the program's structs where they are. One C function serves every such command. It hands over eight registers, three floats and three words of the stack, which is more than any command takes; a function ignores what it doesn't expect.

The program's allocator is left out. The driver would call it on a stack and a thread that can't run program code.

A command that the driver lacks stops the run with its name, when it is called. The commands of Vulkan 1.1 also work under their older `KHR` names.

## Answered here

| Subject | What differs from the driver |
|---|---|
| Versions and extensions | Always 1.1, no layers, and only the extensions the Switch has |
| Device features | Those the GPU lacks are turned off and logged once, by their place in `VkPhysicalDeviceFeatures` |
| `vkGet*ProcAddr` | Answers code that the program can call, or 0 and a log line |
| Queues | One lock around everything, because presenting uses the same queue |
| Mapped memory | The kernel learns of it, so that a file can be read straight into it |
| Pipelines | Made with our cache, whatever the program passes |
| Debug callbacks | Accepted, never called, logged once |
| Surface and swapchain | Ours: 1920 by 1080, or 1280 by 720 with `Options.handheld`, 2 to 4 images, FIFO |

## Where checking ends

Our own functions check every pointer and number they read. Calls that are passed on aren't checked: wrong use can crash the driver, as on a Switch, and the crash report names the call. The driver runs in the app's own process, with no more rights than the program already has. To look for mistakes, run with the validation layer, as `tests/run.sh qemu` does.

## Window

The program's swapchain is made of ordinary images. Presenting copies one to the real window: scaled to fit, with black around it. So Android can take the window away, resize or turn it, and the program never hears of it. Without a window its semaphores are used up all the same.

- `vkAcquireNextImageKHR` answers at once with the image that was presented longest ago. Its semaphore comes after the copy in the queue, by an empty submission.
- At most three copies are on their way. That, and the window's own queue, keeps the program from running ahead.
- The app's main thread only leaves a note about the window. `close_window` then waits for a copy that is running, for at most a second or two. If that isn't enough it returns anyway: the driver keeps the window alive until the copy is done, and the next present lets go of it.
- A new window stays black until the program presents again.

## Pipeline cache

It is saved three seconds after the last new pipeline, or after thirty, and when the device is destroyed. The file has a checksum and the driver's identity; any other file is ignored.

## What was compared

- **nxnative** (`dm/gfx/vk/hle_vk.m`) records every call and replays it with Metal. That is needed when the other side isn't Vulkan. Here it would mean copying every struct, and mapped memory couldn't be delayed anyway. From it we took which extensions and surface properties the Switch has.
- **A window thread of our own**, as in `gfx.Screen`, was the plan. Presenting on the program's thread saves two hand-overs a frame, and the program's queue would need the same lock either way. The main thread's wait is limited by a timed lock instead.
- **A real swapchain in the program's hands** saves the copy, 0.20 ms at 1080p on the KONKR (Adreno 750). But the main thread would have to wait for the program at every pause.
- **Copying many calls in one go** isn't worth it: a call costs 45 ns on the KONKR's fast cores, so Hades' 830 a frame cost 0.04 ms.

## Not there

- More than one instance or device at a time. One after another works.
- Queues of more than one family: copies use the program's first queue.
- Protected memory, and sparse binding beyond passing it on.
- `vkGetPhysicalDeviceFeatures2` and other `pNext` chains aren't filtered: a program sees what the driver says.

## Tests

`tests/fixtures/vulkan` is a program made like a game: `nnMain`, SPIR-V, a swapchain, files, a save, a controller and sound. It checks pixels, the order of arguments, threads with small stacks, and a swapchain made anew.
