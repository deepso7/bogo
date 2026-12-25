// A save as big as those of large games: one file of 10 MB, eight people with three files each, and, if
// it is to be full, 72 MB more. Every word tells which commit, file and place it is of.
#pragma once
#include "sdk_names.h"

#define PIECE 0x100000ul
#define BIG_FILES 27
static u64 piece[PIECE / 8];

static void say(const char *what, u64 n) {
    static char line[80];
    char *to = line;
    while (*what) *to++ = *what++;
    *to++ = ' ', number(to, n), to[8] = '\n';
    call_print((u64)line, (u64)(to + 9 - line), 0, 0);
}

static u64 micros(u64 since) { return (ticks() - since) * 10 / 192; }

// The name of file `i` in `folder`, or of the folder it is in.
static const char *big_name(const char *folder, u32 i, int only_folder) {
    static char name[64];
    static const char *const kinds[] = {"/person", "/mail", "/pictures"}, *const others[] = {"/world", "/head", "/album"};
    char *to = name;
    const char *part = i < 24 ? kinds[i % 3] : others[i - 24];
    while (*folder) *to++ = *folder++;
    if (i < 24) *to++ = '/', *to++ = 'p', *to++ = (char)('0' + i / 3);
    if (only_folder) { *to = 0; return name; }
    while ((*to++ = *part++)) {}
    return name;
}

static u64 big_size(u32 i, int full) {
    static const u32 sizes[] = {500, 300, 600};
    return i < 24 ? sizes[i % 3] * 1024ul : i == 24 ? 10 * PIECE : i == 25 ? 1024 : full ? 72 * PIECE : 0;
}

static u64 big_word(u64 n, u32 file, u64 at) { return n * 1000000007 + file * 998244353ul + at; }

static u32 write_big_file(const char *name, u64 n, u32 i, u64 size) {
    u64 file;
    u32 flush = 1, result = create_file(name, 0);
    if (result && result != EXISTS) return result;
    if ((result = open_file(&file, name, WRITE | APPEND))) return result;
    for (u64 at = 0; at < size && !result; at += PIECE) {
        u64 now = size - at < PIECE ? size - at : PIECE;
        for (u64 w = 0; w < now / 8; w++) piece[w] = big_word(n, i, at + w);
        result = write_file(file, (s64)at, piece, now, &flush);
    }
    close_file(file);
    return result;
}

static int is_big_file(const char *name, u64 n, u32 i, u64 size) {
    u64 file;
    s64 length;
    CHECK(open_file(&file, name, READ) == 0 && file_size(&length, file) == 0 && (u64)length == size);
    for (u64 at = 0; at < size; at += PIECE) {
        u64 now = size - at < PIECE ? size - at : PIECE;
        CHECK(read_whole(file, (s64)at, piece, now) == 0);
        for (u64 w = 0; w < now / 8; w++) CHECK(piece[w] == big_word(n, i, at + w));
    }
    close_file(file);
    return 1;
}

static u32 write_big(const char *folder, u64 n, int full) {
    create_folder(folder);
    for (u32 i = 0; i < BIG_FILES; i++) {
        if (i < 24 && i % 3 == 0) create_folder(big_name(folder, i, 1));
        u32 result = write_big_file(big_name(folder, i, 0), n, i, big_size(i, full));
        if (result) return result;
    }
    return 0;
}

static int is_big(const char *folder, u64 n, int full) {
    for (u32 i = 0; i < BIG_FILES; i++) CHECK(is_big_file(big_name(folder, i, 0), n, i, big_size(i, full)));
    return 1;
}

static const char *const BIG[] = {"device"};

// Which commit the save is of. 0 if there is none.
static u64 big_number(const char *head) {
    u64 file, first;
    if (open_file(&file, head, READ)) return 0;
    if (read_whole(file, 0, &first, 8)) first = 0;
    close_file(file);
    return (first - big_word(0, 25, 0)) / 1000000007;
}

// The save before stays beside the new one, as a backup in a folder that gets a new name each time.
// Between two saves the program looks at files, and gives up something it wrote. It goes on from what is there.
static int save_big_until_killed(void) {
    u32 kind;
    CHECK(mount_device_save("device") == 0);
    u64 first = big_number("device:/now/head");
    unmount("device");
    for (u64 n = first + 1; n < 10000; n++) {
        CHECK(mount_device_save("device") == 0);
        if (n > 1) CHECK((n == 2 || delete_all("device:/last") == 0) && rename_file("device:/now", "device:/last") == 0);
        CHECK(write_big("device:/now", n, 0) == 0 && commit_many(BIG, 1) == 0);
        unmount("device");
        say("stored", n);
        CHECK(mount_device_save("device") == 0 && write_big_file("device:/now/head", 0, 0, 1024) == 0 && delete_all("device:/now/p3") == 0);
        unmount("device");
        for (int i = 0; i < 5; i++) {
            CHECK(mount_device_save("device") == 0 && entry_type(&kind, "device:/now/p3") == 0 && is_big_file("device:/now/head", n, 25, 1024));
            unmount("device");
        }
    }
    return 1;
}

static int check_big_save(void) {
    u32 kind;
    CHECK(mount_device_save("device") == 0);
    u64 n = big_number("device:/now/head");
    CHECK(n > 0 && is_big("device:/now", n, 0));
    CHECK(n == 1 ? entry_type(&kind, "device:/last") == NOT_FOUND : is_big("device:/last", n - 1, 0));
    say("found", n);
    return 1;
}

