// Shared memory of a service: that of the controllers, which every console has.
#pragma once

CALL(call_map_shared, 0x13)
CALL(call_unmap_shared, 0x14)
CALL(call_send, 0x21)

static inline u32 call_connect(u32 *session, const char *port) {
    u64 r[6] = {0, (u64)port};
    SVC(0x1f, r);
    *session = (u32)r[1];
    return (u32)r[0];
}

// The handle that a service answers `command` with, or 0.
static u32 ask_for_handle(u32 session, u32 command, u64 argument) {
    u32 *message;
    __asm__ volatile("mrs %0, tpidrro_el0" : "=r"(message));
    for (int i = 0; i < 64; i++) message[i] = 0;
    // The arguments start at a multiple of 16.
    message[0] = 4, message[1] = 12;
    message[4] = 0x49434653, message[6] = command;
    message[8] = (u32)argument, message[9] = (u32)(argument >> 32);
    if (call_send(session, 0, 0, 0) != 0 || message[4] != 0x4f434653 || message[6] != 0) return 0;
    // One handle, copied or moved, and no process number.
    return message[1] >> 31 && (message[2] == 1 << 1 || message[2] == 1 << 5) ? message[3] : 0;
}

static u32 shared_handle(void) {
    static const char port[12] = "sm:";
    u32 names, input = 0, memory = 0, out = 0;
    if (call_connect(&names, port) != 0) return 0;
    input = ask_for_handle(names, 1, 0x646968);
    if (input != 0) memory = ask_for_handle(input, 0, 0);
    if (memory != 0) out = ask_for_handle(memory, 0, 0);
    if (memory != 0) call_close(memory, 0, 0, 0);
    if (input != 0) call_close(input, 0, 0, 0);
    call_close(names, 0, 0, 0);
    return out;
}

// Whether it can be mapped there, read, and taken away again.
static int maps_shared(u32 handle, u64 at, u64 size) {
    struct memory_info m;
    if (call_map_shared(handle, at, size, 1) != 0) return 0;
    if (call_query(&m, at) != 0 || m.address != at || m.size != size || m.type != 6) return 0;
    (void)*(volatile u8 *)at, (void)*(volatile u8 *)(at + size - 1);
    return call_unmap_shared(handle, at, size, 0) == 0 && call_query(&m, at) == 0 && m.type == 0;
}
