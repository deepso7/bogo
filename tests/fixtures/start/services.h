// The checks of what `switch.sdk` answers. Each group first does what a game does, then what one
// shouldn't.
#pragma once
#include "sdk_names.h"

static int user_and_rom(void) {
    static u8 cache[0x4000];
    struct user user = {0}, again;
    struct user_handle handle;
    u64 size, read, file, folder;
    s64 length, count;
    s32 users;
    u32 kind;
    char text[64];
    static struct entry entries[4];
    CHECK(last_user(&user) == 0 && (user.a | user.b) != 0);
    CHECK(open_preselected(&handle) == 1 && user_id(&again, &handle) == 0 && again.a == user.a && again.b == user.b);
    CHECK(nickname(text, &user) == 0 && text[0] != 0 && list_users(&users, &again, 1) == 0 && users == 1);
    CHECK(user_id(NOWHERE, &handle) != 0 && last_user(NOWHERE) != 0);

    CHECK(open_file(&file, "rom:/folder/hello.txt", READ) == NOT_MOUNTED);
    CHECK(rom_cache_size(&size) == 0 && size <= sizeof cache && mount_rom("rom", cache, sizeof cache) == 0);
    CHECK(open_file(&file, "rom:/folder/hello.txt", READ) == 0 && file_size(&length, file) == 0 && length == 21);
    CHECK(read_file(&read, file, 6, text, sizeof text) == 0 && read == 15 && equal(text, "from a folder.\n", 15));
    CHECK(read_whole(file, 0, text, 5) == 0 && equal(text, "Hello", 5) && read_whole(file, 0, text, 22) == BAD_OFFSET);
    CHECK(read_file(&read, file, 21, text, 1) == 0 && read == 0 && read_file(&read, file, 22, text, 1) == BAD_OFFSET);
    CHECK(read_file(&read, file, -1, text, 1) == BAD_OFFSET && read_file(&read, file, 0, NOWHERE, 5) != 0);
    // The program's own code, which it can't write to.
    CHECK(read_file(&read, file, 0, (void *)&user_and_rom, 5) != 0);
    CHECK(write_file(file, 0, text, 1, &kind) == WRONG_MODE);
    close_file(file);
    CHECK(read_file(&read, file, 0, text, 1) != 0 && file_size(&length, 0) != 0);
    CHECK(entry_type(&kind, "rom:/folder") == 0 && kind == 0 && entry_type(&kind, "rom:/folder/hello.txt") == 0 && kind == 1);
    CHECK(entry_type(&kind, "rom:\\folder\\.\\..\\folder//hello.txt") == 0 && kind == 1);
    CHECK(open_folder(&folder, "rom:/", FOLDERS | FILES) == 0);
    int found = 0;
    while (read_folder(&count, entries, folder, 1) == 0 && count == 1) found += equal(entries[0].name, "folder", 7) && entries[0].kind == 0;
    close_folder(folder);
    CHECK(found == 1 && read_folder(&count, entries, folder, 1) != 0);

    CHECK(open_file(&file, "rom:/folder/nothing", READ) == NOT_FOUND && open_file(&file, "rom:/folder//nothing", READ) == NOT_FOUND && entry_type(&kind, "rom:/folder/nothing") == NOT_FOUND && open_file(&file, "rom:/folder", READ) == NOT_FOUND);
    CHECK(open_file(&file, "rom:/folder/hello.txt", WRITE) == READ_ONLY && create_file("rom:/new", 1) == READ_ONLY);
    CHECK(open_file(&file, "rom:/../secret.txt", READ) == BAD_PATH && open_file(&file, "rom:/folder/../../secret.txt", READ) == BAD_PATH);
    // Links that lead out of the folder.
    CHECK(open_file(&file, "rom:/link.txt", READ) == NOT_FOUND && open_file(&file, "rom:/linked/secret.txt", READ) == NOT_FOUND);
    CHECK(open_folder(&folder, "rom:/linked", FOLDERS | FILES) == NOT_FOUND);
    CHECK(open_file(&file, NOWHERE, READ) != 0 && open_file(NOWHERE, "rom:/folder/hello.txt", READ) != 0 && open_file(&file, "no colon", READ) == BAD_PATH);
    return 1;
}

