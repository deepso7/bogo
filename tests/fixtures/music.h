// The music of both scenes: slow notes over a low one, a chime each time `gathered` grows, and a bell
// each time `struck` does.
#pragma once
#include "app.h"

// One turn is 1024 steps.
static float sine(s32 at) {
    at &= 1023;
    float sign = at < 512 ? 1.0f : -1.0f, x = (float)(at & 511) / 512.0f;
    // Close enough to a sine for waves of water and sound.
    float y = 4.0f * x * (1.0f - x);
    return sign * (0.775f * y + 0.225f * y * y);
}

static float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

// Lights gathered so far, and how often the bell was struck.
static u32 gathered, struck;

#define RATE 48000
static short sound[1024 * 2];
static u32 sound_time, chimed, chime_left, chime_note, rung, bell_left;
static float voices[7];

static float note(u32 n) {
    // A pentatonic scale from A3 up.
    static const float steps[5] = {220.0f, 246.94f, 277.18f, 329.63f, 369.99f};
    float f = steps[n % 5];
    for (n /= 5; n; n--) f *= 2;
    return f;
}

static float play_voice(u32 i, float frequency) {
    voices[i] += frequency * 1024.0f / RATE;
    if (voices[i] >= 1024.0f) voices[i] -= 1024.0f;
    return sine((s32)voices[i]);
}

// Runs on its own thread, so that slow
// drawing doesn't interrupt it, and keeps a tenth of a second ready.
static void plays(void *unused) {
    (void)unused;
    static const u8 tune[16] = {0, 2, 4, 5, 7, 5, 4, 2, 1, 3, 5, 6, 8, 6, 5, 3};
    for (;;) {
        if (bogo_audio_queued() >= RATE / 10) {
            call_sleep(5 * MILLISECOND, 0, 0, 0);
            continue;
        }
        u32 gather_now = load(&gathered);
        if (gather_now != chimed) chimed = gather_now, chime_note = 10 + chimed % 5, chime_left = RATE;
        u32 struck_now = load(&struck);
        if (struck_now != rung) rung = struck_now, bell_left = 2 * RATE;
        for (u32 i = 0; i < 1024; i++) {
            u32 at = sound_time + i, beat = at / (RATE / 3), within = at % (RATE / 3);
            float fade = 1.0f - (float)within / (RATE / 3), begin = clamp((float)within / 400.0f, 0, 1);
            float v = 0.16f * play_voice(0, note(tune[beat % 16])) * fade * fade * begin;
            v += 0.07f * play_voice(1, note(tune[beat / 8 * 8 % 16]) / 2);
            if (chime_left) {
                float left = (float)chime_left / RATE;
                v += 0.2f * left * left * (play_voice(2, note(chime_note)) + 0.4f * play_voice(3, note(chime_note) * 3));
                chime_left--;
            }
            if (bell_left) {
                // A bell's higher tones aren't whole multiples of its lowest, and fade sooner.
                float left = (float)bell_left / (2 * RATE), soon = left * left * left;
                v += 0.16f * left * left * play_voice(4, 554.37f) + 0.12f * soon * play_voice(5, 554.37f * 2.76f) + 0.07f * soon * soon * play_voice(6, 554.37f * 5.4f);
                bell_left--;
            }
            float side = 0.15f * sine((s32)(at / 256));
            sound[i * 2] = (short)(v * (1 - side) * 30000), sound[i * 2 + 1] = (short)(v * (1 + side) * 30000);
        }
        bogo_audio_play(sound, 1024);
        store(&sound_time, sound_time + 1024);
    }
}

static u8 sound_stack[16384] __attribute__((aligned(16)));

static int start_sound(void) {
    u32 thread;
    return call_create_thread(&thread, plays, 0, sound_stack + sizeof sound_stack, 40, 1) == 0 && call_start_thread(thread, 0, 0, 0) == 0;
}
