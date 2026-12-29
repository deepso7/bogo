// What games made with the oldest SDKs still ask for.
#pragma once
#include "newer.h"

SDK(void, start_debug_pad, "_ZN2nn3hid18InitializeDebugPadEv", void);
SDK(void, debug_pad, "_ZN2nn3hid16GetDebugPadStateEPNS0_13DebugPadStateE", u32 *);
SDK(void, disconnect, "_ZN2nn3hid14DisconnectNpadERKj", const u32 *);
SDK(void, set_drift, "_ZN2nn3hid25SetGyroscopeZeroDriftModeERKNS0_19SixAxisSensorHandleERKNS0_22GyroscopeZeroDriftModeE", const u32 *, const u32 *);
SDK(u32, show_controllers, "_ZN2nn3hid21ShowControllerSupportERKNS0_20ControllerSupportArgE", const u32 *);

SDK(int, is_language, "_ZN2nn8settingseqERKNS0_8LanguageERKNS0_12LanguageCodeE", const u32 *, const u64 *);
SDK(u64, language_code, "_ZN2nn8settings12LanguageCode4MakeENS0_8LanguageE", u32);

static int older(void) {
    static u32 state[9], argument[8] = {7, 7, 7, 7, 7, 7, 7, 7};
    for (int i = 0; i < 9; i++) state[i] = 0x77777777;
    start_debug_pad(), debug_pad(state);
    CHECK((state[0] | state[1]) != 0 && state[8] == 0x77777777);
    for (int i = 2; i < 8; i++) CHECK(state[i] == 0);
    debug_pad(NOWHERE);
    u32 first = 0, mode = 1;
    disconnect(&first), set_drift(&first, &mode);
    // The window's argument isn't a place for its result.
    CHECK(show_controllers(argument) == 0 && argument[0] == 7 && argument[1] == 7);

    u64 ours = language();
    int count = 0;
    for (u32 i = 0; i < 20; i++) {
        CHECK(is_language(&i, &ours) == (language_code(i) == ours));
        count += is_language(&i, &ours);
    }
    CHECK(count == 1);
    return 1;
}
