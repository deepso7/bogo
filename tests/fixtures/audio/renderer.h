// The parts of `nn::audio`'s renderer and `nn::codec` that this fixture uses, by the linker's names, and
// what the stand-in for them in sdk.c has counted.
#pragma once
#include "calls.h"

typedef unsigned short u16;
typedef short s16;
#define SDK(result, name, symbol, ...) EXPORT result name(__VA_ARGS__) __asm__(symbol)

// `REVISION` is "REV" and the number 8.
#define REVISION 0x38564552u
struct parameter {
    s32 rate, samples, channels, sub_mixes, voices, sinks, effects, performance;
    u8 drop, unused[3];
    s32 splitters, targets, processor, starter;
    u32 revision, more[2];
};
struct handle { void *renderer, *event; };
// The stand-in's own: how loud, and whether the program brings a new effect.
struct config { s32 loud, new_effect; };
struct event;

SDK(u64, renderer_size, "_ZN2nn5audio30GetAudioRendererWorkBufferSizeERKNS0_22AudioRendererParameterE", const struct parameter *);
SDK(u32, open_with_event, "_ZN2nn5audio17OpenAudioRendererEPNS0_19AudioRendererHandleEPNS_2os11SystemEventERKNS0_22AudioRendererParameterEPvm", struct handle *, struct event *, const struct parameter *, void *, u64);
SDK(u32, open_renderer, "_ZN2nn5audio17OpenAudioRendererEPNS0_19AudioRendererHandleERKNS0_22AudioRendererParameterEPvm", struct handle *, const struct parameter *, void *, u64);
SDK(void, close_renderer, "_ZN2nn5audio18CloseAudioRendererENS0_19AudioRendererHandleE", struct handle);
SDK(u32, start_renderer, "_ZN2nn5audio18StartAudioRendererENS0_19AudioRendererHandleE", struct handle);
SDK(void, stop_renderer, "_ZN2nn5audio17StopAudioRendererENS0_19AudioRendererHandleE", struct handle);
SDK(u32, update, "_ZN2nn5audio26RequestUpdateAudioRendererENS0_19AudioRendererHandleEPKNS0_19AudioRendererConfigE", struct handle, const struct config *);
SDK(u32, execute, "_ZN2nn5audio29ExecuteAudioRendererRenderingENS0_19AudioRendererHandleE", struct handle);
SDK(s32, renderer_state, "_ZN2nn5audio21GetAudioRendererStateENS0_19AudioRendererHandleE", struct handle);
SDK(void *, upsampler, "_ZN2nn5audio6server16UpsamplerManager8AllocateEv", void *);

// Only in the host, or in a real SDK.
SDK(s32, list_devices, "_ZN2nn5audio19ListAudioDeviceNameEPNS0_15AudioDeviceNameEi", char (*)[256], s32);
SDK(void, active_device, "_ZN2nn5audio24GetActiveAudioDeviceNameEPNS0_15AudioDeviceNameE", char *);
SDK(s32, active_channels, "_ZN2nn5audio41GetActiveAudioDeviceChannelCountForOutputEv", void);
SDK(void, set_device_volume, "_ZN2nn5audio26SetAudioDeviceOutputVolumeEPKNS0_15AudioDeviceNameEf", const char *, float);
SDK(float, device_volume, "_ZN2nn5audio26GetAudioDeviceOutputVolumeEPKNS0_15AudioDeviceNameE", const char *);
SDK(u32, watch_devices, "_ZN2nn5audio39AcquireAudioDeviceNotificationForOutputEPNS_2os11SystemEventE", struct event *);
SDK(u64, sound_played, "_ZN2nn5audio28GetAudioOutPlayedSampleCountEPKNS0_8AudioOutE", const void *);

SDK(u64, hardware_size, "_ZN2nn5codec36GetHardwareOpusDecoderWorkBufferSizeEiii", s32, s32, s32);
SDK(u32, hardware_start, "_ZN2nn5codec29InitializeHardwareOpusDecoderEPNS0_23HardwareOpusDecoderTypeEiiPvmi", void *, s32, s32, void *, u64, s32);
SDK(void, hardware_end, "_ZN2nn5codec27FinalizeHardwareOpusDecoderEPNS0_23HardwareOpusDecoderTypeE", void *);
SDK(void, hardware_reset, "_ZN2nn5codec24ResetHardwareOpusDecoderEPNS0_23HardwareOpusDecoderTypeE", void *);
SDK(s32, hardware_rate, "_ZN2nn5codec32GetHardwareOpusDecoderSampleRateEPKNS0_23HardwareOpusDecoderTypeE", const void *);
SDK(s32, hardware_channels, "_ZN2nn5codec34GetHardwareOpusDecoderChannelCountEPKNS0_23HardwareOpusDecoderTypeE", const void *);
SDK(u32, hardware_decode, "_ZN2nn5codec33DecodeOpusInterleavedWithHardwareEPNS0_23HardwareOpusDecoderTypeEPmPiPsmPKvm", void *, u64 *, s32 *, s16 *, u64, const void *, u64);

struct counts {
    u32 frames, updates;
    // How many frames there were at the last update.
    u32 frames_before;
    // A new effect was forgotten before a frame prepared it, and a frame and an update at the same time.
    u32 forgotten, overlaps;
    // Threads of the SDK's that run now, decoders that are open, and calls with a wrong object.
    u32 threads, decoders, strangers;
};
EXPORT struct counts *sdk_counts(void);
