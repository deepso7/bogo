// What a game asks the SDK for that a Switch's services would answer: files, saves, controllers,
// sound and the rest of `switch.sdk`. Each group first does what a game does, then what one shouldn't.
#pragma once
#include "calls.h"

typedef unsigned short u16;
typedef short s16;

// A function of the SDK, by its linker name.
#define SDK(result, name, symbol, ...) result name(__VA_ARGS__) __asm__(symbol)

struct user { u64 a, b; };
struct user_handle { struct user id; u64 unknown; };
struct entry { char name[0x304]; u8 kind; u8 unused[3]; s64 size; };

enum {
    NOT_FOUND = 0x202, EXISTS = 0x402, NOT_EMPTY = 0x1002, NAME_EXISTS = 0x7802,
    BAD_PATH = 6002 << 9 | 2, NOT_MOUNTED = 6905 << 9 | 2, WRONG_MODE = 6000 << 9 | 2, READ_ONLY = 6369 << 9 | 2,
    NO_APPEND = 6201 << 9 | 2, BAD_OFFSET = 3005 << 9 | 2,
    READ = 1, WRITE = 2, APPEND = 4, FOLDERS = 1, FILES = 2,
};

SDK(u32, last_user, "_ZN2nn7account17GetLastOpenedUserEPNS0_3UidE", struct user *);
SDK(int, open_preselected, "_ZN2nn7account22TryOpenPreselectedUserEPNS0_10UserHandleE", struct user_handle *);
SDK(u32, user_id, "_ZN2nn7account9GetUserIdEPNS0_3UidERKNS0_10UserHandleE", struct user *, const struct user_handle *);
SDK(u32, nickname, "_ZN2nn7account11GetNicknameEPNS0_8NicknameERKNS0_3UidE", char *, const struct user *);
SDK(u32, list_users, "_ZN2nn7account12ListAllUsersEPiPNS0_3UidEi", s32 *, struct user *, s32);

SDK(u32, rom_cache_size, "_ZN2nn2fs22QueryMountRomCacheSizeEPm", u64 *);
SDK(u32, mount_rom, "_ZN2nn2fs8MountRomEPKcPvm", const char *, void *, u64);
SDK(u32, ensure_save, "_ZN2nn2fs14EnsureSaveDataERKNS_7account3UidE", const struct user *);
SDK(u32, mount_save, "_ZN2nn2fs13MountSaveDataEPKcRKNS_7account3UidE", const char *, const struct user *);
SDK(void, unmount, "_ZN2nn2fs7UnmountEPKc", const char *);
SDK(u32, commit, "_ZN2nn2fs6CommitEPKc", const char *);
SDK(u32, open_file, "_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci", u64 *, const char *, s32);
SDK(void, close_file, "_ZN2nn2fs9CloseFileENS0_10FileHandleE", u64);
SDK(u32, file_size, "_ZN2nn2fs11GetFileSizeEPlNS0_10FileHandleE", s64 *, u64);
SDK(u32, set_file_size, "_ZN2nn2fs11SetFileSizeENS0_10FileHandleEl", u64, s64);
SDK(u32, read_file, "_ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvm", u64 *, u64, s64, void *, u64);
SDK(u32, read_whole, "_ZN2nn2fs8ReadFileENS0_10FileHandleElPvm", u64, s64, void *, u64);
SDK(u32, write_file, "_ZN2nn2fs9WriteFileENS0_10FileHandleElPKvmRKNS0_11WriteOptionE", u64, s64, const void *, u64, const u32 *);
SDK(u32, flush_file, "_ZN2nn2fs9FlushFileENS0_10FileHandleE", u64);
SDK(u32, entry_type, "_ZN2nn2fs12GetEntryTypeEPNS0_18DirectoryEntryTypeEPKc", u32 *, const char *);
SDK(u32, create_file, "_ZN2nn2fs10CreateFileEPKcl", const char *, s64);
SDK(u32, delete_file, "_ZN2nn2fs10DeleteFileEPKc", const char *);
SDK(u32, create_folder, "_ZN2nn2fs15CreateDirectoryEPKc", const char *);
SDK(u32, delete_folder, "_ZN2nn2fs15DeleteDirectoryEPKc", const char *);
SDK(u32, delete_all, "_ZN2nn2fs26DeleteDirectoryRecursivelyEPKc", const char *);
SDK(u32, rename_file, "_ZN2nn2fs10RenameFileEPKcS2_", const char *, const char *);
SDK(u32, open_folder, "_ZN2nn2fs13OpenDirectoryEPNS0_15DirectoryHandleEPKci", u64 *, const char *, s32);
SDK(u32, read_folder, "_ZN2nn2fs13ReadDirectoryEPlPNS0_14DirectoryEntryENS0_15DirectoryHandleEl", s64 *, struct entry *, u64, s64);
SDK(void, close_folder, "_ZN2nn2fs14CloseDirectoryENS0_15DirectoryHandleE", u64);

