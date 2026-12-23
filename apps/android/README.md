# android

The app, without Java or C, and the runner for `adb shell`: one program, linked as a library or as an executable. `tests/run.sh` shows how both are built.

The app runs the pack in `files/pack` in its external files folder, with `files/rom`, `files/save` and the number in `files/argument`. Translated shaders are kept in `files/cache`. Everything it reports goes to the log under `bogo`.

| File | Job |
|---|---|
| `main.blood` | The runner, and starting a program for both |
| `app.blood` | Android's callbacks, input events and frames |
| `life.blood` | Decides from the activity's events when the program may run |
| `video.blood`, `layout.blood` | Pictures that the program draws itself, shown by `gfx.Screen`, and where they are in the window |
| `input.blood` | What is held down, as one plain record |
| `sound.blood` | The queue of samples, and the stream that plays it |
| `functions.blood` | What programs can call: `tests/fixtures/app.h` |
| `bars.blood` | Hides the system bars, through JNI |

Programs that draw with the GPU use `systems/switch/graphics` instead, which has the window from their first `bogo_gfx_present` on. `bogo_video_present` then answers -1.

The program runs only while the activity is in front and has a window. Otherwise its time, its threads and its sound stand still. Leaving with the back button ends the process, because a program's threads can't be stopped one by one.