static int saves(void) {
    struct user user;
    u64 file, folder;
    s64 length, count;
    u32 kind;
    char text[8];
    static struct entry entries[8];
    CHECK(last_user(&user) == 0 && ensure_save(&user) == 0 && mount_save("save", &user) == 0 && mount_save("save", &user) == NAME_EXISTS);
    CHECK(open_file(&file, "save:/Profile1.sav", READ) == NOT_FOUND);
    CHECK(create_file("save:/Profile1.sav", 4) == 0 && create_file("save:/Profile1.sav", 4) == EXISTS);
    CHECK(create_file("save:/no/file", 4) == NOT_FOUND);
    CHECK(open_file(&file, "save:/Profile1.sav", WRITE) == 0 && write_file(file, 0, "abcd", 4, &kind) == 0);
    CHECK(write_file(file, 2, "abcd", 4, &kind) == NO_APPEND && write_file(file, 0, NOWHERE, 4, &kind) != 0);
    CHECK(set_file_size(file, 6) == 0 && write_file(file, 2, "wxyz", 4, &kind) == 0 && flush_file(file) == 0);
    CHECK(file_size(&length, file) == 0 && length == 6 && read_whole(file, 0, text, 6) == WRONG_MODE);
    close_file(file);
    CHECK(write_some("save:/Profile1.sav", "abcdefgh", 8) == 0);
    CHECK(open_file(&file, "save:/Profile1.sav", READ) == 0 && read_whole(file, 0, text, 8) == 0 && equal(text, "abcdefgh", 8));
    close_file(file);

    CHECK(create_folder("save:/a") == 0 && create_folder("save:/a") == EXISTS && create_file("save:/a/one", 0) == 0);
    CHECK(rename_file("save:/a/one", "save:/a/two") == 0 && rename_file("save:/a/one", "save:/a/three") == NOT_FOUND);
    CHECK(rename_file("save:/a/two", "save:/Profile1.sav") == EXISTS && rename_file("save:/a", "save:/a/b") != 0);
    CHECK(delete_folder("save:/a") == NOT_EMPTY && delete_file("save:/a") == NOT_FOUND && delete_folder("save:/a/two") == NOT_FOUND);
    CHECK(open_folder(&folder, "save:/", FOLDERS | FILES) == 0 && read_folder(&count, entries, folder, 8) == 0 && count == 2);
    close_folder(folder);
    CHECK(open_folder(&folder, "save:/", FILES) == 0 && read_folder(&count, entries, folder, 8) == 0 && count == 1);
    CHECK(equal(entries[0].name, "Profile1.sav", 13) && entries[0].kind == 1 && entries[0].size == 8);
    close_folder(folder);
    CHECK(commit("save") == 0 && commit("nothing") == NOT_MOUNTED && commit("rom") == 0);
    CHECK(create_file("save:/../escaped", 1) == BAD_PATH && delete_all("save:/") == BAD_PATH);

    // What isn't committed is gone when the save is mounted again.
    CHECK(write_some("save:/Profile1.sav", "XXXXXXXX", 8) == 0 && create_file("save:/late", 1) == 0 && delete_all("save:/a") == 0);
    unmount("save");
    CHECK(open_file(&file, "save:/Profile1.sav", READ) == NOT_MOUNTED && mount_save("save", &user) == 0);
    CHECK(open_file(&file, "save:/Profile1.sav", READ) == 0 && read_whole(file, 0, text, 8) == 0 && equal(text, "abcdefgh", 8));
    close_file(file);
    CHECK(entry_type(&kind, "save:/a/two") == 0 && entry_type(&kind, "save:/late") == NOT_FOUND);
    return 1;
}