// `nn::os::SystemEventType`. This program's own SDK lays it out as it likes; see sdk.c.
struct event { u32 writer, reader; u64 unused[4]; };

SDK(void, oe_initialize, "_ZN2nn2oe10InitializeEv", void);
SDK(struct event *, news_event, "_ZN2nn2oe27GetNotificationMessageEventEv", void);
SDK(int, pop_news, "_ZN2nn2oe25TryPopNotificationMessageEPj", u32 *);
SDK(void, set_focus_mode, "_ZN2nn2oe20SetFocusHandlingModeENS0_17FocusHandlingModeE", s32);
SDK(void, want_resume, "_ZN2nn2oe28SetResumeNotificationEnabledEb", int);
SDK(s32, focus_state, "_ZN2nn2oe20GetCurrentFocusStateEv", void);
SDK(s32, operation_mode, "_ZN2nn2oe16GetOperationModeEv", void);
SDK(s32, performance_mode, "_ZN2nn2oe18GetPerformanceModeEv", void);
SDK(void, set_performance, "_ZN2nn2oe27SetPerformanceConfigurationENS0_15PerformanceModeEi", s32, s32);
SDK(void, resolution, "_ZN2nn2oe27GetDefaultDisplayResolutionEPiS1_", s32 *, s32 *);
SDK(u64, language, "_ZN2nn2oe18GetDesiredLanguageEv", void);

struct pad { s64 sample; u64 buttons; s32 left_x, left_y, right_x, right_y; u32 attributes, unused; };
struct shake { float low, low_frequency, high, high_frequency; };
SDK(void, set_styles, "_ZN2nn3hid24SetSupportedNpadStyleSetENS_4util10BitFlagSetILi32ENS0_12NpadStyleTagEEE", u32);
SDK(u32, pad_style, "_ZN2nn3hid15GetNpadStyleSetERKj", const u32 *);
SDK(void, full_state, "_ZN2nn3hid12GetNpadStateEPNS0_16NpadFullKeyStateERKj", struct pad *, const u32 *);
SDK(void, handheld_state, "_ZN2nn3hid12GetNpadStateEPNS0_17NpadHandheldStateERKj", struct pad *, const u32 *);
SDK(void, bind_style_event, "_ZN2nn3hid27BindNpadStyleSetUpdateEventERKjPNS_2os15SystemEventTypeENS3_14EventClearModeE", const u32 *, struct event *, s32);
SDK(s32, motors, "_ZN2nn3hid25GetVibrationDeviceHandlesEPNS0_21VibrationDeviceHandleEiRKjNS_4util10BitFlagSetILi32ENS0_12NpadStyleTagEEE", u32 *, s32, const u32 *, u32);
SDK(void, send_shake, "_ZN2nn3hid18SendVibrationValueERKNS0_21VibrationDeviceHandleERKNS0_14VibrationValueE", const u32 *, const struct shake *);

struct sound_parameter { s32 rate; u16 channels, unused; };
struct sound_buffer { const void *samples; u64 room, size, unused[3]; };
SDK(void, sound_defaults, "_ZN2nn5audio27InitializeAudioOutParameterEPNS0_17AudioOutParameterE", struct sound_parameter *);
SDK(u32, open_sound, "_ZN2nn5audio19OpenDefaultAudioOutEPNS0_8AudioOutEPNS_2os11SystemEventERKNS0_17AudioOutParameterE", void *, struct event *, const struct sound_parameter *);
SDK(u32, start_sound, "_ZN2nn5audio13StartAudioOutEPNS0_8AudioOutE", void *);
SDK(void, stop_sound, "_ZN2nn5audio12StopAudioOutEPNS0_8AudioOutE", void *);
SDK(void, close_sound, "_ZN2nn5audio13CloseAudioOutEPNS0_8AudioOutE", void *);
SDK(s32, sound_rate, "_ZN2nn5audio21GetAudioOutSampleRateEPKNS0_8AudioOutE", const void *);
SDK(s32, sound_channels, "_ZN2nn5audio23GetAudioOutChannelCountEPKNS0_8AudioOutE", const void *);
SDK(void, set_buffer, "_ZN2nn5audio21SetAudioOutBufferInfoEPNS0_14AudioOutBufferEPvmm", struct sound_buffer *, void *, u64, u64);
SDK(int, append, "_ZN2nn5audio20AppendAudioOutBufferEPNS0_8AudioOutEPNS0_14AudioOutBufferE", void *, struct sound_buffer *);
SDK(struct sound_buffer *, released, "_ZN2nn5audio25GetReleasedAudioOutBufferEPNS0_8AudioOutE", void *);

