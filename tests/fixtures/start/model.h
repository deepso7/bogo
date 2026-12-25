// Random work on a save, next to a model of what a Switch would hold: at every mount the last commit and
// nothing else, whatever was written, renamed, removed or left open before.
#pragma once
#include "sdk_names.h"

struct content { u8 kind, size, bytes[14]; };   // Kind 0 is nothing, 1 a file and 2 a folder.
static const char *const PLACES[8] = {"/a", "/b", "/x", "/y", "/x/a", "/x/b", "/y/a", "/y/b"};
static struct content objects[60000], committed[8];
static u32 object_count, working[8];   // An open file stays with its object, wherever that goes.
static struct { u64 handle; u32 object; } kept[4];

static u64 dice = 88172645463325252ul;
static u32 roll(u32 sides) {
    dice ^= dice << 13, dice ^= dice >> 7, dice ^= dice << 17;
    return (u32)(dice >> 20) % sides;
}

static u32 new_object(struct content c) { objects[object_count] = c; return object_count++; }
static struct content *at_place(u32 i) { return &objects[working[i]]; }
static int parent_is_there(u32 i) { return i < 4 || at_place(2 + (i - 4) / 2)->kind == 2; }
static void put_nothing(u32 i) { working[i] = 0; }

static const char *path_of(const char *mount, u32 place) {
    static char paths[2][32];
    static u32 turn;
    char *out = paths[turn ^= 1], *to = out;
    while (*mount) *to++ = *mount++;
    *to++ = ':';
    for (const char *from = PLACES[place]; (*to++ = *from++);) {}
    return out;
}

static int same_file(u64 file, const struct content *c) {
    s64 length;
    char bytes[16];
    CHECK(file_size(&length, file) == 0 && length == c->size);
    CHECK(length == 0 || (read_whole(file, 0, bytes, (u64)length) == 0 && equal(bytes, (const char *)c->bytes, (u64)length)));
    return 1;
}

static int same_save(const char *mount) {
    for (u32 i = 0; i < 8; i++) {
        const struct content *c = at_place(i);
        u32 kind = 9, result = entry_type(&kind, path_of(mount, i));
        u64 file;
        CHECK(c->kind == 0 ? result == NOT_FOUND : result == 0 && kind == (c->kind == 1));
        if (c->kind != 1) continue;
        CHECK(open_file(&file, path_of(mount, i), READ) == 0);
        int same = same_file(file, c);
        close_file(file);
        CHECK(same);
    }
    return 1;
}

static int one_step(const char *const *names, u8 *mounted) {
    u32 which = roll(2), i = roll(8), k = roll(4), flush = 1, option = 0, result;
    if (!mounted[which] && mounted[!which] && roll(2)) which = !which;
    const char *name = names[which];
    struct content *c = at_place(i);
    int is_folder = i == 2 || i == 3, was_open = kept[k].handle != 0;
    u32 what = roll(16);
    if (what == 0 || (!mounted[which] && what < 12)) {
        if (mounted[which]) return 1;
        CHECK(mount_device_save(name) == 0);
        if (!mounted[!which]) for (u32 n = 0; n < 8; n++) working[n] = committed[n].kind ? new_object(committed[n]) : 0;
        mounted[which] = 1;
    } else if (what == 1) {
        unmount(name), mounted[which] = 0;
    } else if (what == 2 || what == 3) {
        result = is_folder ? create_folder(path_of(name, i)) : create_file(path_of(name, i), k);
        CHECK(result == (c->kind ? EXISTS : !parent_is_there(i) ? NOT_FOUND : 0));
        if (result == 0) working[i] = new_object((struct content){.kind = is_folder ? 2 : 1, .size = (u8)(is_folder ? 0 : k)});
    } else if (what == 4 && !is_folder) {
        CHECK(delete_file(path_of(name, i)) == (c->kind ? 0 : NOT_FOUND));
        put_nothing(i);
    } else if (what == 5 && is_folder) {
        int all = (int)roll(2);
        CHECK((all ? delete_all : clean_folder)(path_of(name, i)) == (c->kind ? 0 : NOT_FOUND));
        put_nothing(i * 2), put_nothing(i * 2 + 1);
        if (all) put_nothing(i);
    } else if (what == 6) {
        u32 to = is_folder ? 5 - i : roll(8);
        if (!is_folder && (to == 2 || to == 3)) return 1;
        result = rename_file(path_of(name, i), path_of(name, to));
        CHECK(result == (!c->kind || !parent_is_there(to) ? NOT_FOUND : at_place(to)->kind ? EXISTS : 0));
        if (result) return 1;
        working[to] = working[i], put_nothing(i);
        if (is_folder) for (u32 n = 0; n < 2; n++) working[to * 2 + n] = working[i * 2 + n], put_nothing(i * 2 + n);
    } else if (what == 7 && !is_folder && !was_open) {
        CHECK(open_file(&kept[k].handle, path_of(name, i), READ | WRITE | APPEND) == (c->kind ? 0 : NOT_FOUND));
        if (c->kind) kept[k].object = working[i]; else kept[k].handle = 0;
    } else if (what <= 9) {
        for (int n = 0; n < 8; n++) CHECK(is_folder || !mounted[which] || same_save(name));
    } else if (what <= 11) {
        if (what == 10) CHECK(commit(name) == 0);
        if (what == 11) CHECK((roll(2) ? commit_many(&names[which], 1) : commit_with(name, &option)) == 0);
        for (u32 n = 0; n < 8; n++) committed[n] = *at_place(n);
    } else if (was_open) {
        // The program has the file open, but not always the save.
        struct content *o = &objects[kept[k].object];
        CHECK(same_file(kept[k].handle, o));
        if (what == 12) {
            char bytes[4];
            u32 from = roll((u32)o->size + 1);
            for (u32 n = 0; n < 4; n++) bytes[n] = (char)roll(256);
            if (from > 10) return 1;
            CHECK(write_file(kept[k].handle, from, bytes, 4, &flush) == 0);
            for (u32 n = 0; n < 4; n++) o->bytes[from + n] = (u8)bytes[n];
            if (o->size < from + 4) o->size = (u8)(from + 4);
        } else if (what == 13) {
            u32 size = roll(14);
            CHECK(set_file_size(kept[k].handle, size) == 0);
            for (u32 n = o->size; n < size; n++) o->bytes[n] = 0;
            o->size = (u8)size;
        } else close_file(kept[k].handle), kept[k].handle = 0;
    }
    return !mounted[which] || same_save(name);
}

