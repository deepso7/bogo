# switch.services

Answers the messages that a program sends to the Switch's system services. Homebrew made with libnx reaches the screen, controller, loudspeaker and SD card only this way.

Call `start` between `switch.kernel.start` and `host.run`, with a folder for the SD card, the folder with the program's `romfs.bin` and a `Device`: the addresses of six functions that show a picture, wait for the display, read the controller and the touch screen, and take sound. `recorder.blood` is a device for tests. It keeps chosen pictures and all sound in files, and plays the controller from a script; `bogo run` uses it with `--keep`, `--pictures`, `--until`, `--input` and `--sound`. The app's own device is `apps/android/services.blood`.

| File | Job |
|---|---|
| `services.blood` | Sessions, domains, objects, and the way from a message to its service |
| `message.blood` | Reading a message and writing the reply |
| `system.blood` | `sm:`, `set:sys`, `apm`, `time:u` |
| `applet.blood` | `appletOE`: focus and leaving |
| `input.blood`, `touch.blood` | `hid`: the shared memory with the controller and the touch screen |
| `files.blood` | `fsp-srv`: the SD card and the program's own files |
| `nvidia.blood` | `nvdrv`: only numbers for picture memory, no GPU |
| `parcel.blood`, `display.blood` | `vi:m` and the queue of pictures, RGBA or RGB565, block-linear |
| `sound.blood` | `audout:u` |
| `device.blood`, `recorder.blood` | The device, and the one for tests |

Only commands that a program in `tests/homebrew` sends are here. Any other service, command, picture format or driver request stops the run and says its name or number.

A program chooses every byte of a message. Sizes are checked before anything is read, and memory it names must be memory it could access itself. Paths can't leave the card's folder: `..` is refused and no link is followed.

## Threads

There is one lock. No command waits for anything, so nobody holds it for long. The kernel's lock may be taken inside it, never the other way round. One thread follows the display. For every picture it reads the controller, moves sound on, gives shown pictures' memory back to the program and signals the display's event.

## Choices

- **Answering messages, not replacing libnx's functions.** libnx is inside each program without names, so its functions would have to be found by pattern for every version and compiler. [08-homebrew.md](../../../docs/research/08-homebrew.md) compares the two.
- **Starting as an NSO**, not with a homebrew loader's list. It needs nothing special, and the program's files come from `fsp-srv`.
- **System version 5.1.0.** libnx then uses the older, simpler commands. Newer ones do the same in other ways.
- **Pictures are shown when the program queues them**, not when the display asks. The device gets each picture once and in order, which makes runs with a script repeat bit for bit. A program that queues faster than the display still waits, because memory comes back once per display picture.
- **The controller is read after each picture and for each display picture.** The first makes scripts exact, the second serves programs that don't draw.
- **A press or a touch stays until two more pictures were queued**, or for 100 ms if none are. Programs read the memory without telling us, most of them once a picture, so a shorter one could come and go unseen. The price is that a quick tap seems up to two pictures long. Keeping it for a fixed time would be simpler, but too short for a slow program or too long for a fast one.

## Unlike a Switch

- The controller is always the handheld's own pair, without motion or vibration.
- Touches have a place but no size, angle or time.
- The program is always in front and never gets a message. The app stops the whole program while it is in the background.
- Dates are in UTC. A file's dates are answered as unknown.
- Names on the card differ by case.
- Performance modes are accepted and ignored.
- Sound is 48 kHz stereo only, through one output.