// The save as it was committed below, however often it is looked at.
static int is_as_committed(void) {
    u64 file;
    s64 length;
    u32 kind;
    char text[8];
    CHECK(mount_device_save("device") == 0);
    CHECK(entry_type(&kind, "device:/new") == NOT_FOUND && entry_type(&kind, "device:/b") == NOT_FOUND && entry_type(&kind, "device:/day/moved") == NOT_FOUND);
    CHECK(open_file(&file, "device:/day/one", READ) == 0 && file_size(&length, file) == 0 && length == 4 && read_whole(file, 0, text, 4) == 0 && equal(text, "good", 4));
    close_file(file), unmount("device");
    return 1;
}

// As a game does that mounts its save for each thing it does, leaves it mounted while it writes, commits a list of
// that one name, and unmounts without a commit to give up.
static int one_mount_for_each_call(void) {
    const char *names[] = {"device"};
    struct user user;
    u64 file;
    u32 kind, flush = 1;
    s64 size, journal;
    unmount("save");
    // It makes its save larger, and looks whether that was enough.
    CHECK(device_save_size(&size, &journal) == 0 && extend_device_save(size + 0x4000000, 0x4000000) == 0);
    CHECK(device_save_size(&size, &size) == 0 && size == journal && device_save_size(&size, &journal) == 0 && size == journal + 0x4000000);
    CHECK(last_user(&user) == 0 && extend_save(&user, 1, size) == 0 && device_save_size(&size, &journal) == 0 && journal == size);
    CHECK(extend_device_save(-1, 0) != 0 && device_save_size(NOWHERE, &journal) != 0);
    CHECK(mount_device_save("device") == 0 && create_folder("device:/day") == 0 && create_file("device:/day/one", 0) == 0 && write_some("device:/day/one", "good", 4) == 0);
    CHECK(commit_many(names, 1) == 0);
    unmount("device");
    for (int i = 0; i < 20; i++) CHECK(is_as_committed());
    // Every kind of change is given up.
    for (int what = 0; what < 9; what++) {
        CHECK(mount_device_save("device") == 0);
        if (what == 0) CHECK(create_file("device:/new", 1) == 0);
        if (what == 1) CHECK(create_folder("device:/b") == 0);
        if (what == 2) CHECK(delete_file("device:/day/one") == 0);
        if (what == 3) CHECK(delete_all("device:/day") == 0);
        if (what == 4) CHECK(clean_folder("device:/day") == 0);
        if (what == 5) CHECK(rename_file("device:/day/one", "device:/day/moved") == 0);
        if (what == 6) { CHECK(open_file(&file, "device:/day/one", WRITE) == 0 && write_file(file, 0, "bad!", 4, &flush) == 0); close_file(file); }
        if (what == 7) { CHECK(open_file(&file, "device:/day/one", WRITE) == 0 && set_file_size(file, 0) == 0); close_file(file); }
        // A file that is still open belongs to what was given up.
        if (what == 8) CHECK(open_file(&file, "device:/day/one", WRITE) == 0 && write_file(file, 0, "bad!", 4, &flush) == 0);
        unmount("device");
        CHECK(is_as_committed());
        if (what == 8) { CHECK(write_file(file, 0, "ugly", 4, &flush) == 0); close_file(file); CHECK(is_as_committed()); }
    }
    // And what comes after that counts.
    CHECK(mount_device_save("device") == 0 && write_some("device:/day/one", "best", 4) == 0 && commit_many(names, 1) == 0);
    unmount("device");
    char text[4];
    CHECK(mount_device_save("device") == 0 && open_file(&file, "device:/day/one", READ) == 0 && read_whole(file, 0, text, 4) == 0 && equal(text, "best", 4));
    close_file(file), unmount("device");
    CHECK(mount_device_save("device") == 0 && delete_all("device:/day") == 0 && commit_many(names, 1) == 0 && entry_type(&kind, "device:/day") == NOT_FOUND);
    unmount("device");
    CHECK(last_user(&user) == 0 && mount_save("save", &user) == 0);
    return 1;
}

static int is_signalled(const struct event *e, s64 timeout) {
    u32 index;
    return call_wait(&index, &e->reader, 1, timeout) == 0;
}

