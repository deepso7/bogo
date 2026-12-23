# 03: Input formats, build pipeline, Android app shell

Research for a new ahead-of-time Switch 1 → Android arm64 porter written in Blood.

**Sources.** Peanuts Native at `f96bf82a4` (paths prefixed `PN:`) and Blood at `ece651d` (paths prefixed `BL:`), both under `.repos/`. Installed compiler: `blood 0.0.19`. Web pages were read on 2026-12-23.

**Labels.** **[V]** means verified in source, in a fetched public page, or by a command run here. **[I]** means inferred. "Proposed" marks a design suggestion. Nothing was run on a phone.

## 0. Findings that change the design

1. **"Homebrew NRO" and "retail dump" need different host front ends.** Peanuts replaces the game's SDK imports by symbol name. It does not implement Horizon IPC: unhandled system calls, including `ConnectToNamedPort` and `SendSyncRequest`, are logged and "return success" (`PN:dm/host/hle_svc.c:1042-1046`) [V]. A libnx homebrew NRO links its runtime statically and starts by opening `sm`, `applet`, `hid`, `time` and `fsp-srv` over IPC ([libnx init.c](https://raw.githubusercontent.com/switchbrew/libnx/master/nx/source/runtime/init.c)) [V]. An ordinary homebrew NRO is therefore a good **parser and rewriter** input but a poor first **boot** target. The first boot target should be a self-made module.
2. **No crypto is needed for version 1.** A dump folder or an NRO needs LZ4 block decoding, SHA-256 and little-endian parsing. Blood has all three.
3. **One Blood code base can replace the on-phone toolchain.** Peanuts ships CPython, Capstone, a .NET NativeAOT translator and several C libraries in the APK.
4. **The rewritten game code is data, not a `.so`.** The host copies it into anonymous memory, then makes it read+execute. No linker, compiler or ELF writer is needed on the phone.
5. **A first app can have zero Java.** Java/Kotlin becomes unavoidable for a foreground service and for listener callbacks such as audio focus.
6. **Blood has gaps in this slice:** no public AES primitive, no AES decryption or XTS, no ELF/NSO writer, no APK alignment, no audio device output, no gamepad axes, and no JNI thread attach.
7. **Blood's Android libraries already have 16 KB alignment.** A test `cdylib` built here had `0x4000` on every LOAD segment, even with NDK 27.1.

## 1. Input containers and formats

### 1.1 Summary

| Format | Transformation needed | Peanuts evidence | Version 1? |
|---|---|---|---|
| Dump folder | Path discovery only | `PN:scripts/pack_dump.py:1-24` | **Yes** |
| NSO | Header, 3 segments, LZ4 block, SHA-256 | `PN:dm/tools/nso.py:100-150` | **Yes** |
| NRO | Header, file is the image | `PN:dm/tools/nso.py:118-133` | **Yes** |
| MOD0 / dynamic section | Relocations, symbols, imports | `PN:dm/host/loader.c:465-466` | **Yes** (CPU/host report) |
| NPDM | Read the program ID at `ACI0+0x10` | `PN:scripts/pack_dump.py:39-44` | **Yes**, small subset |
| RomFS as a folder | Path lookup | `PN:scripts/pack_dump.py` | **Yes** |
| RomFS image (raw) | Directory and file tables | `PN:dm/peanuts/import/nx_nca.c:853-895` | Yes, for NRO assets; small |
| NACP | Title, publisher, version, languages; sometimes raw deflate | `PN:dm/tools/nacp.py:15-30` | Optional |
| Plaintext NSP | PFS0 + unencrypted NCA3 + CNMT | `PN:dm/tools/nsp.py:1-13` | Second |
| NSP / XCI (encrypted) | PFS0 / HFS0, NCA, AES, tickets, CNMT | `nx_nca.c:164-248`, `:724-782` | Later |
| NCA patches (BKTR), sparse, compressed | Bucket trees, AES-CTR, LZ4 | `nx_nca.c:327-535` | Later |
| NCZ / XCZ | zstd, solid or block | Peanuts importer | Later |
| NUP | Third-party container; SHA-256, zstd | `PN:dm/tools/nup.py:25-34` | Not needed |
| NRR | List of permitted NRO SHA-256 values | `PN:scripts/pack_android.py:9-11` | When a game uses `nn::ro` |

