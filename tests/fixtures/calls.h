// System calls and host functions for the fixtures that test the host. Freestanding.
#pragma once

typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;
typedef unsigned long u64;
typedef long s64;

#define EXPORT __attribute__((visibility("default")))
#define HIDDEN __attribute__((visibility("hidden")))
#define NOINLINE __attribute__((noinline))

// Makes system call `number` with x0 to x5 from `r`, and stores them back.
#define SVC(number, r)                                                                             \
    do {                                                                                           \
        register u64 x0 __asm__("x0") = (r)[0];                                                    \
        register u64 x1 __asm__("x1") = (r)[1];                                                    \
        register u64 x2 __asm__("x2") = (r)[2];                                                    \
        register u64 x3 __asm__("x3") = (r)[3];                                                    \
        register u64 x4 __asm__("x4") = (r)[4];                                                    \
        register u64 x5 __asm__("x5") = (r)[5];                                                    \
        __asm__ volatile("svc %6"                                                                  \
                         : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5)              \
                         : "i"(number) : "memory");                                                \
        (r)[0] = x0, (r)[1] = x1, (r)[2] = x2, (r)[3] = x3, (r)[4] = x4, (r)[5] = x5;              \
    } while (0)

enum {
    INVALID_SIZE = 0xca01,
    INVALID_ADDRESS = 0xcc01,
    INVALID_CURRENT_MEMORY = 0xd401,
    INVALID_NEW_PERMISSION = 0xd801,
    INVALID_MEMORY_REGION = 0xdc01,
    INVALID_PRIORITY = 0xe001,
    INVALID_CORE = 0xe201,
    INVALID_HANDLE = 0xe401,
    INVALID_POINTER = 0xe601,
    INVALID_COMBINATION = 0xe801,
    TIMED_OUT = 0xea01,
    CANCELLED = 0xec01,
    OUT_OF_RANGE = 0xee01,
    INVALID_ENUM = 0xf001,
    NOT_HANDLED = 0xf801,
    INVALID_STATE = 0xfa01,
    LIMIT_REACHED = 0x10801,
};

#define CURRENT_THREAD 0xffff8000u
#define CURRENT_PROCESS 0xffff8001u
#define MILLISECOND 1000000l

// A call whose only result is its result code.
#define CALL(name, number)                                                                         \
    static inline u32 name(u64 a, u64 b, u64 c, u64 d) {                                           \
        u64 r[6] = {a, b, c, d};                                                                   \
        SVC(number, r);                                                                            \
        return (u32)r[0];                                                                          \
    }

CALL(call_set_permission, 0x02)
CALL(call_set_attribute, 0x03)
CALL(call_map_memory, 0x04)
CALL(call_unmap_memory, 0x05)
CALL(call_exit_process, 0x07)
CALL(call_start_thread, 0x09)
CALL(call_exit_thread, 0x0a)
CALL(call_sleep, 0x0b)
CALL(call_set_priority, 0x0d)
CALL(call_set_core_mask, 0x0f)
CALL(call_processor, 0x10)
CALL(call_signal_event, 0x11)
CALL(call_clear_event, 0x12)
CALL(call_close, 0x16)
CALL(call_reset_signal, 0x17)
CALL(call_cancel, 0x19)
CALL(call_lock, 0x1a)
CALL(call_unlock, 0x1b)
CALL(call_wait_key, 0x1c)
CALL(call_signal_key, 0x1d)
CALL(call_break, 0x26)
CALL(call_print, 0x27)
CALL(call_map_physical, 0x2c)
CALL(call_unmap_physical, 0x2d)
CALL(call_wait_address, 0x34)
CALL(call_signal_address, 0x35)

static inline u32 call_set_heap(u64 size, u64 *address) {
    u64 r[6] = {0, size};
    SVC(0x01, r);
    if ((u32)r[0] == 0) *address = r[1];
    return (u32)r[0];
}

struct memory_info {
    u64 address, size;
    u32 type, attribute, permission, ipc, device, padding;
};

static inline u32 call_query(struct memory_info *out, u64 address) {
    u64 r[6] = {(u64)out, 0, address};
    SVC(0x06, r);
    return (u32)r[0];
}

static inline u32 call_create_thread(u32 *handle, void (*entry)(void *), void *argument, void *stack_top, s32 priority, s32 core) {
    u64 r[6] = {0, (u64)entry, (u64)argument, (u64)stack_top, (u32)priority, (u32)core};
    SVC(0x08, r);
    *handle = (u32)r[1];
    return (u32)r[0];
}

static inline u32 call_wait(u32 *index, const u32 *handles, u32 count, s64 timeout) {
    u64 r[6] = {0, (u64)handles, count, (u64)timeout};
    SVC(0x18, r);
    *index = (u32)r[1];
    return (u32)r[0];
}