struct parts { s32 second, minute, hour, day, month, year, weekday, day_of_year, summer, unused; s64 offset; const char *zone; };
SDK(s64, now, "_ZN2nn4time23StandardUserSystemClock3nowEv", void);
SDK(u32, posix_now, "_ZN2nn4time23StandardUserSystemClock14GetCurrentTimeEPNS0_9PosixTimeE", s64 *);
SDK(struct parts *, local_time, "localtime", const s64 *);
SDK(s64, from_parts, "mktime", struct parts *);
SDK(void, ask_for_network, "_ZN2nn4nifm20SubmitNetworkRequestEv", void);
SDK(int, is_on_hold, "_ZN2nn4nifm22IsNetworkRequestOnHoldEv", void);
SDK(int, is_available, "_ZN2nn4nifm18IsNetworkAvailableEv", void);
SDK(s32, new_socket, "_ZN2nn6socket6SocketENS0_6FamilyENS0_4TypeENS0_8ProtocolE", s32, s32, s32);
SDK(u32, register_module, "_ZN2nn2ro18RegisterModuleInfoEPNS0_16RegistrationInfoEPKv", void *, const void *);
SDK(s32, count_add_ons, "_ZN2nn3aoc17CountAddOnContentEv", void);
SDK(u32, open_display, "_ZN2nn2vi18OpenDefaultDisplayEPPNS0_7DisplayE", void **);
SDK(u32, native_window, "_ZN2nn2vi15GetNativeWindowEPPvPNS0_5LayerE", void **, void *);

#define NOWHERE ((void *)0x10)

// The rest of what a game calls while it starts. These only have to return.
#define READY(list) \
    list("nndiagStartup") list("_ZN2nn4diag34InitializeApplicationAbortObserverEv") list("_ZN2nn2fs24InitializeForApplicationEv") \
    list("_ZN2nn3aoc10InitializeEv") list("_ZN2nn4pctl10InitializeEv") list("_ZN2nn7account10InitializeEv") list("_ZN2nn2ro10InitializeEv") \
    list("_ZN2nn2vi10InitializeEv") list("_ZN2nn3hid14InitializeNpadEv") list("_ZN2nn4time10InitializeEv") list("_ZN2nn4nifm10InitializeEv") \
    list("_ZN2nn2fs25EnableGlobalFileDataCacheEPvm") list("_ZN2nn2fs26DisableGlobalFileDataCacheEv") \
    list("_ZN2nn2fs29EnableIndividualFileDataCacheEPKcPvm") list("_ZN2nn2fs30DisableIndividualFileDataCacheEPKc") \
    list("_ZN2nn2fs14ExtendSaveDataERKNS_7account3UidEll") list("_ZN2nn2fs26SetPriorityOnCurrentThreadENS0_8PriorityE") \
    list("_ZN2nn2oe15SetCpuBoostModeENS0_12CpuBoostModeE") list("_ZN2nn2oe17FinishStartupLogoEv") \
    list("_ZN2nn2oe23BeginBlockingHomeButtonEv") list("_ZN2nn2oe21EndBlockingHomeButtonEv") \
    list("_ZN2nn2oe29BeginAutoSleepDisabledSectionEv") list("_ZN2nn2oe27EndAutoSleepDisabledSectionEv") \
    list("_ZN2nn2oe38SetUserInactivityDetectionTimeExtendedEb") list("_ZN2nn2oe15EnableRecordingEv") list("_ZN2nn2oe16DisableRecordingEv") \
    list("_ZN2nn2oe16EnableScreenShotEv") list("_ZN2nn2oe17DisableScreenShotEv") \
    list("_ZN2nn2oe42SetOperationModeChangedNotificationEnabledEb") list("_ZN2nn2oe44SetPerformanceModeChangedNotificationEnabledEb") \
    list("_ZN2nn3hid22SetSupportedNpadIdTypeEPKjm") list("_ZN2nn3hid28SetNpadJoyAssignmentModeDualERKj") \
    list("_ZN2nn3hid30SetNpadJoyAssignmentModeSingleERKj") list("_ZN2nn6socket10InitializeERKNS0_6ConfigE") \
    list("_ZN2nv18InitializeGraphicsEPvm") list("_ZN2nv20SetGraphicsAllocatorEPFPvmmS0_EPFvS0_S0_EPFS0_S0_mS0_ES0_") \
    list("_ZN2nv28SetGraphicsDevtoolsAllocatorEPFPvmmS0_EPFvS0_S0_EPFS0_S0_mS0_ES0_") list("_ZN2nn2vi19SetLayerScalingModeEPNS0_5LayerENS0_11ScalingModeE") \
    list("_ZN2nn2ro20UnregisterModuleInfoEPNS0_16RegistrationInfoE") list("_ZN2nn2ro8FinalizeEv") list("_ZN2nn4time8FinalizeEv") list("_ZN2nn6socket8FinalizeEv")

