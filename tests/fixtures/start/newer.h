// What games made with newer SDKs ask for: their own clients of services, fonts, motion, and services
// that bogo doesn't have.
#pragma once
#include "services.h"

SDK(u32, find_services, "_ZN2nn2sf4hipc31InitializeHipcServiceResolutionEv", void);
SDK(u32, connect_service, "_ZN2nn2sf4hipc20ConnectToHipcServiceEPNS_3svc6HandleEPKc", u32 *, const char *);
SDK(void, close_session, "_ZN2nn2sf4hipc24CloseClientSessionHandleENS_3svc6HandleE", u32);
SDK(u32, pointer_room, "_ZN2nn2sf4hipc6client22QueryPointerBufferSizeEPtNS_3svc6HandleE", u16 *, u32);
SDK(u32, make_domain, "_ZN2nn2sf4hipc6client22ConvertSessionToDomainEPNS0_4cmif18CmifDomainObjectIdENS_3svc6HandleE", u32 *, u32);
SDK(u32, copy_session, "_ZN2nn2sf4hipc6client16DuplicateSessionEPNS_3svc6HandleES4_", u32 *, u32);
SDK(u32, send_message, "_ZN2nn2sf4hipc15SendSyncRequestENS_3svc6HandleEPvm", u32, void *, u64);

static int own_client(void) {
    static u32 message[64];
    u32 session, copy, object;
    u16 room = 1;
    CHECK(find_services() == 0 && connect_service(&session, "nobody") == 0xE15 && connect_service(&session, NOWHERE) != 0 && connect_service(NOWHERE, "olsc:u") != 0);
    CHECK(connect_service(&session, "olsc:u") == 0 && pointer_room(&room, session) == 0 && room == 0);
    message[0] = 4, message[1] = 8, message[4] = 0x49434653, message[6] = 7, message[8] = 0x1234;
    CHECK(send_message(session, message, sizeof message) == 0 && message[4] == 0x4F434653 && message[6] == 0 && message[8] == 0);
    // The answer isn't a request.
    CHECK(send_message(session, message, sizeof message) != 0 && send_message(session, NOWHERE, 256) != 0);
    CHECK(make_domain(&object, session) == 0 && object != 0 && copy_session(&copy, session) == 0 && copy != session);
    message[0] = 4, message[1] = 12, message[4] = 1, message[5] = object, message[8] = 0x49434653, message[12] = 5;
    CHECK(send_message(copy, message, sizeof message) == 0 && message[8] == 0x4F434653 && message[12] == 0);
    close_session(session);
    CHECK(send_message(session, message, sizeof message) != 0 && copy_session(&copy, session) != 0 && send_message(3, message, sizeof message) != 0);
    // An answer stays within the size of the message, and one without room for it is refused.
    for (u32 i = 0; i < 64; i++) message[i] = 0x77777777;
    message[0] = 4, message[1] = 8, message[4] = 0x49434653;
    CHECK(connect_service(&session, "olsc:u") == 0 && send_message(session, message, 24) != 0 && message[4] == 0x49434653);
    CHECK(send_message(session, message, 64) == 0 && message[4] == 0x4F434653 && message[1] == 14 && message[15] == 0 && message[16] == 0x77777777 && message[63] == 0x77777777);
    // A call that fails changes nothing: the session is no domain, and no place is used up.
    CHECK(make_domain(NOWHERE, session) != 0);
    message[0] = 4, message[1] = 8, message[4] = 0x49434653;
    CHECK(send_message(session, message, sizeof message) == 0 && message[4] == 0x4F434653);
    for (int i = 0; i < 100; i++) CHECK(connect_service(NOWHERE, "olsc:u") != 0 && copy_session(NOWHERE, session) != 0);
    CHECK(copy_session(&copy, session) == 0);
    close_session(copy), close_session(session);
    // Places are used again.
    for (int i = 0; i < 200; i++) { CHECK(connect_service(&session, "olsc:u") == 0); close_session(session); }
    return 1;
}