// How long the program waits for each thing, in microseconds.
static int time_big_save(int full) {
    u64 start, size = 0;
    s64 room, journal;
    for (u32 i = 0; i < BIG_FILES; i++) size += big_size(i, full);
    CHECK(device_save_size(&room, &journal) == 0 && (u64)room > size);
    say("bytes in the save", size);
    CHECK(mount_device_save("device") == 0);
    for (u64 n = 1; n <= 3; n++) {
        start = ticks();
        CHECK(write_big("device:/now", n, full) == 0);
        say("us to write", micros(start)), start = ticks();
        CHECK(commit_many(BIG, 1) == 0);
        say("us to commit", micros(start));
        unmount("device"), start = ticks();
        CHECK(mount_device_save("device") == 0);
        say("us to mount right after", micros(start));
        // The disk has it by now.
        call_sleep(3000 * MILLISECOND, 0, 0, 0);
        u64 longest = 0;
        for (int i = 0; i < 20; i++) {
            unmount("device"), start = ticks();
            CHECK(mount_device_save("device") == 0);
            if (micros(start) > longest) longest = micros(start);
        }
        say("us to mount, the longest of 20", longest);
        CHECK(is_big("device:/now", n, full) && create_file("device:/given_up", 0) == 0);
        unmount("device"), start = ticks();
        CHECK(mount_device_save("device") == 0);
        say("us to mount after something was given up", micros(start));
        CHECK(is_big("device:/now", n, full));
    }
    CHECK(clean_folder("device:/") == 0 && commit_many(BIG, 1) == 0);
    call_print((u64)"timed well\n", 11, 0, 0);
    return 1;
}

// For a disk of a few MB: a save that grows until there is no room for it.
static int is_growing(u64 n) {
    char name[] = "device:/grown/00000000";
    s64 count;
    u64 folder;
    CHECK(is_big_file("device:/head", n, 25, 1024));
    CHECK(open_folder(&folder, "device:/grown", FILES) == 0 && count_folder(&count, folder) == 0 && (u64)count == n);
    close_folder(folder);
    for (u64 i = 1; i <= n; i++) { number(name + 14, i); CHECK(is_big_file(name, i, 0, PIECE / 2)); }
    return 1;
}

static int fill(void) {
    char name[] = "device:/grown/00000000";
    CHECK(mount_device_save("device") == 0 && create_folder("device:/grown") == 0);
    for (u64 n = 1; n < 10000; n++) {
        number(name + 14, n);
        u32 wrote = write_big_file(name, n, 0, PIECE / 2);
        if (!wrote) wrote = write_big_file("device:/head", n, 25, 1024);
        u32 stored = commit_many(BIG, 1);
        if (!wrote && !stored) { say("stored", n); continue; }
        // The program hears of it, and the last save is still there, at once and at each mount.
        CHECK((wrote == 0 || wrote == NO_SPACE) && stored == NO_SPACE && n > 1);
        say(wrote ? "no room to write" : "no room to commit", n);
        for (int i = 0; i < 3; i++) {
            unmount("device");
            CHECK(mount_device_save("device") == 0 && is_growing(n - 1));
        }
        call_print((u64)"filled well\n", 12, 0, 0);
        return 1;
    }
    return 0;
}

// The next start, on the disk that is still full. Then there is room again.
static int check_filled(void) {
    CHECK(mount_device_save("device") == 0);
    u64 n = big_number("device:/head");
    CHECK(n > 0 && is_growing(n) && delete_all("device:/grown") == 0 && write_big_file("device:/head", n + 1, 25, 1024) == 0 && commit_many(BIG, 1) == 0);
    unmount("device");
    CHECK(mount_device_save("device") == 0 && is_big_file("device:/head", n + 1, 25, 1024));
    say("found", n);
    return 1;
}

// Commits when nothing has changed, with room for more and more open files until one works. Each fails at another
// step, and the next mount must give the last commit.
static int commit_without_files(void) {
    static u64 files[1024];
    char name[] = "device:/x/y/0";
    u64 failed = 0;
    CHECK(rom_cache_size(files) == 0 && mount_rom("rom", piece, sizeof piece) == 0);
    CHECK(mount_device_save("device") == 0 && create_folder("device:/x") == 0 && create_folder("device:/x/y") == 0);
    for (u32 i = 0; i < 4; i++) { name[12] = (char)('0' + i); CHECK(write_big_file(name, 1, i, 1024) == 0); }
    CHECK(write_big_file("device:/head", 1, 25, 1024) == 0 && commit_many(BIG, 1) == 0);
    for (u32 room = 0;; room++) {
        u32 open = 0, stored;
        while (open < 1024 && open_file(&files[open], "rom:/folder/hello.txt", READ) == 0) open++;
        CHECK(open > room);
        for (u32 i = 0; i < room; i++) close_file(files[--open]);
        stored = commit_many(BIG, 1);
        while (open > 0) close_file(files[--open]);
        CHECK(stored == 0 || stored == NO_SPACE);
        for (int i = 0; i < 3; i++) {
            unmount("device");
            CHECK(mount_device_save("device") == 0);
            for (u32 f = 0; f < 4; f++) { name[12] = (char)('0' + f); CHECK(is_big_file(name, 1, f, 1024)); }
            CHECK(is_big_file("device:/head", 1, 25, 1024));
        }
        if (stored == 0) break;
        failed++;
    }
    say("commits that failed", failed);
    call_print((u64)"failed well\n", 12, 0, 0);
    return 1;
}