// Assembly, because so many different types aren't worth declaring.
#define CALL_READY(name) "mov x0, xzr\n mov x1, xzr\n mov x2, xzr\n mov x3, xzr\n bl " name "\n cbnz x0, 1f\n"
static NOINLINE u64 get_ready(void) {
    register u64 result __asm__("x0");
    __asm__ volatile(READY(CALL_READY) "1:\n" : "=r"(result) : : "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x30", "cc", "memory");
    return result;
}

SDK(u32, open_preselected_too, "_ZN2nn7account19OpenPreselectedUserEPNS0_10UserHandleE", struct user_handle *);
SDK(u32, open_user, "_ZN2nn7account8OpenUserEPNS0_10UserHandleERKNS0_3UidE", struct user_handle *, const struct user *);
SDK(void, close_user, "_ZN2nn7account9CloseUserERKNS0_10UserHandleE", const struct user_handle *);
SDK(u32, count_users, "_ZN2nn7account12GetUserCountEPi", s32 *);
SDK(u32, user_exists, "_ZN2nn7account16GetUserExistenceEPbRKNS0_3UidE", u8 *, const struct user *);
SDK(u32, choose_user, "_ZN2nn7account16ShowUserSelectorEPNS0_3UidERKNS0_21UserSelectionSettingsE", struct user *, const void *);

SDK(int, is_mounted, "_ZN2nn2fs9IsMountedEPKc", const char *);
SDK(int, is_path_mounted, "_ZN2nn2fs13IsPathMountedEPKc", const char *);
SDK(int, save_exists, "_ZN2nn2fs18IsSaveDataExistingERKNS_7account3UidE", const struct user *);
SDK(u32, mount_device_save, "_ZN2nn2fs19MountDeviceSaveDataEPKc", const char *);
SDK(u32, save_size, "_ZN2nn2fs15GetSaveDataSizeEPlS1_RKNS_7account3UidE", s64 *, s64 *, const struct user *);
SDK(u32, free_space, "_ZN2nn2fs16GetFreeSpaceSizeEPlPKc", s64 *, const char *);
SDK(u32, longest_path, "_ZN2nn2fs16GetPathLengthMaxEPmPKc", u64 *, const char *);
SDK(u32, commit_save, "_ZN2nn2fs14CommitSaveDataEPKc", const char *);
SDK(u32, commit_many, "_ZN2nn2fs6CommitEPKPKci", const char *const *, s32);
SDK(s32, open_mode, "_ZN2nn2fs15GetFileOpenModeENS0_10FileHandleE", u64);
SDK(u32, count_folder, "_ZN2nn2fs22GetDirectoryEntryCountEPlNS0_15DirectoryHandleE", s64 *, u64);
SDK(u32, clean_folder, "_ZN2nn2fs25CleanDirectoryRecursivelyEPKc", const char *);