static inline u32 call_create_event(u32 *writer, u32 *reader) {
    u64 r[6] = {0};
    SVC(0x45, r);
    *writer = (u32)r[1];
    *reader = (u32)r[2];
    return (u32)r[0];
}

static inline u32 call_get_priority(s32 *priority, u32 thread) {
    u64 r[6] = {0, thread};
    SVC(0x0c, r);
    *priority = (s32)r[1];
    return (u32)r[0];
}

static inline u32 call_get_core_mask(s32 *core, u64 *mask, u32 thread) {
    u64 r[6] = {0, 0, thread};
    SVC(0x0e, r);
    *core = (s32)r[1];
    *mask = r[2];
    return (u32)r[0];
}

static inline u32 call_thread_id(u64 *id, u32 thread) {
    u64 r[6] = {0, thread};
    SVC(0x25, r);
    *id = r[1];
    return (u32)r[0];
}

static inline u32 call_info(u64 *value, u32 type, u32 handle, u64 detail) {
    u64 r[6] = {0, type, handle, detail};
    SVC(0x29, r);
    *value = r[1];
    return (u32)r[0];
}

static inline u64 ticks(void) {
    u64 r[6] = {0};
    SVC(0x1e, r);
    return r[0];
}

// The same without a system call, as the SDK does it.
static inline u64 read_clock(void) { u64 t; __asm__ volatile("mrs %0, cntpct_el0" : "=r"(t)); return t; }

// The counter runs at 19.2 MHz.
#define TICKS_PER_MILLISECOND 19200ul

static inline u32 load(u32 *at) { return __atomic_load_n(at, __ATOMIC_ACQUIRE); }
static inline void store(u32 *at, u32 value) { __atomic_store_n(at, value, __ATOMIC_RELEASE); }

// Exclusive instructions, as in programs built for the Switch, not a call into a runtime library.
static inline u32 swap_if(u32 *at, u32 expected, u32 value) {
    u32 seen, failed;
    __asm__ volatile("1: ldaxr %w0, [%2]\n cmp %w0, %w3\n b.ne 2f\n stlxr %w1, %w4, [%2]\n cbnz %w1, 1b\n2:\n"
                     : "=&r"(seen), "=&r"(failed) : "r"(at), "r"(expected), "r"(value) : "cc", "memory");
    return seen;
}

static inline u32 add_to(u32 *at, u32 amount) {
    u32 before, after, failed;
    __asm__ volatile("1: ldaxr %w0, [%3]\n add %w1, %w0, %w4\n stlxr %w2, %w1, [%3]\n cbnz %w2, 1b\n"
                     : "=&r"(before), "=&r"(after), "=&r"(failed) : "r"(at), "r"(amount) : "memory");
    return before;
}

// Host functions. They follow the usual calling convention.
u64 bogo_host_add(u64 a, u64 b);
u64 bogo_host_call(u64 (*callback)(u64), u64 value);
u64 bogo_host_argument(void);
u64 bogo_host_print(const char *text, u64 size);
u64 bogo_host_time(void);
u64 bogo_host_spoil(u64 what);
u64 bogo_host_watch(u64 op, u64 a, u64 b, u64 c);
s64 bogo_file_open(const char *name, u64 size, u64 writable);
s64 bogo_file_size(s64 file);
s64 bogo_file_read(s64 file, u64 offset, void *to, u64 size);
s64 bogo_file_write(s64 file, u64 offset, const void *from, u64 size);
s64 bogo_file_close(s64 file);

// The compiler may turn loops and assignments into calls to these.
#ifdef MEMORY_FUNCTIONS
HIDDEN __attribute__((no_builtin)) void *memset(void *to, int value, u64 size) {
    for (u64 i = 0; i < size; i++) ((volatile u8 *)to)[i] = (u8)value;
    return to;
}
HIDDEN __attribute__((no_builtin)) void *memcpy(void *to, const void *from, u64 size) {
    for (u64 i = 0; i < size; i++) ((volatile u8 *)to)[i] = ((const u8 *)from)[i];
    return to;
}
#endif

// Stops a test at the first thing that is wrong. The line number says where.
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) return report(__LINE__, #condition, sizeof #condition - 1);              \
    } while (0)

__attribute__((unused)) static NOINLINE int report(u32 line, const char *text, u64 size) {
    char out[160];
    u32 n = 0, digits = 1;
    for (const char *p = "failed at line "; *p; p++) out[n++] = *p;
    while (line / digits >= 10) digits *= 10;
    for (; digits; digits /= 10) out[n++] = (char)('0' + line / digits % 10);
    out[n++] = ':', out[n++] = ' ';
    for (u64 i = 0; i < size && n < sizeof out - 1; i++) out[n++] = text[i];
    out[n++] = '\n';
    call_print((u64)out, n, 0, 0);
    return 0;
}