static int applet_and_pad(void) {
    static struct event style;
    u32 message, handles[2], one = 0, handheld = 0x20, none = 3;
    s32 width, height;
    struct pad pad;
    oe_initialize();
    struct event *news = news_event();
    CHECK(news && news == news_event() && news->reader != 0 && !is_signalled(news, 0));
    set_focus_mode(1);
    CHECK(pop_news(&message) == 0 && pop_news(NOWHERE) == 0 && focus_state() == 1 && operation_mode() == 1 && performance_mode() == 1);
    resolution(&width, &height);
    CHECK(width == 1920 && height == 1080);
    set_performance(1, 0x20004);
    char code[9] = {0};
    u64 text = language();
    for (int i = 0; i < 8; i++) code[i] = (char)(text >> (8 * i));
    CHECK(code[0] >= 'a' && code[0] <= 'z' && code[1] >= 'a' && code[1] <= 'z');

    // A whole controller, a pair or the handheld console, as Hades asks for.
    set_styles(7);
    bind_style_event(&one, &style, 1);
    CHECK(is_signalled(&style, 100 * MILLISECOND));
    CHECK(pad_style(&one) == 1 && pad_style(&handheld) == 0 && pad_style(&none) == 0 && pad_style(NOWHERE) == 0);
    full_state(&pad, &one);
    CHECK(pad.attributes == 1 && pad.sample > 0);
    handheld_state(&pad, &handheld);
    CHECK(pad.attributes == 0 && pad.buttons == 0);
    full_state(NOWHERE, &one);
    set_styles(2);
    CHECK(pad_style(&one) == 0 && pad_style(&handheld) == 2);
    handheld_state(&pad, &handheld);
    CHECK((pad.attributes & 1) == 1);
    set_styles(7);
    struct shake strong = {0.5f, 160, 0.5f, 320}, still = {0, 160, 0, 320}, odd = {__builtin_nanf(""), -1, 1e30f, 0};
    s32 count = motors(handles, 2, &one, 1);
    CHECK(count == 0 || count == 2);
    for (s32 i = 0; i < count; i++) send_shake(&handles[i], &odd), send_shake(&handles[i], &strong);
    if (count) call_sleep(50 * MILLISECOND, 0, 0, 0);
    for (s32 i = 0; i < count; i++) send_shake(&handles[i], &still);
    return 1;
}

// Four buffers of 1024 frames, each filled again as soon as it was played, for half a second.
static int sound(void) {
    static s16 samples[4][2048];
    static u8 out[128] __attribute__((aligned(16)));
    static struct event played;
    struct sound_buffer buffers[4], *done;
    struct sound_parameter wanted, odd = {44100, 2, 0};
    sound_defaults(&wanted);
    CHECK(open_sound(out, &played, &odd) != 0 && open_sound(NOWHERE, &played, &wanted) != 0);
    CHECK(open_sound(out, &played, &wanted) == 0 && sound_rate(out) == 48000 && sound_channels(out) == 2);
    CHECK(released(out) == 0);
    for (u32 i = 0; i < 4; i++) {
        for (u32 k = 0; k < 2048; k++) samples[i][k] = (s16)(((k / 2) % 96 < 48 ? 1 : -1) * 500);
        set_buffer(&buffers[i], samples[i], sizeof samples[i], sizeof samples[i]);
        CHECK(append(out, &buffers[i]) == 1);
    }
    CHECK(start_output(out) == 0);
    u64 start = ticks();
    for (u32 count = 0; count < 24;) {
        CHECK(is_signalled(&played, 2000 * MILLISECOND));
        call_reset_signal(played.reader, 0, 0, 0);
        while ((done = released(out))) {
            CHECK(done == &buffers[count % 4]);
            if (++count <= 20) CHECK(append(out, done) == 1);
        }
    }
    u64 took = (ticks() - start) / TICKS_PER_MILLISECOND;
    // 24 buffers take 512 ms. A device's own buffer hides a little of the start, and emulators are slow.
    CHECK(took >= 350 && took < 5000);
    struct sound_buffer bad;
    set_buffer(&bad, NOWHERE, 4096, 4096);
    CHECK(append(out, &bad) == 0 && append(&bad, &buffers[0]) == 0);
    stop_output(out);
    close_sound(out);
    CHECK(append(out, &buffers[0]) == 0);
    return 1;
}