SDK(s32, performance_for, "_ZN2nn2oe27GetPerformanceConfigurationENS0_15PerformanceModeE", s32);
SDK(void, display_version, "_ZN2nn2oe17GetDisplayVersionEPNS0_14DisplayVersionE", char *);
SDK(u32, wanted_styles, "_ZN2nn3hid24GetSupportedNpadStyleSetEv", void);
SDK(void, pair_state, "_ZN2nn3hid12GetNpadStateEPNS0_16NpadJoyDualStateERKj", struct pad *, const u32 *);
SDK(s32, full_states, "_ZN2nn3hid13GetNpadStatesEPNS0_16NpadFullKeyStateEiRKj", struct pad *, s32, const u32 *);
SDK(void, set_hold, "_ZN2nn3hid18SetNpadJoyHoldTypeENS0_15NpadJoyHoldTypeE", s64);
SDK(s64, get_hold, "_ZN2nn3hid18GetNpadJoyHoldTypeEv", void);
SDK(void, prepare_motor, "_ZN2nn3hid25InitializeVibrationDeviceERKNS0_21VibrationDeviceHandleE", const u32 *);
SDK(void, motor_info, "_ZN2nn3hid22GetVibrationDeviceInfoEPNS0_19VibrationDeviceInfoERKNS0_21VibrationDeviceHandleE", u32 *, const u32 *);
SDK(void, send_shakes, "_ZN2nn3hid6detail19SendVibrationValuesEPKNS0_21VibrationDeviceHandleEPKNS0_14VibrationValueEi", const u32 *, const struct shake *, s32);
SDK(void, shake_now, "_ZN2nn3hid23GetActualVibrationValueEPNS0_14VibrationValueERKNS0_21VibrationDeviceHandleE", struct shake *, const u32 *);
SDK(int, may_shake, "_ZN2nn3hid20IsVibrationPermittedEv", void);

SDK(u32, open_silently, "_ZN2nn5audio19OpenDefaultAudioOutEPNS0_8AudioOutERKNS0_17AudioOutParameterE", void *, const struct sound_parameter *);
SDK(u32, open_named, "_ZN2nn5audio12OpenAudioOutEPNS0_8AudioOutEPNS_2os11SystemEventEPKcRKNS0_17AudioOutParameterE", void *, struct event *, const char *, const struct sound_parameter *);
SDK(s32, sound_state, "_ZN2nn5audio16GetAudioOutStateEPKNS0_8AudioOutE", const void *);
SDK(s32, sound_format, "_ZN2nn5audio23GetAudioOutSampleFormatEPKNS0_8AudioOutE", const void *);
SDK(s32, count_buffers, "_ZN2nn5audio22GetAudioOutBufferCountEPKNS0_8AudioOutE", const void *);
SDK(int, holds_buffer, "_ZN2nn5audio22ContainsAudioOutBufferEPKNS0_8AudioOutEPKNS0_14AudioOutBufferE", const void *, const struct sound_buffer *);
SDK(void *, buffer_samples, "_ZN2nn5audio28GetAudioOutBufferDataPointerEPKNS0_14AudioOutBufferE", const struct sound_buffer *);
SDK(u64, buffer_size, "_ZN2nn5audio25GetAudioOutBufferDataSizeEPKNS0_14AudioOutBufferE", const struct sound_buffer *);
SDK(void, set_volume, "_ZN2nn5audio17SetAudioOutVolumeEPNS0_8AudioOutEf", void *, float);
SDK(s32, list_sounds, "_ZN2nn5audio13ListAudioOutsEPNS0_12AudioOutInfoEi", void *, s32);

SDK(int, is_time_ready, "_ZN2nn4time13IsInitializedEv", void);
SDK(struct parts *, local_time_into, "localtime_r", const s64 *, struct parts *);
SDK(void, forget_network, "_ZN2nn4nifm20CancelNetworkRequestEv", void);
SDK(void, wait_for_network, "_ZN2nn4nifm27SubmitNetworkRequestAndWaitEv", void);
SDK(u32, own_address, "_ZN2nn4nifm26GetCurrentPrimaryIpAddressEP7in_addr", u32 *);
SDK(void *, find_host, "_ZN2nn6socket16GetHostEntByNameEPKc", const char *);
SDK(s32, socket_error, "_ZN2nn6socket12GetLastErrnoEv", void);
SDK(u32, load_module, "_ZN2nn2ro10LoadModuleEPNS0_6ModuleEPKvPvmi", void *, const void *, void *, u64, s32);
SDK(u32, find_symbol, "_ZN2nn2ro12LookupSymbolEPmPKc", u64 *, const char *);
SDK(s32, list_add_ons, "_ZN2nn3aoc16ListAddOnContentEPiii", s32 *, s32, s32);
SDK(u32, create_layer, "_ZN2nn2vi11CreateLayerEPPNS0_5LayerEPNS0_7DisplayE", void **, void *);