struct steady { s64 seconds; u64 source[2]; };
struct context { s64 offset; struct steady at; };
struct snapshot { struct context user, network; s64 user_time, network_time; struct calendar user_date, network_date; struct calendar_extra user_extra, network_extra; struct steady at; char zone[0x24]; u8 corrects, kind, unused[2]; };
_Static_assert(sizeof(struct snapshot) == 0xD0, "a snapshot's size");
SDK(u32, steady_now, "_ZN2nn4time38GetStandardSteadyClockCurrentTimePointEPNS0_20SteadyClockTimePointE", struct steady *);
SDK(u32, clock_context, "_ZN2nn4time23StandardUserSystemClock21GetSystemClockContextEPNS0_18SystemClockContextE", struct context *);
SDK(u32, adjustable_now, "_ZN2nn4time25AdjustableUserSystemClock14GetCurrentTimeEPNS0_9PosixTimeE", s64 *);
SDK(u32, network_now, "_ZN2nn4time26StandardNetworkSystemClock14GetCurrentTimeEPNS0_9PosixTimeE", s64 *);
SDK(int, network_is_right, "_ZN2nn4time26StandardNetworkSystemClock20IsAccuracySufficientEv", void);
SDK(int, real_time, "_ZN2nn4time41GetStandardUserSystemClockCurrentTimespecEP8timespec", s64 *);
SDK(int, steady_time, "_ZN2nn4time37GetStandardSteadyClockCurrentTimespecEP8timespec", s64 *);
SDK(u32, zone_place, "_ZN2nn4time21GetDeviceLocationNameEPNS0_12LocationNameE", char *);
SDK(u32, load_zone, "_ZN2nn4time16LoadTimeZoneRuleEPNS0_12TimeZoneRuleERKNS0_12LocationNameE", void *, const char *);
SDK(u32, calendar_by_rule, "_ZN2nn4time14ToCalendarTimeEPNS0_12CalendarTimeEPNS0_22CalendarAdditionalInfoERKNS0_9PosixTimeERKNS0_12TimeZoneRuleE", struct calendar *, struct calendar_extra *, const s64 *, const void *);
SDK(u32, time_by_rule, "_ZN2nn4time11ToPosixTimeEPiPNS0_9PosixTimeEiRKNS0_12CalendarTimeERKNS0_12TimeZoneRuleE", s32 *, s64 *, s32, const struct calendar *, const void *);
SDK(u32, take_snapshot, "_ZN2nn4time13ClockSnapshot29CreateWithStandardSystemClockEPS1_", struct snapshot *);
SDK(int, span_between, "_ZN2nn4time20CalculateSpanBetweenEPNS_8TimeSpanERKNS0_13ClockSnapshotES5_", s64 *, const struct snapshot *, const struct snapshot *);
SDK(s64, changed_by_user, "_ZN2nn4time48CalculateStandardUserSystemClockDifferenceByUserERKNS0_13ClockSnapshotES3_", const struct snapshot *, const struct snapshot *);

static int clocks(void) {
    static u8 rule[0x4000];
    static struct snapshot first, second;
    struct steady steady;
    struct context context, again;
    struct calendar date;
    s64 now, back, pair[2];
    s32 count = 0;
    char zone[0x24];
    CHECK(steady_now(&steady) == 0 && steady.seconds >= 0 && (steady.source[0] | steady.source[1]) && steady_now(NOWHERE) != 0);
    CHECK(clock_context(&context) == 0 && clock_context(&again) == 0 && context.offset == again.offset && context.at.source[0] == steady.source[0]);
    CHECK(adjustable_now(&now) == 0 && now - (context.offset + steady.seconds) <= 2 && now - (context.offset + steady.seconds) >= -2);
    CHECK(network_now(&back) != 0 && network_is_right() == 0);
    CHECK(real_time(pair) == 0 && pair[0] >= now && pair[1] >= 0 && pair[1] < 1000000000 && steady_time(pair) == 0 && pair[0] >= steady.seconds && real_time(NOWHERE) != 0);
    CHECK(zone_place(zone) == 0 && zone[0] && load_zone(rule, zone) == 0);
    CHECK(calendar_by_rule(&date, 0, &now, rule) == 0 && time_by_rule(&count, &back, 1, &date, rule) == 0 && count == 1);
    // An hour's difference is right when clocks go back.
    CHECK(back == now || back == now + 3600 || back == now - 3600);
    CHECK(time_by_rule(&count, NOWHERE, 0, &date, rule) == 0 && count == 0 && time_by_rule(&count, NOWHERE, 1, &date, rule) != 0 && time_by_rule(&count, &back, 1, NOWHERE, rule) != 0);
    CHECK(take_snapshot(&first) == 0 && take_snapshot(NOWHERE) != 0 && first.kind == 1 && first.user_time >= now && first.network_time == 0 && first.user_date.year == date.year);
    second = first, second.at.seconds += 5, second.user.offset += 60;
    CHECK(span_between(&back, &first, &second) == 1 && back == 5000000000 && changed_by_user(&first, &second) == 60000000000 && changed_by_user(&first, NOWHERE) == 0);
    // Two runs may differ by a second, which isn't the user's doing.
    second.user.offset = first.user.offset + 1;
    CHECK(changed_by_user(&first, &second) == 0 && changed_by_user(&second, &first) == 0);
    second.at.source[0]++;
    CHECK(span_between(&back, &first, &second) == 0);
    return 1;
}

