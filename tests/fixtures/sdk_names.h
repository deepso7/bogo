// What a game asks the SDK for that a Switch's services would answer: files, saves, controllers,
// sound and the rest of `switch.sdk`, by the linker's names.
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
    NO_SPACE = 0x4E02, NO_APPEND = 6201 << 9 | 2, BAD_OFFSET = 3005 << 9 | 2,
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
SDK(u32, start_output, "_ZN2nn5audio13StartAudioOutEPNS0_8AudioOutE", void *);
SDK(void, stop_output, "_ZN2nn5audio12StopAudioOutEPNS0_8AudioOutE", void *);
SDK(void, close_sound, "_ZN2nn5audio13CloseAudioOutEPNS0_8AudioOutE", void *);
SDK(s32, sound_rate, "_ZN2nn5audio21GetAudioOutSampleRateEPKNS0_8AudioOutE", const void *);
SDK(s32, sound_channels, "_ZN2nn5audio23GetAudioOutChannelCountEPKNS0_8AudioOutE", const void *);
SDK(void, set_buffer, "_ZN2nn5audio21SetAudioOutBufferInfoEPNS0_14AudioOutBufferEPvmm", struct sound_buffer *, void *, u64, u64);
SDK(int, append, "_ZN2nn5audio20AppendAudioOutBufferEPNS0_8AudioOutEPNS0_14AudioOutBufferE", void *, struct sound_buffer *);
SDK(struct sound_buffer *, released, "_ZN2nn5audio25GetReleasedAudioOutBufferEPNS0_8AudioOutE", void *);

struct parts { s32 second, minute, hour, day, month, year, weekday, day_of_year, summer, unused; s64 offset; const char *zone; };
SDK(s64, clock_now, "_ZN2nn4time23StandardUserSystemClock3nowEv", void);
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
__attribute__((unused)) static NOINLINE u64 get_ready(void) {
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
SDK(u32, commit_with, "_ZN2nn2fs6CommitEPKcRKNS0_12CommitOptionE", const char *, const u32 *);
SDK(u32, device_save_size, "_ZN2nn2fs21GetDeviceSaveDataSizeEPlS1_", s64 *, s64 *);
SDK(u32, extend_save, "_ZN2nn2fs14ExtendSaveDataERKNS_7account3UidEll", const struct user *, s64, s64);
SDK(u32, extend_device_save, "_ZN2nn2fs20ExtendDeviceSaveDataEll", s64, s64);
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

// `nn::time::CalendarTime` and what else is known about a day.
struct calendar { s16 year; signed char month, day, hour, minute, second, unused; };
struct calendar_extra { s32 weekday, day_of_year; char zone[8]; s32 summer, offset; };
SDK(u32, calendar_time, "_ZN2nn4time14ToCalendarTimeEPNS0_12CalendarTimeEPNS0_22CalendarAdditionalInfoERKNS0_9PosixTimeE", struct calendar *, struct calendar_extra *, const s64 *);
SDK(u32, library_room, "_ZN2nn2ro13GetBufferSizeEPmPKv", u64 *, const void *);
SDK(void, unload_module, "_ZN2nn2ro12UnloadModuleEPNS0_6ModuleE", void *);
SDK(s32, list_recorders, "_ZN2nn5audio12ListAudioInsEPNS0_11AudioInInfoEi", void *, s32);
SDK(u32, ask_for_controllers, "_ZN2nn3hid21ShowControllerSupportEPNS0_27ControllerSupportResultInfoERKNS0_20ControllerSupportArgE", u32 *, const void *);
SDK(u32, show_keyboard, "_ZN2nn5swkbd12ShowKeyboardEPNS0_6StringERKNS0_15ShowKeyboardArgE", void *, const void *);
SDK(s32, close_socket, "_ZN2nn6socket5CloseEi", s32);
s32 EOS_Initialize(const void *options);
const char *EOS_EResult_ToString(s32 result);
void *EOS_Platform_Create(const void *options);
s32 EOS_Auth_GetLoginStatus(void *auth, void *account);

__attribute__((unused)) static int equal(const char *a, const char *b, u64 size) {
    for (u64 i = 0; i < size; i++) if (a[i] != b[i]) return 0;
    return 1;
}

__attribute__((unused)) static u32 write_some(const char *name, const void *from, u64 size) {
    u64 file;
    u32 flush = 1, result = open_file(&file, name, WRITE | APPEND);
    if (result) return result;
    result = write_file(file, 0, from, size, &flush);
    close_file(file);
    return result;
}
