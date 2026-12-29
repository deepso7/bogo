# switch.movies

Decodes the video of `movie`, the library with which the Switch's programs play movies. The library reads WebM and decodes sound by itself, on the main processor, and goes on doing so. For VP8 and VP9 it wants the Switch's video hardware, so those go to a decoder of this machine: Android's in the app, none elsewhere.

| File | Job |
|---|---|
| `movies.blood` | The records, the table of functions, what each call does, and the thread that signals events |
| `queue.blood` | Which buffer has whom, and the rules for sending, taking, flushing and the end. Pure |
| `decoding.blood` | The thread that feeds the machine's decoder, takes its pictures, and replaces it when it is lost |
| `pictures.blood` | Where a decoder leaves a picture, how it becomes packed NV12, and the number for its colours |
| `frames.blood` | What a packet's first bytes say: a key frame, a picture to show, and its size |

`switch.sdk` uses it: `new_movies`, `functions`, and `connect` before the program runs.

## How it works

- **Where it steps in.** Programs use `movie::Decoder`, which passes every call on to `movie::DecoderImpl` through the library's table of its own functions. `own_links` of `pkg/host` puts ours there. Decoders for sound, and video that isn't supported, are passed on to the library.
- **Old SDKs** have a library whose constructor is told only the kind and the format. Which constructor a program's decoder came from decides the rest: NV12 is number 3 instead of 4, "nothing yet" is 0x1000 for both kinds of buffer, a picture's memory is said to be 64 bytes larger, and an alignment comes with that instead of the mode. The program says no priority, so the thread that signals gets the one in the middle.
- **Memory.** The program writes packets into four buffers of 4 MB that are shared with it. The decoder's thread touches these and our own memory, never the program's. A picture is copied into the program's buffer during the program's own call, in pieces, and the system can't change the permission of a piece while it is copied.
- **Whose decoder it is.** Every call is counted while it uses a decoder. Destroying one lets nobody else in, wakes those who wait inside, and frees the memory when the last has left. `Start`, `Stop`, `Reset`, `Flush` and `Configure` take turns, so none undoes another halfway. The thread that signals gets a number instead of an address, and the number is good for one decoder and one thread.
- **What an index means.** A program names a buffer only by its index, so after a flush in another thread it may mean the old one or a new one. What the program held isn't given out again for 250 ms, unless it gives it back first. Until then:
  - a packet sent with an old index counts as sent after the flush. After `Stop` or `Reset` it is refused.
  - an old picture can still be read and released.
  - after that time the index means whoever has it then. A picture that the program doesn't have can't be read, and releasing it does nothing.
- **Outputs.** There are 16, because a player may hold every picture it is offered and read its sound on the way: with 8 the sound of Animal Crossing's movies would run dry. Each takes width × height × 1.5 bytes from its first use, so 50 MB for 1920 by 1080.
- **The layout** of a picture is what the decoder says and never assumed: Android's record of its planes, or else the format, stride, slice height and crop. It is read again whenever the format changes. If it can't be read, the decoder fails and the log names the format. The same goes for a decoder that leaves out the stride or the slice height and gives more bytes than the picture needs.
- **Odd sizes** are packed as the library does it: a row of colours is as long as the picture is wide, so an odd width cuts the last pair. An odd height has half as many rows of colours, rounded down.
- **Colours** are passed on as the stream says. If it doesn't, the program gets what the library itself would guess from the size.
- **The end** comes as an output of its own without a picture, as some programs show nothing that has the flag. A picture has no flags at all: the library could pass on that it is a key frame, but the Switch's decoder never says so, while some of Android's do.
- **Events** are signalled by a thread that the program's SDK makes, since its locks ask which thread it is. After `Stop` and `Flush` return, no event from before comes any more.
- **Lost decoders.** Android may take a decoder away, most of all from an app in the background. The packets since the last key frame are kept, up to 64 MB, so another decoder can catch up, and the pictures that the program had already are dropped. If it is lost just after a key frame, the few pictures from before it that weren't out yet are missing. If there is no key frame to begin with, the decoder fails at once. While the app is paused no other one is opened, and `Stop` doesn't have to wait for that.
- **Packet size.** The program may fill 4 MB, so Android is asked for inputs of that size, which it keeps several of. If a decoder's are smaller all the same, a larger packet makes it fail, and the log names the size.
- **Failure.** If no decoder starts, `Start` fails, and the log says why. If one fails later, the program gets its error event. On a machine without any decoder the program stops with a message. A movie is never skipped as if it had been played.

When a decoder stops, the report says how many packets and pictures there were, and how long copying took. "The program had none left" isn't a fault by itself: a program that takes pictures at once never has any.

## Not there

- H.264, and video that goes straight into a texture. The log says so before the library tries the Switch's hardware.
- The constructor of SDK 4, which has no priority.