SDK(s32, font_state, "_ZN2nn2pl22GetSharedFontLoadStateENS0_14SharedFontTypeE", s32);
SDK(const u32 *, font_address, "_ZN2nn2pl20GetSharedFontAddressENS0_14SharedFontTypeE", s32);
SDK(u64, font_size, "_ZN2nn2pl17GetSharedFontSizeENS0_14SharedFontTypeE", s32);
struct font { u32 kind, unused; const u8 *bytes; u64 size; };
SDK(int, all_fonts, "_ZN2nn2pl13GetSharedFontEPiPNS0_14SharedFontDataEiNS_8settings12LanguageCodeE", s32 *, struct font *, s32, u64);

static int fonts(void) {
    struct font list[6];
    s32 count = 0;
    // Where Android isn't, there is no font either.
    if (!font_state(0)) { CHECK(font_address(0) == 0 && font_size(0) == 0 && all_fonts(&count, list, 6, 0) == 0); return 1; }
    const u32 *font = font_address(0);
    u64 size = font_size(0);
    CHECK(font && size > 1000 && font[0] == 0x18029A7F && (__builtin_bswap32(font[1]) ^ 0x49621806) == size - 8);
    CHECK(all_fonts(&count, list, 6, 0) == 1 && count == 6 && list[5].kind == 5 && list[0].bytes == (const u8 *)(font + 2) && list[0].size == size - 8);
    // A TrueType font, up to its last byte.
    volatile u8 last = list[0].bytes[size - 9];
    (void)last;
    CHECK(list[0].bytes[0] == 0 && list[0].bytes[1] == 1 && all_fonts(&count, NOWHERE, 6, 0) == 0 && all_fonts(&count, NOWHERE, -1, 0) == 1 && count == 0);
    return 1;
}

// When `nnMain` began.
static u64 begun;

struct motion { s64 since_last, sample; float weight[3], turning[3], angle[3], direction[9]; u32 connected, unused; };
struct touches { s64 sample; s32 count, unused; u8 fingers[16][40]; };
SDK(s32, motions, "_ZN2nn3hid22GetSixAxisSensorStatesEPNS0_18SixAxisSensorStateEiRKNS0_19SixAxisSensorHandleE", struct motion *, s32, const u32 *);
SDK(s32, touches, "_ZN2nn3hid20GetTouchScreenStatesILm16EEEiPNS0_16TouchScreenStateIXT_EEEi", struct touches *, s32);
SDK(void, one_touch, "_ZN2nn3hid19GetTouchScreenStateILm1EEEvPNS0_16TouchScreenStateIXT_EEE", void *);
SDK(void, keyboard, "_ZN2nn3hid16GetKeyboardStateEPNS0_13KeyboardStateE", u64 *);
SDK(s32, mice, "_ZN2nn3hid14GetMouseStatesEPNS0_10MouseStateEi", void *, s32);
SDK(u32, colours, "_ZN2nn3hid22GetNpadControllerColorEPNS0_19NpadControllerColorES2_RKj", u32 *, u32 *, const u32 *);
SDK(u8, lights, "_ZN2nn3hid19GetPlayerLedPatternERKj", const u32 *);
SDK(s32, region, "_ZN2nn2oe13GetRegionCodeEv", void);
SDK(void, volumes, "_ZN2nn2oe24GetExpectedVolumeBalanceEPfS1_", float *, float *);
SDK(s64, time_active, "_ZN2nn2oe25GetProgramTotalActiveTimeEv", void);

