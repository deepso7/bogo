# gfx

Draws recorded graphics commands with Vulkan 1.1 or later. It knows nothing about the system the commands come from.

```blood
provide { gfx.C, std.Unsafe } { provide { vk.Calls, gfx.Tiling.None } {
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
- What the GPU draws goes back to guest memory only when a command uses that memory in another way, or with `CopyFromTexture`. Depth textures never do.
- `CopyFromTexture` has written its bytes when a later `Signal` is done.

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

Clang must be 19 or later: the NDK's own is too old for what Blood 0.0.19 writes for `Map`.

## The Vulkan binding

`vk/` is generated. Add names to `gen/wanted.blood`, get the `vk.xml` that `gen/main.blood` names, and run:

```sh
blood run gfx.gen.main -- vk.xml pkg/gfx/vk check.c
aarch64-linux-android31-clang -fsyntax-only check.c    # compares every struct with the C headers
```

Blood 0.0.19 refuses to run a `main` in a package that another package of the workspace depends on, so do this in a copy whose `workspace.blood` only has `pkg/gfx` and `pkg/spirv`.
