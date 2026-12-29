// What games made with the oldest SDKs still ask for.
#pragma once
#include "newer.h"

SDK(void, start_debug_pad, "_ZN2nn3hid18InitializeDebugPadEv", void);
SDK(void, debug_pad, "_ZN2nn3hid16GetDebugPadStateEPNS0_13DebugPadStateE", u32 *);
SDK(void, disconnect, "_ZN2nn3hid14DisconnectNpadERKj", const u32 *);
SDK(void, set_drift, "_ZN2nn3hid25SetGyroscopeZeroDriftModeERKNS0_19SixAxisSensorHandleERKNS0_22GyroscopeZeroDriftModeE", const u32 *, const u32 *);
SDK(u32, show_controllers, "_ZN2nn3hid21ShowControllerSupportERKNS0_20ControllerSupportArgE", const u32 *);

SDK(int, is_language, "_ZN2nn8settingseqERKNS0_8LanguageERKNS0_12LanguageCodeE", const u32 *, const char *);
SDK(u64, language_code, "_ZN2nn8settings12LanguageCode4MakeENS0_8LanguageE", u32);

// A program with an old SDK never asks for a save. The console has made one before the program starts, so it mounts
// that at once. `first` is the first start ever, and any other finds what the first one left.
static int old_save(int first) {
    struct user user;
    u64 file, folder;
    s64 count;
    u32 kind;
    char text[8];
    static struct entry entries[4];
    CHECK(last_user(&user) == 0 && mount_save("save", &user) == 0);
    CHECK(open_folder(&folder, "save:/", FOLDERS | FILES) == 0 && read_folder(&count, entries, folder, 4) == 0 && count == (first ? 0 : 2));
    close_folder(folder);
    if (first) {
        CHECK(entry_type(&kind, "save:/0") == NOT_FOUND && open_file(&file, "save:/0/game.sav", READ) == NOT_FOUND);
        CHECK(create_folder("save:/0") == 0 && create_file("save:/0/game.sav", 8) == 0 && write_some("save:/0/game.sav", "progress", 8) == 0);
        CHECK(create_file("save:/option.sav", 4) == 0 && write_some("save:/option.sav", "loud", 4) == 0 && commit_save("save") == 0);
        unmount("save");
        CHECK(mount_save("save", &user) == 0);
    }
    CHECK(open_file(&file, "save:/0/game.sav", READ) == 0 && read_whole(file, 0, text, 8) == 0 && equal(text, "progress", 8));
    close_file(file);
    CHECK(open_file(&file, "save:/option.sav", READ) == 0 && read_whole(file, 0, text, 4) == 0 && equal(text, "loud", 4));
    close_file(file), unmount("save");
    return 1;
}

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

    // A code is eight characters, which may be at any address.
    static char room[16] __attribute__((aligned(8)));
    u64 ours = language();
    for (int at = 0; at < 8; at++) {
        for (int i = 0; i < 8; i++) room[at + i] = (char)(ours >> (8 * i));
        int count = 0;
        for (u32 i = 0; i < 20; i++) {
            int same = is_language(&i, room + at) & 0xff;
            CHECK(same == (language_code(i) == ours));
            count += same;
        }
        CHECK(count == 1);
    }
    CHECK((is_language(&first, NOWHERE) & 0xff) == 0);
    return 1;
}