static int others(void) {
    s64 a, b;
    void *display, *window;
    static u8 module[0x400];
    CHECK((a = clock_now()) > 1577836800 && a < 4102444800 && posix_now(&b) == 0 && b >= a && b <= a + 60 && posix_now(NOWHERE) != 0);
    struct parts *p = local_time(&a), copy;
    CHECK(p && p->year >= 120 && p->month < 12 && p->zone && p->zone[0]);
    copy = *p;
    CHECK(from_parts(&copy) == a && local_time(NOWHERE) == 0);

    ask_for_network();
    CHECK(is_on_hold() == 1 && is_on_hold() == 0 && is_available() == 0 && new_socket(2, 1, 0) == -1);
    // A thread that only asks must not keep a processor busy.
    // The stretch of time in which it may ask often began with the questions above, so it ends first. Otherwise a
    // busy machine can leave too little of it for the thread to sleep in.
    call_sleep(110 * MILLISECOND, 0, 0, 0);
    u64 start = ticks();
    for (int i = 0; i < 100; i++) CHECK(is_available() == 0);
    CHECK((ticks() - start) / TICKS_PER_MILLISECOND >= 50);
    CHECK(register_module(module, module) != 0 && count_add_ons() == 0);
    CHECK(open_display(&display) == 0 && display && native_window(&window, display) == 0 && window && native_window(NOWHERE, 0) != 0);
    return 1;
}

// What fewer games call.
static u8 page_of_library[0x5000];