static int sensors(void) {
    static struct motion still[4];
    static struct touches touch;
    u32 handle = 0, left[2], right[2], one = 0, two = 1;
    u64 keys[6], small[8];
    float a, b;
    CHECK(motions(still, 4, &handle) == 4 && still[0].connected == 1 && still[0].weight[2] == -1 && still[0].direction[8] == 1 && still[1].sample == still[0].sample - 1);
    CHECK(motions(still, 0, &handle) == 0 && motions(still, -1, &handle) == 0 && motions(NOWHERE, 4, &handle) == 0);
    touch.count = 3, small[7] = 77;
    CHECK(touches(&touch, 1) == 1 && touch.count == 0 && touch.sample > 0 && touches(NOWHERE, 1) == 0 && touches(&touch, 0) == 0);
    // A state for one finger has 56 bytes, and nothing behind it changes.
    one_touch(NOWHERE), one_touch(small), keyboard(NOWHERE), keyboard(keys);
    CHECK(keys[0] > 0 && keys[1] == 0 && mice(NOWHERE, 1) == 0 && small[1] == 0 && small[7] == 77);
    CHECK(colours(left, right, &one) == 0 && left[0] == right[0] && colours(NOWHERE, right, &one) != 0 && lights(&one) == 1 && lights(&two) == 0);
    volumes(&a, &b);
    CHECK(region() >= 0 && region() <= 4 && a == 1 && b == 1);
    // Since the program started, not the machine. Loading may have taken a while before `begun`.
    CHECK(time_active() > 0 && (u64)time_active() / MILLISECOND < (ticks() - begun) / TICKS_PER_MILLISECOND + 10000);
    return 1;
}

SDK(u32, wireless, "_ZN2nn3ldn10InitializeEv", void);
SDK(u32, wireless_scan, "_ZN2nn3ldn4ScanEPNS0_11NetworkInfoEPiiRKNS0_10ScanFilterEi", void *, s32 *, s32, const void *, s32);
SDK(u32, wireless_event, "_ZN2nn3ldn22AttachStateChangeEventEPNS_2os15SystemEventTypeE", struct event *);
SDK(u32, tag_readers, "_ZN2nn3nfp11ListDevicesEPNS0_12DeviceHandleEPii", void *, s32 *, s32);
SDK(u32, deliveries, "_ZN2nn4bcat25MountDeliveryCacheStorageEv", void);
SDK(u32, report_saved, "_ZN2nn5prepo10PlayReport4SaveEv", void *);
SDK(u32, friends, "_ZN2nn7friends13GetFriendListEPiPNS0_6FriendERKNS_7account3UidEiiRKNS0_12FriendFilterE", s32 *, void *, const struct user *, s32, s32, const void *);
SDK(int, may_meet, "_ZN2nn4pctl32CheckFreeCommunicationPermissionEb", int);
SDK(u32, hide_words, "_ZN2nn3ngc15ProfanityFilter24MaskProfanityWordsInTextEPiPDsj", void *, s32 *, u16 *, u32);
SDK(u32, online_account, "_ZN2nn7account32IsNetworkServiceAccountAvailableEPbRKNS0_10UserHandleE", u8 *, const void *);
SDK(u32, account_token, "_ZN2nn7account37LoadNetworkServiceAccountIdTokenCacheEPmPcmRKNS0_10UserHandleE", u64 *, char *, u64, const void *);
SDK(u32, user_picture, "_ZN2nn7account16LoadProfileImageEPmPvmRKNS0_3UidE", u64 *, void *, u64, const struct user *);
SDK(void, random_bytes, "_ZN2nn6crypto36GenerateCryptographicallyRandomBytesEPvm", void *, u64);
SDK(u32, was_restored, "_ZN2nn2fs22GetSaveDataRestoreFlagEPbPKc", u8 *, const char *);
SDK(u32, mount_add_on, "_ZN2nn2fs17MountAddOnContentEPKciPvm", const char *, s32, void *, u64);
SDK(u32, vsync_event, "_ZN2nn2vi20GetDisplayVsyncEventEPNS_2os15SystemEventTypeEPNS0_7DisplayE", struct event *, void *);
SDK(void, show_error, "_ZN2nn3err9ShowErrorENS_6ResultE", u32);
s32 nnsocketSocket(s32, s32, s32);
s32 nnsocketGetLastErrno(void);
s32 nnsocketPoll(void *, u64, s32);
u32 nnsslInitialize(void);
u32 nnsslConnectionCreate(void *, void *);
SDK(const char *, address_error, "_ZN2nn6socket11GAIStrErrorENS0_7AiErrnoE", s32);
SDK(s32, find_address, "_ZN2nn6socket11GetAddrInfoEPKcS2_PK8addrinfoPPS3_", const char *, const char *, const void *, void **);