static int equal(const char *a, const char *b, u64 size) {
    for (u64 i = 0; i < size; i++) if (a[i] != b[i]) return 0;
    return 1;
}

static u32 write_some(const char *name, const void *from, u64 size) {
    u64 file;
    u32 flush = 1, result = open_file(&file, name, WRITE | APPEND);
    if (result) return result;
    result = write_file(file, 0, from, size, &flush);
    close_file(file);
    return result;
}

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

    CHECK(open_file(&file, "rom:/folder/nothing", READ) == NOT_FOUND && open_file(&file, "rom:/folder", READ) == NOT_FOUND);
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
    CHECK(start_sound(out) == 0);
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
    stop_sound(out);
    close_sound(out);
    CHECK(append(out, &buffers[0]) == 0);
    return 1;
}

static int others(void) {
    s64 a, b;
    void *display, *window;
    static u8 module[0x400];
    CHECK((a = now()) > 1577836800 && a < 4102444800 && posix_now(&b) == 0 && b >= a && b <= a + 60 && posix_now(NOWHERE) != 0);
    struct parts *p = local_time(&a), copy;
    CHECK(p && p->year >= 120 && p->month < 12 && p->zone && p->zone[0]);
    copy = *p;
    CHECK(from_parts(&copy) == a && local_time(NOWHERE) == 0);

    ask_for_network();
    CHECK(is_on_hold() == 1 && is_on_hold() == 0 && is_available() == 0 && new_socket(2, 1, 0) == -1);
    // A thread that only asks must not keep a processor busy.
    u64 start = ticks();
    for (int i = 0; i < 100; i++) CHECK(is_available() == 0);
    CHECK((ticks() - start) / TICKS_PER_MILLISECOND >= 100);
    CHECK(register_module(module, module) != 0 && count_add_ons() == 0);
    CHECK(open_display(&display) == 0 && display && native_window(&window, display) == 0 && window && native_window(NOWHERE, 0) != 0);
    return 1;
}

// What fewer games call.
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
    CHECK(sound_state(first) == 1 && start_sound(first) == 0 && sound_state(first) == 0 && sound_format(first) == 2 && list_sounds(NOWHERE, 1) == 0);
    set_volume(first, 0.5f), set_buffer(&buffer, mono, sizeof mono, sizeof mono);
    CHECK(buffer_samples(&buffer) == mono && buffer_size(&buffer) == sizeof mono && append(first, &buffer) == 1);
    CHECK(count_buffers(first) == 1 && holds_buffer(first, &buffer) == 1 && count_buffers(second) == 0 && holds_buffer(second, &buffer) == 0);
    for (int i = 0; i < 500 && released(first) != &buffer; i++) call_sleep(2 * MILLISECOND, 0, 0, 0);
    CHECK(count_buffers(first) == 0);
    close_sound(first), close_sound(second);

    struct parts parts;
    s64 time = now();
    u32 address;
    void *layer;
    CHECK(is_time_ready() == 1 && local_time_into(&time, &parts) == &parts && from_parts(&parts) == time);
    ask_for_network(), forget_network();
    CHECK(is_on_hold() == 0);
    wait_for_network();
    CHECK(is_on_hold() == 0 && own_address(&address) != 0 && find_host("example.com") == 0 && socket_error() != 0);
    CHECK(load_module(first, first, second, 128, 0) != 0 && find_symbol(&symbol, "x") != 0 && list_add_ons(&id, 0, 1) == 0 && create_layer(&layer, 0) == 0 && layer);
    return 1;
}

// For the test that kills the program while it saves: two files that must always be of the same time.

static u64 page[0x2000];

static void number(char *out, u64 n) { for (int i = 7; i >= 0; i--, n /= 10) out[i] = (char)('0' + n % 10); }

static int save_until_killed(void) {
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

// For the test of the app: says for ten seconds, or until minus is pressed, which buttons go down, where
// the sticks are, and which messages come.
static int watch(void) {
    u32 one = 0, message;
    u64 before = 0;
    s32 stick = 0;
    struct pad pad;
    struct event *news = news_event();
    set_styles(7), set_focus_mode(1), want_resume(1);
    call_print((u64)"watching\n", 9, 0, 0);
    for (int i = 0; i < 2000; i++) {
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