static int rarer(void) {
    struct user user, stranger = {1, 2};
    struct user_handle handle;
    s32 count, id;
    s64 size, journal, entries;
    u64 file, folder, length, symbol;
    u8 exists;
    CHECK(last_user(&user) == 0 && open_preselected_too(&handle) == 0 && open_user(&handle, &user) == 0 && open_user(&handle, &stranger) != 0);
    CHECK(count_users(&count) == 0 && count == 1 && user_exists(&exists, &user) == 0 && exists == 1 && user_exists(&exists, &stranger) == 0 && exists == 0);
    CHECK(choose_user(&user, 0) == 0);
    close_user(&handle);

    const char *names[] = {"rom", "save"}, *wrong[] = {"save", NOWHERE};
    CHECK(is_mounted("save") == 1 && is_mounted("other") == 0 && is_path_mounted("rom:/x") == 1 && is_path_mounted("x") == 0);
    CHECK(save_exists(&user) == 1 && mount_device_save("device") == 0 && save_size(&size, &journal, &user) == 0 && size > 0 && journal > 0);
    CHECK(free_space(&size, "save:/") == 0 && size > 0 && longest_path(&length, "save:/") == 0 && length >= 0x300);
    CHECK(create_folder("device:/d") == 0 && create_file("device:/d/x", 1) == 0 && open_folder(&folder, "save:/d", FILES) == 0);
    CHECK(count_folder(&entries, folder) == 0 && entries == 1);
    close_folder(folder);
    CHECK(clean_folder("save:/d") == 0 && delete_folder("save:/d") == 0);
    CHECK(commit_save("save") == 0 && commit_many(names, 2) == 0 && commit_many(wrong, 2) != 0 && commit_many(NOWHERE, 1) != 0 && commit_many(names, -1) != 0);
    CHECK(open_file(&file, "rom:/folder/hello.txt", READ) == 0 && open_mode(file) == READ);
    close_file(file);

    char version[16];
    display_version(version);
    CHECK(version[0] >= '1' && performance_for(1) != performance_for(0));
    u32 one = 0, info[2], motor = 3;
    struct pad pads[2];
    struct shake still;
    CHECK(wanted_styles() == 7 && full_states(pads, 2, &one) == 1 && pads[0].attributes == 1 && full_states(pads, 0, &one) == 0 && full_states(NOWHERE, 2, &one) == 0);
    pair_state(pads, &one);
    CHECK(pads[0].attributes == 0);
    set_hold(1);
    CHECK(get_hold() == 1 && may_shake() == 1);
    prepare_motor(&motor), motor_info(info, &motor), shake_now(&still, &motor), send_shakes(&motor, &still, 1), send_shakes(&motor, NOWHERE, -1);
    CHECK(info[0] == 1 && info[1] == 1 && still.low == 0);

    static u8 first[128] __attribute__((aligned(16))), second[128] __attribute__((aligned(16)));
    static s16 mono[480];
    static struct event played;
    struct sound_parameter one_channel = {48000, 1, 0};
    struct sound_buffer buffer;
    CHECK(open_silently(first, &one_channel) == 0 && open_named(second, &played, "default", &one_channel) == 0 && sound_channels(first) == 1);
    CHECK(sound_state(first) == 1 && start_output(first) == 0 && sound_state(first) == 0 && sound_format(first) == 2 && list_sounds(NOWHERE, 1) == 0);
    set_volume(first, 0.5f), set_buffer(&buffer, mono, sizeof mono, sizeof mono);
    CHECK(buffer_samples(&buffer) == mono && buffer_size(&buffer) == sizeof mono && append(first, &buffer) == 1);
    CHECK(count_buffers(first) == 1 && holds_buffer(first, &buffer) == 1 && count_buffers(second) == 0 && holds_buffer(second, &buffer) == 0);
    for (int i = 0; i < 500 && released(first) != &buffer; i++) call_sleep(2 * MILLISECOND, 0, 0, 0);
    CHECK(count_buffers(first) == 0);
    close_sound(first), close_sound(second);

    struct parts parts;
    s64 time = clock_now();
    u32 address;
    void *layer;
    CHECK(is_time_ready() == 1 && local_time_into(&time, &parts) == &parts && from_parts(&parts) == time);
    ask_for_network(), forget_network();
    CHECK(is_on_hold() == 0);
    wait_for_network();
    CHECK(is_on_hold() == 0 && own_address(&address) != 0 && find_host("example.com") == 0 && socket_error() != 0);
    CHECK(load_module(first, first, second, 128, 0) != 0 && find_symbol(&symbol, "x") != 0 && list_add_ons(&id, 0, 1) == 0 && create_layer(&layer, 0) == 0 && layer);

    struct calendar date;
    struct calendar_extra more;
    CHECK(calendar_time(&date, &more, &time) == 0 && calendar_time(&date, 0, &time) == 0 && calendar_time(NOWHERE, 0, &time) != 0);
    CHECK(date.year == parts.year + 1900 && date.month == parts.month + 1 && date.day == parts.day && date.hour == parts.hour && date.minute == parts.minute && date.second == parts.second);
    CHECK(more.weekday == parts.weekday && more.day_of_year == parts.day_of_year && more.offset == parts.offset && more.zone[0] == parts.zone[0]);
    CHECK(list_recorders(NOWHERE, 4) == 0 && show_keyboard(0, 0) != 0 && close_socket(3) == -1 && ask_for_controllers(info, 0) == 0 && info[0] == 1);
    return 1;
}

// A game loads its online library, which bogo answers for. Any other library is refused.
static int online_library(void) {
    static struct { u32 start[4], magic, version, size, flags, text[2], read_only[2], data[2], bss, unused, name[2]; char text_of_name[32]; } file;
    static u64 module[32];
    u64 room;
    file.magic = 0x304F524E, file.bss = 0x5000, file.read_only[0] = 0x40;
    const char ours[] = "D:/EOSSDK-Some.nrs", other[] = "D:/Another.nrs";
    for (u32 i = 0; i < sizeof other; i++) file.text_of_name[i] = other[i];
    CHECK(library_room(&room, &file) != 0 && load_module(module, &file, page_of_library, 0x5000, 1) != 0);
    for (u32 i = 0; i < sizeof ours; i++) file.text_of_name[i] = ours[i];
    CHECK(library_room(&room, &file) == 0 && room == 0x5000 && load_module(module, &file, page_of_library, room, 1) == 0);
    CHECK(library_room(&room, NOWHERE) != 0 && library_room(&room, (void *)-8L) != 0 && library_room(NOWHERE, &file) != 0);
    file.read_only[0] = 0xFFFFFFF0;
    CHECK(library_room(&room, &file) != 0);
    s32 result = EOS_Initialize(0);
    CHECK(result != 0 && equal(EOS_EResult_ToString(result), "EOS_NoConnection", 17) && EOS_Platform_Create(0) == 0 && EOS_Auth_GetLoginStatus(0, 0) == 0);
    unload_module(module);
    return 1;
}

