// The parts of an old `nn::audio` that this fixture uses, by the linker's names: an SDK that can't render, and
// sends all of it to the service `audren:u`.
#pragma once
#include "calls.h"

typedef unsigned short u16;
typedef short s16;
#define SDK(result, name, symbol, ...) EXPORT result name(__VA_ARGS__) __asm__(symbol)

#define REVISION 0x31564552u
struct parameter { s32 rate, samples, channels, sub_mixes, voices, sinks, effects, performance; u8 drop, unused[3]; s32 splitters, targets, more; u32 revision; };
// Shorter than in newer SDKs. What is behind it must stay as it is.
struct handle { void *renderer; };

#define VOICES 2
struct wave { const s16 *samples; u32 count; u8 loops; };
struct voice { u8 used, is_new, state, first; u32 waves; struct wave wave[4]; float volume; };
// One of an Aux effect's two: the program's part, the renderer's, and the samples.
#define RING_ROOM 4800
struct ring { struct { u32 read, written, unused[14]; } program, renderer; s32 samples[RING_ROOM]; };
// What the program wants, and what it was told.
struct config {
    struct voice voice[VOICES];
    void *pool;
    u64 pool_size;
    u32 pool_state;
    u64 played[VOICES];
    u32 finished[VOICES], pool_answer;
    // An Aux effect of both buffers, if the renderer was opened with one: 3 or 4 is the answer about it.
    struct ring *rings;
    u8 aux_is_new, aux_is_on;
    u32 aux_answer;
};
struct event;

SDK(u64, renderer_size, "_ZN2nn5audio30GetAudioRendererWorkBufferSizeERKNS0_22AudioRendererParameterE", const struct parameter *);
SDK(u32, open_with_event, "_ZN2nn5audio17OpenAudioRendererEPNS0_19AudioRendererHandleEPNS_2os11SystemEventERKNS0_22AudioRendererParameterEPvm", struct handle *, struct event *, const struct parameter *, void *, u64);
SDK(u32, open_renderer, "_ZN2nn5audio17OpenAudioRendererEPNS0_19AudioRendererHandleERKNS0_22AudioRendererParameterEPvm", struct handle *, const struct parameter *, void *, u64);
SDK(u32, query_event, "_ZN2nn5audio29QueryAudioRendererSystemEventEPNS0_19AudioRendererHandleEPNS_2os11SystemEventE", struct handle *, struct event *);
SDK(void, close_renderer, "_ZN2nn5audio18CloseAudioRendererENS0_19AudioRendererHandleE", struct handle);
SDK(u32, start_renderer, "_ZN2nn5audio18StartAudioRendererENS0_19AudioRendererHandleE", struct handle);
SDK(void, stop_renderer, "_ZN2nn5audio17StopAudioRendererENS0_19AudioRendererHandleE", struct handle);
SDK(u32, update, "_ZN2nn5audio26RequestUpdateAudioRendererENS0_19AudioRendererHandleEPKNS0_19AudioRendererConfigE", struct handle, struct config *);
SDK(s32, renderer_state, "_ZN2nn5audio21GetAudioRendererStateENS0_19AudioRendererHandleE", struct handle);

// Only in the host, or in a real SDK.
SDK(u32, connect, "_ZN2nn2sf4hipc20ConnectToHipcServiceEPNS_3svc6HandleEPKc", u32 *, const char *);
SDK(u32, disconnect, "_ZN2nn2sf4hipc24CloseClientSessionHandleENS_3svc6HandleE", u32);
SDK(u32, send_message, "_ZN2nn2sf4hipc15SendSyncRequestENS_3svc6HandleEPvm", u32, void *, u64);

// How many frames the renderer said it has a second, asked with a message of its own, and whether anything was
// wrong with an answer.
struct counts { u32 rate, wrong; };
EXPORT struct counts *sdk_counts(void);