static int absent(void) {
    static struct event state, picture;
    static u8 random[600];
    struct user user;
    s32 count = 9;
    u64 size = 9, ones = 0;
    u8 on = 9;
    u16 text[] = {'h', 'i', 0};
    void *address = random;
    CHECK(last_user(&user) == 0 && wireless() != 0 && wireless_scan(0, &count, 4, 0, 1) != 0 && count == 0 && wireless_scan(0, NOWHERE, 4, 0, 1) != 0);
    CHECK(wireless_event(&state) == 0 && !is_signalled(&state, 0) && (count = 9, tag_readers(0, &count, 1)) != 0 && count == 0 && deliveries() != 0 && report_saved(0) == 0);
    CHECK((count = 9, friends(&count, 0, &user, 0, 10, 0)) != 0 && count == 0 && may_meet(1) == 1 && (count = 9, hide_words(0, &count, text, 1)) == 0 && count == 0 && text[0] == 'h');
    CHECK(online_account(&on, 0) == 0 && on == 0 && account_token(&size, 0, 0, 0) != 0 && size == 0 && (size = 9, user_picture(&size, 0, 0, &user)) != 0 && size == 0);
    random_bytes(random, sizeof random - 1), random_bytes(NOWHERE, 5);
    for (u32 i = 0; i < sizeof random; i++) for (u32 b = 0; b < 8; b++) ones += random[i] >> b & 1;
    CHECK(ones > 2000 && ones < 2800 && random[sizeof random - 1] == 0);
    CHECK((on = 9, was_restored(&on, "save")) == 0 && on == 0 && mount_add_on("more", 1, 0, 0) != 0);
    CHECK(nnsocketSocket(2, 1, 0) == -1 && nnsocketGetLastErrno() != 0 && nnsocketPoll(0, 0, 0) == -1 && nnsslInitialize() == 0 && nnsslConnectionCreate(0, 0) != 0);
    CHECK(find_address("example.com", 0, 0, &address) != 0 && address == 0 && address_error(4)[0]);
    show_error(0x202);

    // Those that the program has closed make room at once, and more than there is room for fail.
    static struct event some[5];
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 4; i++) {
            CHECK(vsync_event(&some[i], 0) == 0);
            call_close(some[i].reader, 0, 0, 0), call_close(some[i].writer, 0, 0, 0);
        }
        CHECK(vsync_event(&some[4], 0) == 0 && is_signalled(&some[4], 1000 * MILLISECOND));
        call_close(some[4].reader, 0, 0, 0), call_close(some[4].writer, 0, 0, 0);
    }
    for (int i = 0; i < 4; i++) CHECK(vsync_event(&some[i], 0) == 0);
    CHECK(vsync_event(&some[4], 0) != 0 && vsync_event(NOWHERE, 0) != 0 && wireless_event(NOWHERE) != 0);
    for (int i = 0; i < 4; i++) call_close(some[i].reader, 0, 0, 0), call_close(some[i].writer, 0, 0, 0);

    // Sixty pictures a second, so half a second has 30. Emulators are slow.
    CHECK(vsync_event(&picture, 0) == 0);
    u64 start = ticks();
    for (int i = 0; i < 30; i++) { CHECK(is_signalled(&picture, 1000 * MILLISECOND)); call_reset_signal(picture.reader, 0, 0, 0); }
    u64 took = (ticks() - start) / TICKS_PER_MILLISECOND;
    CHECK(took >= 400 && took < 2000);
    return 1;
}

static int newer(void) { return own_client() && clocks() && fonts() && sensors() && absent(); }