// Each way to change a save, as the only one since a commit. Without another commit the next mount undoes it.
static int one_change(u32 what) {
    u64 file;
    u32 flush = 1, kind;
    s64 size;
    char bytes[4];
    unmount("device");
    CHECK(mount_device_save("device") == 0);
    // The last two write to a file that was open before the commit.
    int before = what >= 8;
    if (what >= 6) CHECK(open_file(&file, "device:/a", READ | WRITE | APPEND) == 0);
    if (before) CHECK(commit("device") == 0);
    CHECK(what != 0 || create_file("device:/b", 1) == 0);
    CHECK(what != 1 || create_folder("device:/y") == 0);
    CHECK(what != 2 || delete_file("device:/a") == 0);
    CHECK(what != 3 || delete_all("device:/x") == 0);
    CHECK(what != 4 || clean_folder("device:/x") == 0);
    CHECK(what != 5 || rename_file("device:/a", "device:/b") == 0);
    CHECK((what != 6 && what != 8) || write_file(file, 0, "wxyz", 4, &flush) == 0);
    CHECK((what != 7 && what != 9) || set_file_size(file, 2) == 0);
    if (what >= 6) close_file(file);
    for (int i = 0; i < 2; i++) {
        unmount("device");
        CHECK(mount_device_save("device") == 0 && open_file(&file, "device:/a", READ) == 0 && file_size(&size, file) == 0 && size == 3);
        CHECK(read_whole(file, 0, bytes, 3) == 0 && equal(bytes, "abc", 3));
        close_file(file);
        CHECK(entry_type(&kind, "device:/x/a") == 0 && entry_type(&kind, "device:/b") == NOT_FOUND && entry_type(&kind, "device:/y") == NOT_FOUND);
    }
    return 1;
}
static int each_change(void) {
    u64 file;
    u32 flush = 1;
    // Which another check mounted. Only the last unmount gives anything up.
    unmount("save");
    CHECK(mount_device_save("device") == 0 && clean_folder("device:/") == 0 && create_folder("device:/x") == 0);
    CHECK(create_file("device:/x/a", 1) == 0 && create_file("device:/a", 3) == 0 && open_file(&file, "device:/a", WRITE) == 0);
    CHECK(write_file(file, 0, "abc", 3, &flush) == 0);
    close_file(file);
    CHECK(commit("device") == 0);
    for (u32 what = 0; what < 10; what++) CHECK(one_change(what));
    unmount("device");
    return 1;
}

static int random_work(u32 steps) {
    static const char *const names[] = {"device", "other"};
    u8 mounted[2] = {0, 0};
    struct user user;
    unmount("save");
    // What the other checks left.
    CHECK(mount_device_save("device") == 0 && clean_folder("device:/") == 0 && commit("device") == 0);
    unmount("device");
    new_object((struct content){0});
    for (u32 n = 0; n < steps && object_count < 59000; n++) {
        if (one_step(names, mounted)) continue;
        char line[] = "random work failed at step 00000000\n";
        number(line + 27, n), call_print((u64)line, sizeof line - 1, 0, 0);
        return 0;
    }
    for (int i = 0; i < 4; i++) if (kept[i].handle) close_file(kept[i].handle);
    unmount("device"), unmount("other");
    CHECK(last_user(&user) == 0 && mount_save("save", &user) == 0 && clean_folder("save:/") == 0 && commit("save") == 0);
    return 1;
}
