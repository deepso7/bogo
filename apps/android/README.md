# android

The app, without Java or C, and the runner for `adb shell`: one program, linked as a library or as an executable. `tests/run.sh` shows how both are built.

The app runs the pack in `files/pack` in its external files folder, with `files/rom`, `files/save` and the number in `files/argument`. Translated shaders are kept in `files/cache`. Everything it reports goes to the log under `bogo` (`adb logcat -s bogo`). While a program draws with the GPU, that has a line about its frame times every five seconds. `tests/device.sh SERIAL` tries all of it on a real device.

| File | Job |
|---|---|
| `main.blood` | The runner, and starting a program for both |
| `app.blood` | Android's callbacks, input events and frames |
| `life.blood` | Decides from the activity's events when the program may run |
| `device.blood`, `gpu.blood`, `gpu_report.blood` | Say at every start what the device and its Vulkan driver are and can do |
| `measure.blood` | With `measure` in `files/argument`, measures full-screen copies and lists all the driver has, instead of running a program |
| `video.blood`, `layout.blood` | Pictures that the program draws itself, shown by `gfx.Screen`, and where they are in the window |
| `input.blood` | What is held down, as one plain record |
| `sound.blood` | The queue of samples, and the stream that plays it |
| `functions.blood` | What programs can call: `tests/fixtures/app.h` |
| `bars.blood` | Calls Java's methods, and hides the system bars |
| `motor.blood` | Vibration, on a thread of its own |
| `services.blood` | The screen, controller and sound for `systems/switch/services`, which homebrew uses |
| `settings.blood` | What the user can choose, in `files/settings.json` |

`files/settings.json` may hold `{ "nintendo_layout": true }`. The right button is then A and the upper one X, as on Nintendo's controllers. Without it the buttons are what Android calls them, which is what is printed on most devices.

Sound goes out in the device's own bursts, with an exclusive stream where the device allows one. Its buffer starts at two bursts and grows by one whenever it runs empty. The log says how large it is.

Programs that draw with the GPU use `systems/switch/graphics` instead, which has the window from their first `bogo_gfx_present` on. `bogo_video_present` then answers -1.

The program runs only while the activity is in front and has a window. Otherwise its time, its threads and its sound stand still. Leaving with the back button ends the process, because a program's threads can't be stopped one by one.