// For the test that kills the program while it saves: two files that must always be of the same time.

static u64 page[0x2000];

static void number(char *out, u64 n) { for (int i = 7; i >= 0; i--, n /= 10) out[i] = (char)('0' + n % 10); }

// With a pause between them, as a game saves, or without.
static int save_until_killed(s64 pause) {
    struct user user;
    CHECK(last_user(&user) == 0 && mount_save("save", &user) == 0);
    create_file("save:/a", 0), create_file("save:/b", 0), create_folder("save:/c");
    for (u64 n = 1; n < 100000; n++) {
        char name[] = "save:/c/00000000", line[] = "stored 00000000\n";
        for (u32 i = 0; i < 0x2000; i++) page[i] = n;
        number(name + 8, n), number(line + 7, n);
        CHECK(write_some("save:/a", page, sizeof page) == 0 && create_file(name, 0) == 0 && write_some("save:/b", page, sizeof page) == 0);
        CHECK(commit("save") == 0);
        call_print((u64)line, sizeof line - 1, 0, 0);
        CHECK(delete_file(name) == 0);
        if (pause) call_sleep((u64)pause, 0, 0, 0);
    }
    return 1;
}

static int check_killed_save(void) {
    struct user user;
    u64 file, folder;
    s64 count;
    static struct entry entries[2];
    CHECK(last_user(&user) == 0 && mount_save("save", &user) == 0);
    CHECK(open_file(&file, "save:/a", READ) == 0 && read_whole(file, 0, page, sizeof page) == 0);
    close_file(file);
    u64 n = page[0];
    for (u32 i = 0; i < 0x2000; i++) CHECK(page[i] == n);
    CHECK(open_file(&file, "save:/b", READ) == 0 && read_whole(file, 0, page, sizeof page) == 0);
    close_file(file);
    for (u32 i = 0; i < 0x2000; i++) CHECK(page[i] == n);
    char name[9] = {0}, line[] = "found 00000000\n";
    number(name, n), number(line + 6, n);
    CHECK(open_folder(&folder, "save:/c", FILES) == 0 && read_folder(&count, entries, folder, 2) == 0 && count == 1 && equal(entries[0].name, name, 9));
    call_print((u64)line, sizeof line - 1, 0, 0);
    return 1;
}

// For the test of the app: says for half a minute, or until minus is pressed, which buttons go down, where
// the sticks are, and which messages come.
static int watch(void) {
    u32 one = 0, message;
    u64 before = 0;
    s32 stick = 0;
    struct pad pad;
    struct event *news = news_event();
    set_styles(7), set_focus_mode(1), want_resume(1);
    call_print((u64)"watching\n", 9, 0, 0);
    for (int i = 0; i < 6000; i++) {
        char line[] = "pressed 00000000\n", at[] = "stick 00000000\n", news_line[] = "message 00000000\n";
        full_state(&pad, &one);
        if (pad.buttons & ~before) number(line + 8, pad.buttons & ~before), call_print((u64)line, sizeof line - 1, 0, 0);
        before = pad.buttons;
        if (pad.left_x != stick) number(at + 6, (u64)(pad.left_x < 0 ? -pad.left_x : pad.left_x)), call_print((u64)at, sizeof at - 1, 0, 0);
        stick = pad.left_x;
        if (is_signalled(news, 5 * MILLISECOND)) {
            call_reset_signal(news->reader, 0, 0, 0);
            CHECK(focus_state() == 1);
            // The event may come once more for news that is known already.
            if (!pop_news(&message)) continue;
            number(news_line + 8, message), call_print((u64)news_line, sizeof news_line - 1, 0, 0);
        }
        if (before & 1 << 11) break;
    }
    return 1;
}
