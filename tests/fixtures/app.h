// What a program can call in the Android app, besides the functions in calls.h.
#pragma once
#include "calls.h"

enum {
    BUTTON_A = 1 << 0, BUTTON_B = 1 << 1, BUTTON_X = 1 << 2, BUTTON_Y = 1 << 3,
    BUTTON_LEFT_STICK = 1 << 4, BUTTON_RIGHT_STICK = 1 << 5,
    BUTTON_L1 = 1 << 6, BUTTON_R1 = 1 << 7, BUTTON_L2 = 1 << 8, BUTTON_R2 = 1 << 9,
    BUTTON_START = 1 << 10, BUTTON_SELECT = 1 << 11,
    BUTTON_LEFT = 1 << 12, BUTTON_UP = 1 << 13, BUTTON_RIGHT = 1 << 14, BUTTON_DOWN = 1 << 15,
};

// Touches are in the pixels of the last picture shown. Outside it they are negative or too large.
struct input {
    u32 buttons;
    // -32767 to 32767, right and up positive. Triggers are 0 to 32767.
    s32 left_x, left_y, right_x, right_y, left_trigger, right_trigger;
    u32 touch_count;
    struct { s32 id, x, y; } touches[10];
};

// Shows a picture: a byte each of red, green, blue and an unused one. 0, or -1.
u64 bogo_video_present(const u32 *pixels, u32 width, u32 height);
// Waits for the display's next frame. The number of frames so far.
u64 bogo_video_wait(void);
u64 bogo_input_state(struct input *out);
// 48 kHz stereo. Answers how many frames were taken, which may be fewer.
s64 bogo_audio_play(const short *samples, u64 frames);
u64 bogo_audio_queued(void);
u64 bogo_audio_underruns(void);
