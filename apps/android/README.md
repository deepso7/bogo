# android

The app, without Java or C, and the runner for `adb shell`: one program, linked as a library or as an executable. `tests/run.sh` shows how both are built.

## A game, from its folders to the screen

```
bogo pack EXEFS ROMFS -o GAME [--update-exefs FOLDER] [--update-romfs FOLDER]
apps/android/install.sh SERIAL GAME
apps/android/install.sh SERIAL --report
```

`bogo pack` first looks at every folder and says all that is missing, damaged or still encrypted. Then it chooses the modules, and puts `pack` and `rom` in GAME. Files on the same disk are shared by hard links, so they take no room; otherwise it copies them, and goes on where it stopped if it is started again.

| Given | What is packed |
|---|---|
| exefs, romfs | The game as it was sold |
| and the update's exefs and romfs | The update. Its romfs must be whole, as it is with the update applied; one that lacks most of the base's files is refused |
| and only the update's exefs | The update's program with the base's files, with a note: right only if the update changed no files |
| and only the update's romfs | Refused: the old program can't be expected to read new files |

`install.sh` builds and installs the app, copies the game and starts it. It compares every file by its SHA-256, so starting it again after an interruption copies only what is missing, and files over 32 MB go on where they stopped. `files/installing` says that a copy isn't finished. Another program that is in the app moves to `files/others`, saves included, and comes back when it is installed again. `--incomplete` starts a game that needs functions nobody provides. The game starts only if a home screen or the settings are in front, so that it never takes the screen from something else; `--start` starts it anyway. While a game in bogo is on the screen, `install.sh` refuses to do anything, because replacing the app ends the game; `--start` ends it. A game that ends this way, or that was in the background, first finishes the save it has asked for.

## Licences

The APK has our licence, [NOTICE](../../NOTICE) and the texts that came with Blood in `assets/notices`, as most of them must go wherever the app goes. `tests/app.sh` builds the app and looks whether they are all there; every other script that builds it does so too. The app has no page that shows them yet. What gets into the app from outside belongs in `NOTICE`, also what only the linker adds.

## What the app does

The app runs the pack in `files/pack` in its external files folder, with `files/rom`, `files/save` and the number in `files/argument`. Translated shaders are kept in `files/cache`. Everything it reports goes to the log under `bogo` (`adb logcat -s bogo`), and without what the program itself prints to `files/report.txt`; see `pkg/host/README.md`. The report of the run before is `files/report.old.txt`. `tests/device.sh SERIAL` tries all of it on a real device.

| File | Job |
|---|---|
| `main.blood` | The runner, and starting a program for both |
| `app.blood` | Android's callbacks, input events and frames |
| `life.blood` | Decides from the activity's events when the program may run |
| `device.blood`, `gpu.blood`, `gpu_report.blood` | Say at every start what the device and its Vulkan driver are and can do |
| `measure.blood` | With `measure` in `files/argument`, measures full-screen copies and lists all the driver has, instead of running a program |
| `video.blood`, `layout.blood` | Pictures that the program draws itself, shown by `gfx.Screen`, and where they are in the window |
| `input.blood` | What is held down, as one plain record |
| `movies.blood` | Android's video decoders |
| `sound.blood` | The queue of samples, and the stream that plays it |
| `install.sh`, `install.py` | Copy a game to a device, start it, and fetch its report |
| `functions.blood` | What programs can call: `tests/fixtures/app.h` |
| `bars.blood` | Calls Java's methods, and hides the system bars |
| `motor.blood` | Vibration, on a thread of its own |
| `services.blood` | The screen, controller and sound for `systems/switch/services`, which homebrew uses |
| `settings.blood` | What the user can choose, in `files/settings.json` |

The buttons go by where they are, whatever is printed on them, so hands find them as on a Switch:

| Button | Android calls it | The program gets |
|---|---|---|
| Lowest | A | B |
| Right | B | A |
| Left | X | Y |
| Upper | Y | X |

With `{ "nintendo_layout": false }` in `files/settings.json` a button is what Android calls it: A is A. That is for devices that already tell Android the letters of Nintendo's layout. AYN's built-in controls are reported to do so in their default style; we haven't tested that. Enter and Space on a keyboard are A, and Escape is B, either way.

With `"start_incomplete": true` a program starts even if it needs functions that nobody provides, and stops when it calls one. Such a name may stand for data instead of a function, which can't be told apart; then the program reads nonsense, so this isn't the default.

With `"silent": true` a program plays its sound as always, but nobody hears it. That is for tests: the device's volume stays as it is.

With `"write_watch": "on"` the host finds out which of the memory that graphics keeps copies of was written, so that the rest needn't be compared for each picture. It makes such memory read-only and catches the first write to each page. With `"check"` all of it is compared nevertheless, and the report says what would have been missed. It is `"off"` unless the settings say otherwise, and always off where Android translates arm64 programs for another processor: the translator crashes when a program uses an exclusive store on read-only memory.

With `"early_fences": "on"` a program that waits for the GPU goes on as soon as what shaders wrote to buffers is in memory, while the GPU still draws the rest of the picture. With `"check"` everything is copied a second time at the end, and the report says how many bytes had changed. It is `"off"` unless the settings say otherwise.

With `"cut_passes": true` the GPU starts on a long pass while the rest of it is still recorded, at most three times for each picture, and only if it has nothing else to do and most of the last pictures took longer than the program wants. Passes with several samples, with targets that shaders read, or with different images in the same memory are left whole, and so are draws that depend on a condition. The picture stays the same. It is `false` unless the settings say otherwise.

With `"handheld": true` a program hears that the console is in somebody's hands instead of on a television, and many draw fewer pixels then: 1280 by 720 instead of 1920 by 1080. It can use the touch screen then, too. See "Docked or handheld" in `systems/switch/sdk`.

Sound goes out in the device's own bursts, with an exclusive stream where the device allows one. Its buffer starts at two bursts and grows by one whenever it runs empty. What runs empty in the first half second after a start or a pause doesn't count for that: a device counts a gap for each pause, and the delay would grow with every one. A buffer that has grown stays as large for as long as its stream lives, even if one short stall was the reason: trying a smaller one could be heard. At each pause the log says how large the buffer is, how often the device ran out in all, and how long after it last went on that first happened, in milliseconds of sound.

Programs that draw with the GPU use `systems/switch/graphics` instead, which has the window from their first `bogo_gfx_present` on. `bogo_video_present` then answers -1.

The program runs only while the activity is in front and has a window. Otherwise its time, its threads and its sound stand still. Leaving with the back button ends the process, because a program's threads can't be stopped one by one.