### 1.2 Dump folder [V]

```
base/{exefs,romfs}/
updates/<decimal version>/{exefs,romfs}/
dlc/<DLC title ID>/<version>/romfs/
```

- Peanuts also accepts the console's nested layout, `base/program/<index>/{exefs,romfs,control,meta}/` (`pack_dump.py:4-14`).
- `exefs` holds `main`, `main.npdm`, `sdk`, `rtld` and `subsdk*`.
- An update's RomFS is the **complete patched tree**, never an overlay on the base (`pack_dump.py:12-13`). An update may omit its RomFS, in which case the base's is used.
- The title ID comes from `main.npdm`: magic `META`, ACI0 offset and size at `0x70`, program ID at `ACI0+0x10` (`pack_dump.py:39-44`).

### 1.3 NSO [V]

Peanuts and [switchbrew NSO0](https://switchbrew.org/wiki/NSO) agree on the layout.

| Offset | Meaning |
|---|---|
| `0x00` | `NSO0` |
| `0x0C` | Flags: bits 0-2 compressed, 3-5 check hash, 6 execute-only, 7 ZBIC |
| `0x10`, `0x20`, `0x30` | text, rodata, data: file offset, memory offset, size |
| `0x3C` | BSS size |
| `0x40` | Module ID (build ID), 0x20 bytes |
| `0x60` | Three compressed sizes |
| `0xA0` | Three SHA-256 values over **decompressed** segments |

- Compression is a raw LZ4 block with a size known from the header, not an LZ4 frame.
- Flag bit 7 (system 22.0.0+) selects a zstd-based Nintendo variant. Version 1 should reject it by name. A standard zstd decoder should not be assumed to work: Peanuts carries a separate `libzbicdec` for it (`nso.py:38-54`).
- Checks worth keeping: page alignment, non-overlap, size caps, truncated input, and a maximum LZ4 ratio of 255 (`nso.py:101-118`).

### 1.4 NRO [V]

- `NRO0` is at `0x10`, size at `0x18`, flags at `0x1C`, segment pairs at `0x20`, BSS at `0x38`, build ID at `0x40`.
- The segments are uncompressed, whole 4 KB pages and contiguous. The first `size` bytes of the file are the memory image (`nso.py:118-133`).
- Homebrew may append `ASET` after `size`, with an icon, NACP and RomFS ([switchbrew NRO](https://switchbrew.org/wiki/NRO)).
- Flag bit 1 (23.0.0+) marks a compressed NRO, which Peanuts refuses.
- The header sits **inside** text. The rewriter must not decode the metadata as instructions; Peanuts hit this (`PN:peanuts-docs/reference/rewriter.md:358`).

### 1.5 Entry conventions [V]

From the [Homebrew ABI](https://switchbrew.org/wiki/Homebrew_ABI):

| Input | X0 | X1 |
|---|---|---|
| NSO process | 0 | Main thread handle |
| Homebrew NRO | Loader config pointer | `0xFFFFFFFFFFFFFFFF` |

The NRO config must include `EndOfList`, `MainThreadHandle` and `AppletType`. An NRO returns to the original LR; if that is null it calls `svcExitProcess`.

Retail NROs loaded with `nn::ro` are plug-ins, not processes. The two uses of the same format need separate modes in the tool.

### 1.6 Encrypted containers (later) [V]

- **PFS0 / HFS0:** entry sizes `0x18` and `0x40` (`nx_nca.c:164-179`). XCI has `HEAD` at `0x100` and its root HFS0 offset at `0x130`; Peanuts uses only the secure partition (`:222-238`).
- **NCA header:** `0xC00` bytes, AES-128-XTS in `0x200` sectors using `header_key`. NCA2 and NCA3 number the later sectors differently (`:739-742`).
- **NCA sections:** AES-128-CTR. The content key comes from the key area through `key_area_key_{application,ocean,system}_NN`, or from a ticket through `titlekek_NN` (`:753-760`). These are key **names** only.
- **Section types:** PFS0 (ExeFS) and IVFC RomFS, whose data is hash level 6 (`:777-778`).
- **Updates:** BKTR combines base and patch sections. This is why "just decrypt the update" is insufficient.

| Primitive | Needed for |
|---|---|
| SHA-256 | NSO, pack keys, later NCA names |
| AES-128 ECB decrypt | Key areas and title keys |
| AES-128-CTR | NCA section bodies, with random access |
| AES-128-XTS decrypt | NCA headers |

Peanuts implements these in one file from FIPS-197 and FIPS 180-4, with portable, AES-NI and ARMv8 paths (`PN:dm/peanuts/import/nx_crypto.c:1-26`).

**Recommendation.** Version 1 takes a dump folder or one NSO/NRO. Keep container readers in a separate package that outputs the same virtual file tree, so adding NSP support changes no later stage. A plaintext NSP is the natural second step because it needs no keys.

## 2. Build pipeline

### 2.1 What Peanuts does [V]

| Step | Work | PC tools | Phone tools | Output |
|---|---|---|---|---|
| Import | Resolve base, update, DLC | Python | C importer, Python | Virtual or extracted tree |
| Rewrite | Decode and rewrite each module | Python 3.14, Capstone 5, lz4, zbic | CPython 3.14.6, Capstone 5.0.7, lz4, native helpers | `patched.bin` + tables |
| Split | Find shaders in RomFS and code | Python and codecs | Same, plus `libcra`, `libunoodle` | Shader package |
| Shaders | Maxwell to SPIR-V, validate | .NET 10, `spirv-val` | NativeAOT translator, SPIRV-Tools | `dmsh_vk.lib` |
| Pack | Check, write manifest, publish | Python | Python | `android-pack/` |
| Host build | Compile runtime and APK | NDK, CMake, Gradle | **None** | APK |

Evidence: `PN:android/environment.yml`, `PN:android/ondevice/build.sh:1-20`, `PN:scripts/pack_android.py:1-34`.

- **Python is embedded on the phone.** The library, standard library and native modules are bundled by `ondevice/build.sh`.
- **There is no compiler on the phone.** The rewriter emits machine code directly.
- **Work can run in process or in workers.** Peanuts notes that an app may not start its own downloaded programs and that its process must not fork (`pack_android.py:29`). Workers from the APK go through `/system/bin/linker64` (`PackService.java:1083`, `:1385`). Android documents the matching rule: apps targeting API 29+ cannot `execve()` files in their writable home ([Android 10 changes](https://developer.android.com/about/versions/10/behavior-changes-10)).

### 2.2 Peanuts pack [V]

```
<title ID>-work/android-pack/
  <module>.patched.bin
  <module>.fixups.tsv, .gates.tsv, .sites.tsv, .cuts.tsv, …
  <module>.android.key          written last for each module
  nro.tsv, nro<i>.patched.bin   run-time NROs
  shaders/v-<chain>/dmsh_vk.lib
  game.tsv
  pack.tsv                      written through a partial file, then renamed
```

- RomFS and DLC are referenced by path, not copied (`pack_android.py:18`).
- `patched.bin` holds the image plus generated patch code. `fixups.tsv` starts with layout facts: `PATCH_OFF`, `TEXT_END`, `RO_OFF`, `DATA_OFF`, thread-slot indexes and `BUILD_ID` (`PN:dm/tools/patch_nso.py:2972-2993`).
- The rewrite key is SHA-256 over the tools, module and profile inputs (`pack_android.py:215-241`).
- The format number never changes. New facts are optional rows that old readers skip (`PN:peanuts-docs/reference/packing.md:176-185`).

### 2.3 How native code is loaded [V]

1. The APK loads the generic host and JNI shim as ordinary `.so` files.
2. The host reads `<module>.patched.bin` into a buffer.
3. It reserves anonymous read-write memory, using an arena so modules sit next to each other as on the console.
4. It copies the image, installs its state page and applies start-time patches.
5. It changes text and patch areas to read+execute, rounded to 16 KB (`PN:dm/host/loader.c:921-953`).

Points to carry over:

- Never keep a page writable and executable at the same time.
- Clean the data cache and invalidate the instruction cache after copying or patching. Peanuts does this in `loader.c:866` and `:894` [V].
- NSO segments are aligned to 4 KB, but Android pages may be 16 KB. If text shares a 16 KB page with writable data, one protection cannot suit both. The packer must detect this and move the text into the generated area or reject the module. [I]
- Anonymous memory avoids needing an ELF writer. [I] It costs private memory equal to the image. A later version could map page-aligned pack sections from a file.

### 2.4 Proposed Blood pipeline

Use one library for all stages, called by the PC command and the phone app:

```
open input → identify → load modules → analyse → rewrite → verify
          → index RomFS → find shaders → translate → write pack → publish
```

| Topic | PC | Phone |
|---|---|---|
| Program | `bogo` executable | Same packages inside `libbogo.so` |
| Python, .NET, Capstone | None | None |
| Compiler | Blood + NDK, only to build **our** app | None |
| Parallel work | Threads | Threads in the app process |
| Resume | Keyed stage outputs | Same files |

Do PC packing first. It gives repeatable output and easy inspection. Require phone output to be byte-identical to PC output before exposing it to users.

[I] Peanuts uses worker processes partly because of Python and memory isolation. A Blood worker thread is simpler, but a crash then ends the packing process. Put packing in a separate Android process once a service exists.

## 3. Minimum Android shell

### 3.1 What Peanuts uses [V]

- `minSdk 31`, `targetSdk 35`, `compileSdk 36`, NDK 28.2 (`PN:android/app/build.gradle:464-471`).
- A separate `:game` process, landscape activity, `extractNativeLibs=false`, `allowNativeHeapPointerTagging=false` (`AndroidManifest.xml:33-34`, `:165`).
- The host starts on its own large-stack thread (`nxlaunch.c:386-420`).
- Surface callbacks pass a new `Surface` or null (`GameActivity.java:2009-2012`).
- Java handles keys, axes, audio focus, storage access, services and a very large launcher.

### 3.2 Blood's existing Android layer [V]

- `BL:pkg/ui/android` supports a zero-Java `NativeActivity` (`android:hasCode="false"`).
- Its host is C23, not Blood: 5,764 lines in six production files, excluding the test. `native_activity.c` alone is 2,388 lines.
- It handles lifecycle, native window, input queue, focus, config changes and low memory (`native_activity.c:2365-2380`).
- It is a UI host. Gamepad A becomes Enter (`:1811`), and the only axes read are scroll axes (`:1471-1472`). There is no stick, trigger or multi-controller support.
- `BL:pkg/jni` is pure Blood and covers classes, methods, references, strings and byte arrays. It has no wrappers for `AttachCurrentThread`, `GetEnv`, `GetJavaVM` or `RegisterNatives`.

### 3.3 What needs Java or Kotlin

| Need | Zero Java? | Approach |
|---|---|---|
| Start, lifecycle, window | Yes | `ANativeActivity_onCreate` and callbacks |
| Vulkan surface | Yes | `ANativeWindow` |
| Touch, keys, sticks | Yes | `AInputQueue`, `AMotionEvent_getAxisValue` |
| Audio output | Yes | AAudio; Peanuts already uses it (`hle_audio.c:160-258`) |
| Read-only APK assets | Yes | `AAssetManager` |
| App-private files | Yes | Paths in `ANativeActivity` |
| Vibration, open a settings page | Yes, by JNI [I] | Call framework methods |
| All-files access | Yes, by JNI [I] | Check status, start the settings intent |
| Separate game process | Yes | Manifest `android:process` |
| File picker result | **No** [I] | Override `onActivityResult` |
| Foreground service | **No** [I] | Needs a `Service` class in the APK |
| Audio-focus listener | **No** [I] | Needs a Java object implementing the interface |
| Controller connect/disconnect listener | **No** [I] | Same; polling is a zero-Java fallback |

### 3.4 Proposed stages

**Stage A: zero Java.**

- `NativeActivity`, `hasCode="false"`, one `libbogo.so`.
- Pack in the app's external files directory, pushed with `adb`. No storage permission needed.
- Run the game thread separately with an explicit stack size. Never block Android's main thread.
- On window destruction, stop presenting and **wait** until the renderer releases the window before returning.
- On pause, stop audio and guest time according to one host-owned state machine.
- Lock to landscape and handle orientation, screen-size and density changes without restarting.
- Set `allowNativeHeapPointerTagging="false"`. Guest code must not receive tagged pointers (`AndroidManifest.xml:22`).

**Stage B: a small Kotlin or Java shim.** Add one activity subclass, one service and one callback bridge. Keep all decisions in Blood.

**Storage.** `MANAGE_EXTERNAL_STORAGE` permits direct paths to shared storage after the user enables it in Settings, and Google Play limits its use ([Android documentation](https://developer.android.com/training/data-storage/manage-all-files)). It suits large existing dumps because the host needs ordinary random file access. It is not needed in stage A.

**Foreground services.**

- Playing in the foreground does not require one. Peanuts adds a `mediaPlayback` service to hold a game process (`AndroidManifest.xml:41`).
- Long phone builds use `dataSync` (`src/ondevice/AndroidManifest.xml:6-20`). Apps targeting Android 15 get six hours per 24 hours in the background, and must handle `onTimeout` ([Android documentation](https://developer.android.com/develop/background-work/services/fgs/timeout)). Every stage therefore needs safe resume.

### 3.5 "End to end in Blood"

There are two honest options:

1. **Use Blood's C23 activity host at first.** It gives a quick UI, but the project contains substantial C and needs new gamepad code.
2. **Write a small game host in Blood.** Export `ANativeActivity_onCreate`, install `@c_fn` callbacks, and call Android's C libraries through `extern service`. I verified that a Blood `cdylib` exports a named C function. The full activity is [I] and needs a short experiment.

Recommend option 2 for the game process. It needs no text or widget renderer. Option 1 can supply a launcher later.

### 3.6 Building the APK

An APK needs a compiled binary manifest, an uncompressed `.so` aligned to 16 KB inside the ZIP, and a signature. Android build-tools 36 and 37, Java and NDK 27.1 are installed on this machine [V].

Proposed development path: `blood build` → `aapt2 link` → add `.so` → `zipalign -P 16` → `apksigner`. This avoids Gradle until Kotlin is added. These are developer tools and are not shipped.

Test result [V]: `blood build … --emit cdylib --target android-arm64` succeeded with NDK 27.1.

- All LOAD segments had `0x4000` alignment.
- The library needed only `libdl.so` and `libc.so`.
- Blood rejects `-Wl,-z,max-page-size=16384` in `ld_flags`, but the default already gives the right result. Add a release check so this cannot regress.

## 4. Mapping to Blood

All rows are [V] for the named source unless marked otherwise.

| Need | Exists | Missing or limiting |
|---|---|---|
| LZ4 raw block | `BL:pkg/lz4/block.blood:1085` decodes into a caller's slice and returns the size | Check returned size equals the NSO size |
| zstd | `BL:std/compress/zstd/decode.blood:307`; streaming `Decoder` in `decode/stream.blood:356-726` | ZBIC variant |
| Deflate | `BL:std/compress/deflate.blood:154` (raw) | None for NACP |
| SHA-256 | `BL:std/crypto/sha256.blood:67-195`, incremental and one-shot; compiler intrinsic at `:12` | Marked unaudited |
| AES core | `BL:std/crypto/aes.blood`, AES-128/256 **encryption**, package-internal | No public block API, no decrypt |
| AES-CTR | Hardware intrinsic and helpers inside `aes_gcm.blood:656-730` | Private; exposed only as GCM |
| AES-XTS | None | Write tweak logic and AES decrypt |
| ZIP | `BL:pkg/zip/zip.blood:171-600`, read/write, stored/deflated, ZIP64 | Whole archive in memory; no entry alignment |
| ELF | `BL:pkg/binfmt/elf64.blood:181-486`, reader, knows AArch64 | No writer; dynamic parsing expects ELF, not a raw NSO image |
| Binary patch helper | `BL:pkg/binfmt/patch.blood` | For ELF/Mach-O; no AArch64 encoder |
| Byte reading/writing | `BL:pkg/binfmt/endian.blood`, `std.bytes` | None |
| JSON | `BL:std/json.blood:1069-1144` | None |
| TOML | `BL:pkg/toml`, values and preserving edits | None |
| CLI | `BL:std/cli`, help, completion, errors | None |
| Random file access | `BL:std/sys/fs.blood:182-187`, `read_at` / `write_at` | None |
| Atomic publish | `BL:std/sys/fs.blood:144`, `:1356`, rename and atomic write | Directory publish logic |
| `mmap` / `mprotect` | Used in `BL:std/rt/libc.blood:56-58` | Private there; declare our own `extern service` |
| JNI | `BL:pkg/jni/jni.blood:322-563` | Thread attach, VM access, native registration |
| Android UI | `BL:pkg/ui/android` | C23 host; no game input |
| Audio processing | `BL:pkg/audio`, DSP, samples, synthesis | **No** AAudio, OpenSL or device output |
| Static library | Not supported for Android (`BL:docs/targets.md:30`) | Use one `cdylib` |

**New Blood code in this slice:** `nso`, `nro`, `npdm`, `nacp`, `romfs`, pack reader/writer, fixture writer, activity host, AAudio bindings and gamepad mapping. Later: `pfs0`, `hfs0`, `nca`, `cnmt`, AES decrypt/CTR/XTS.

**AES caution.** Blood labels its crypto "EARLY PRE-ALPHA and UNAUDITED" (`aes.blood:1`). Here AES would only read files and SHA-256 would only detect damage or changes; neither protects a secret channel. Published test vectors are still required.

## 5. Licensing facts

This section is not legal advice.

### 5.1 Porting versus rewriting

- Peanuts is **GPL-3.0-or-later** (`PN:NOTICE`, `PN:LICENSE`). Blood is **MIT** (`BL:LICENSE`), so its compiler and libraries can be used in a GPL project.
- The [GNU GPL FAQ](https://www.gnu.org/licenses/gpl-faq.en.html#TranslateCode) treats translating code into another programming language as modification. A Blood port or close translation of Peanuts code is therefore covered by Peanuts' licence when distributed.
- If distributed, such a program must be under the GPL's terms, with source, notices and marked changes. Private use without distribution does not trigger those conditions.
- Peanuts preserves an **MIT** notice for code from nxnative, Swap2-Native and Anka Native (`PN:NOTICE`). Code taken directly from those original projects may have different terms from Peanuts' modified version. I did not compare the original repositories, so do not assume a particular file is MIT.
- Code written from public format descriptions, without copying Peanuts' expression, is not automatically under Peanuts' licence. We have now **read** Peanuts closely, so this project cannot describe itself as a strict clean-room rewrite.
- Peanuts' per-game tables, comments, patch lists and detection heuristics are project content too. Copying them has the same issue as copying code.

### 5.2 The decision needed

| Choice | Effect |
|---|---|
| **GPL-3.0-or-later** | May port Peanuts code directly, with attribution |
| **MIT or similar** | No porting from Peanuts; written provenance for each component |

**Recommendation:** choose GPL-3.0-or-later if any Peanuts algorithms will be translated. This matters most for the rewriter and graphics code. Decide before writing those parts. Keep format packages independently written, with links to the public pages used.

### 5.3 Components in or around Peanuts

From `PN:android/NOTICE.md` and `PN:dm/third_party/README.md`:

| Component | Licence | Needed by us? |
|---|---|---|
| LSFG frame generation | GPL-3.0-or-later | No |
| ooz / `libunoodle` | GPL-3.0-or-later | No, unless a game's shaders need it |
| Ampere mesh translator part, compute mesh emulation | GPL-3.0-or-later | No; Switch 2 features |
| Ryujinx shader library | MIT | Reference only |
| Capstone; python-lz4 | BSD-3-Clause | No |
| zstd; zstd-zbic | BSD; BSD + MIT | ZBIC only if supported |
| PyPI `zbic` | GPL-2.0, PC only | No |
| CPython | PSF | No |
| SPIRV-Tools | Apache-2.0 [I] | Developer validation only |
| libadrenotools | BSD-2-Clause | Optional custom drivers |
| libvpx; dav1d; stb_vorbis | BSD-3; BSD-2 [I]; MIT or public domain | Later media support |
| FidelityFX; SGSR | MIT; BSD-3-Clause | No |
| Mbed TLS | Apache-2.0 or GPL-2.0-or-later [I] | No |
| Vulkan-Headers | Apache-2.0 / MIT | Possibly, as binding input |
| Noto Sans | OFL | If bundled |
| hactool | [ISC](https://raw.githubusercontent.com/SciresM/hactool/master/LICENSE) | Reference for NCA work |
| libnx | [ISC](https://raw.githubusercontent.com/switchbrew/libnx/master/LICENSE.md) | Test programs |

Some per-game data in Peanuts is CC BY-NC 4.0. Do not copy it.

A generated pack contains modified game code and remains derived from the user's game. Packs must stay local and must never be uploaded by the tool. Peanuts states the same rule (`pack_android.py:22`).

## 6. Test inputs without game data

Peanuts already tests this way: `nsp_fixture.h` creates NSP/XCI files from public formats with **made-up keys** and no game data (`PN:dm/peanuts/import/tests/nsp_fixture.h:1-7`) [V].

| Level | Input | Tests |
|---|---|---|
| 0 | Byte arrays built in Blood tests | Parsers, bad sizes, overlap, truncation |
| 1 | Minimal AArch64 code in self-made NSO and NRO | Load, rewrite, `OutputDebugString`, `ExitProcess` |
| 2 | Self-made `main` importing from a self-made `sdk` module | Relocations, cross-module calls, name-based host functions |
| 3 | Tiny program with invented RomFS | Files, threads, locks, memory |
| 4 | [switch-examples](https://github.com/switchbrew/switch-examples), built from source | Real compiler output; public-domain mark |
| 5 | Homebrew that ships source | Wider code coverage; check each licence |

**Fixture builder.** Compile freestanding C or assembly with NDK Clang, read the ELF using `pkg/binfmt`, then write NSO/NRO in Blood. This avoids devkitPro for levels 0-3. The fixture writer is test code, but it also gives a clean round-trip check for the readers.

**What each level can prove**

- Levels 0-3 should be committed as **source** and built in CI.
- Levels 4-5 can test parsing, decoding and rewriting immediately. Running them needs IPC, `vi`, `nvdrv` and usually deko3d or OpenGL paths that retail-style name replacement does not provide.
- None proves compatibility with Nintendo's SDK or NVN. That requires a user's own dump, tested locally. Record only hashes and structured results.
- This machine's Android emulators are x86_64. CPU tests can use QEMU user mode, but the final app needs an arm64 phone. [I] QEMU will not reproduce Android's memory policy or GPU driver.

**Negative cases to include:** offset addition overflow, zero-length segments, wrong hash, cyclic or shared RomFS entries, excessive nesting, truncated LZ4, path traversal, duplicate module names and unsupported compression flags. Peanuts guards the RomFS tree against loops and exponential growth (`nx_nca.c:850-895`).

## 7. Proposed command line, pack and repository

`bogo` is the current folder name and is used here as a placeholder.

### 7.1 Commands

```
bogo inspect <input>                 identify; list modules, IDs, imports, unsupported features
bogo pack <input> -o <game.bpack>    run every stage and publish
     --version <n>                   choose an update
     --stage <name>                  stop after one stage
     --jobs <n>  --force
bogo verify <game.bpack>             check hashes, layout and code invariants
bogo disasm <input|pack> [address]   compare original and rewritten code
bogo run <game.bpack>                run a CPU-only test pack where supported
bogo fixture <name> -o <dir>         build synthetic test inputs
bogo apk [--release]                 build and sign the generic app
bogo push <game.bpack>               copy a pack to a connected phone
```

- Every command gets `--json`. Errors should contain a stable code, file, offset, cause and next action.
- `inspect` should finish without writing files.
- An unknown build should be allowed with a generated default profile, clearly marked untested.
- Keep Android development commands separate from the pipeline library so the phone app does not include them.

### 7.2 Stages

| Stage | Inputs in its cache key | Output |
|---|---|---|
| `discover` | File names, sizes, IDs | Chosen version and content list |
| `load` | Module bytes | Normalised image and metadata |
| `rewrite` | Image hash, rewriter version, target, profile | Code image and tables |
| `assets` | RomFS metadata | RomFS index |
| `shaders` | Shader bytes, translator version, profile | Shader library |
| `finish` | All stage hashes | Manifest and published pack |

Use explicit version numbers for each stage's output rules, plus content hashes. A hash of the entire tool would rebuild everything after an unrelated change.

### 7.3 Pack format

Use a directory first. It is easy to inspect, reuse and update.

```
<title-id>-v<version>.bpack/
  pack.json                    small manifest, written last
  modules/
    00-main.bmod
    01-sdk.bmod
  romfs.index                  optional
  shaders/<chain>.blib
  reports/rewrite.json         diagnostics; ignored at run time
```

`pack.json` contains:

- format number, title ID, version, target and minimum host version
- ordered modules with build ID, original hash, output hash and role
- RomFS source: relative path, or a source identifier selected by the user
- shader-library version and optional features
- profile identity and whether it was tested or generated
- stage versions and content hashes

`.bmod` is a little-endian binary with a fixed header, section table and 16 KB-aligned sections:

| Section | Purpose |
|---|---|
| `IMAGE` | Original memory image with rewritten instructions |
| `CODE` | Generated code |
| `RELOC` | Load-time relocations |
| `IMPORT` / `EXPORT` | Symbol names and slots |
| `GATE` | Return address to host-operation mapping |
| `MAP` | Original-to-generated code addresses, for crashes |
| `STATE` | Required thread and module state layout |

Rules:

1. Binary run-time tables, JSON manifest, text diagnostics.
2. Reject a different major format or unknown **required** section. Skip unknown optional sections.
3. Validate every range before mapping. Treat a pack as untrusted input.
4. Build in a sibling temporary directory, sync files, write `pack.json` last, then rename.
5. Do not copy RomFS by default. Store no absolute PC path, key or username.
6. Produce identical bytes for identical inputs. Keep timestamps out.
7. Make the APK generic. Do not build one APK per game.

### 7.4 Repository layout

```
bogo/
  workspace.blood
  LICENSE  NOTICE
  apps/
    cli/                 bogo command
    android/             manifest, activity host, input, audio
  pkg/
    formats/             nso, nro, npdm, nacp, romfs; no OS access
    containers/          pfs0, hfs0, nca, cnmt; later
    source/              dump-folder and container file trees
    a64/                 decoder, encoder, control flow
    rewrite/             image rewriting
    shader/              translation and library format
    pack/                manifest, bmod, publishing
    pipeline/            stages, cache, progress
    host/                loader, threads, SDK replacements
    platform/            mmap, Android and Linux bindings
  profiles/              original project data, keyed by build ID
  tests/fixtures/        source for synthetic modules
  docs/research/
```

- `formats`, `a64`, `rewrite` and `pack` should be pure: bytes in, value or error out.
- Raw pointers and `std.Unsafe` belong only in `host` and `platform`.
- Share the `.bmod` definition between writer and loader. Peanuts spreads this contract across Python, C and Java readers.
- Profiles should hold data, not executable scripts.

## 8. Recommended order and open checks

1. Decide the project licence.
2. Implement NSO/NRO readers, fixture writer and `inspect`.
3. Define `.bmod`; load a level-1 fixture under QEMU, then on an arm64 phone.
4. Test the pure-Blood `NativeActivity` host: window, clean pause/resume, controller, AAudio.
5. Add a dump folder and a level-2 two-module fixture.
6. Decide whether homebrew execution is a product goal. If yes, plan the IPC front end as separate work.
7. Add plaintext NSP, then encrypted containers, only after the pack pipeline is stable.

**Not verified**

- A Blood-only `NativeActivity`, AAudio callback or JNI entry running on Android.
- Execution from anonymous memory in a Blood app. Peanuts' loader relies on it.
- Whether standard zstd decodes any ZBIC segment.
- The licence origin of individual Peanuts files.
- Current Google Play acceptance rules beyond the cited storage page.
- Performance of Blood's SHA-256, LZ4 or future rewriter on a phone.
