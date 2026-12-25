// The parts of `movie` that this fixture uses, by the linker's names, and what the stand-in for the library in sdk.c
// has counted. The records' contents are the stand-in's own.
#pragma once
#include "calls.h"

#define SDK(result, name, symbol, ...) EXPORT result name(__VA_ARGS__) __asm__(symbol)

struct buffer { u8 *data; u64 capacity; s32 offset, size; };
struct values { struct { char name[24]; s32 v[4]; } all[16]; u32 count; };
struct event { u32 times, unused; u64 more[4]; };
struct decoder { void *implementation; };
enum { H264 = 1, VP8 = 2, VP9 = 3, VORBIS = 5, PCM = 1, NV12 = 4, IN_MEMORY = 1, IN_TEXTURE = 2, THE_END = 4 };
enum { NO_DECODER = 0x1000, BAD = 0x100b, NO_OUTPUT = 0x100e, NO_INPUT = 0x1011 };

// `threads` and `memory` are what is in use. `passed` are the calls that reached the library's own decoder.
// The last four: how many milliseconds a signal, a buffer's `data` and finding a number take, and how many calls
// are in the middle.
struct counts { u32 threads, strangers, memory, passed; u32 slow_signal, slow_data, slow_find, inside; };
EXPORT struct counts *sdk_counts(void);

SDK(void, set_event, "_ZN2nn2os11SignalEventEPNS0_9EventTypeE", struct event *);
SDK(void *, new_memory, "_Znwm", u64);
SDK(void, delete_memory, "_ZdlPv", void *);

SDK(void, buffer_set, "_ZN5movie6Buffer18SetDataAndCapacityEPvm", struct buffer *, void *, u64);
SDK(void, buffer_range, "_ZN5movie6Buffer8SetRangeEii", struct buffer *, s32, s32);
SDK(void *, buffer_data, "_ZNK5movie6Buffer4DataEv", const struct buffer *);
SDK(u64, buffer_capacity, "_ZNK5movie6Buffer8CapacityEv", const struct buffer *);
SDK(void, set_number, "_ZN5movie9MediaData8SetInt32EPKci", struct values *, const char *, s32);
SDK(void, set_rectangle, "_ZN5movie9MediaData7SetRectEPKciiii", struct values *, const char *, s32, s32, s32, s32);
SDK(int, find_number, "_ZNK5movie9MediaData9FindInt32EPKcPi", const struct values *, const char *, s32 *);

// The thread's record is the stand-in's own, and smaller than this.
#ifndef THREADS
SDK(u32, create_thread, "_ZN2nn2os12CreateThreadEPNS0_10ThreadTypeEPFvPvES3_S3_mi", u64 *, void (*)(void *), void *, void *, u64, s32);
SDK(void, start_thread, "_ZN2nn2os11StartThreadEPNS0_10ThreadTypeE", u64 *);
SDK(void, wait_thread, "_ZN2nn2os10WaitThreadEPNS0_10ThreadTypeE", u64 *);
SDK(void, destroy_thread, "_ZN2nn2os13DestroyThreadEPNS0_10ThreadTypeE", u64 *);
#endif

// Each function of `movie::Decoder`, which programs use, and of `movie::DecoderImpl`, which does the work.
#define FUNCTIONS(of, result)                                                                                         \
    of(result, configure, "9ConfigureEPNS_9MediaDataE", (void *d, const struct values *v), (d, v))                    \
    of(result, set_events, "20RegisterClientEventsEPNS_13DecoderEventsE", (void *d, struct event *const *e), (d, e))  \
    of(result, start, "5StartEv", (void *d), (d))                                                                     \
    of(result, stop, "4StopEv", (void *d), (d))                                                                       \
    of(result, reset, "5ResetEv", (void *d), (d))                                                                     \
    of(result, flush, "5FlushEv", (void *d), (d))                                                                     \
    of(result, take_input, "23AcquireInputBufferIndexEPiS1_", (void *d, s32 *n, s32 *left), (d, n, left))             \
    of(result, input_buffer, "14GetInputBufferEiPNS_6BufferE", (void *d, s32 n, struct buffer *b), (d, n, b))         \
    of(result, send, "24SendInputBufferForDecodeEiiilj", (void *d, s32 n, s32 offset, s32 size, s64 time, u32 flags), (d, n, offset, size, time, flags)) \
    of(result, take_output, "24AcquireOutputBufferIndexEPiPlPjS1_", (void *d, s32 *n, s64 *time, u32 *flags, s32 *left), (d, n, time, flags, left)) \
    of(result, output_buffer, "15GetOutputBufferEiPNS_6BufferE", (void *d, s32 n, struct buffer *b), (d, n, b))       \
    of(result, output_with_format, "15GetOutputBufferEiPNS_6BufferEPNS_9MediaDataE", (void *d, s32 n, struct buffer *b, struct values *v), (d, n, b, v)) \
    of(result, output_format, "15GetOutputFormatEPNS_9MediaDataE", (void *d, struct values *v), (d, v))               \
    of(result, buffer_format, "21GetOutputBufferFormatEiPNS_9MediaDataE", (void *d, s32 n, struct values *v), (d, n, v)) \
    of(result, output_size, "19GetOutputBufferSizeEPiS1_", (void *d, s32 *size, s32 *mode), (d, size, mode))          \
    of(result, release, "24ReleaseOutputBufferIndexEi", (void *d, s32 n), (d, n))                                     \
    of(result, last_error, "12GetLastErrorEv", (void *d), (d))

#define DECLARE(result, name, symbol, parameters, arguments) EXPORT result name parameters __asm__("_ZN5movie7Decoder" symbol);
FUNCTIONS(DECLARE, u32)
SDK(void, create, "_ZN5movie7DecoderC1ENS_11DecoderTypeENS_19DecoderOutputFormatENS_11DecoderModeEi", struct decoder *, s32, s32, s32, s32);
SDK(void, destroy, "_ZN5movie7DecoderD1Ev", struct decoder *);
