// Runs a rewritten Linux program, start to end, with the kernel answering its system calls.
//
//   runner IMAGE ARGUMENTS...        IMAGE as `survey linux` writes it
//
// Freestanding, so that nothing but the guest and this file uses the thread pointer. The guest gets
// no vDSO and no signal handlers: the kernel would enter them past the gate.
#include <stddef.h>
#include <stdint.h>

typedef uint64_t u64;
typedef uint8_t u8;

struct block { u64 magic, tpidrro, tpidr, x18, dispatch, user, host_sp, pad, scratch[8], rest[16]; };
struct context { u64 x[31], sp, pc, nzcv, fpcr, fpsr, q[64]; };
struct header { u64 bytes, code_off, code, enter, slot; };

extern long syscall6(long n, ...);

void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { u8 *a = d; while (n--) *a++ = (u8)c; return d; }

static void die(const char *why) {
    size_t n = 0;
    while (why[n]) n++;
    syscall6(64, 2, why, n, 0, 0, 0);
    syscall6(94, 125, 0, 0, 0, 0, 0);
}

static u8 *map(u64 size) {
    long r = syscall6(222, 0, size, 7, 0x22, -1, 0);
    if (r < 0 && r > -4096) die("runner: no memory\n");
    return (u8 *)r;
}

static void fill(int fd, u8 *to, u64 size) {
    for (u64 at = 0; at < size;) {
        long n = syscall6(63, fd, to + at, size - at, 0, 0, 0);
        if (n <= 0) die("runner: the image is too short\n");
        at += n;
    }
}

static void sync_code(u8 *at, u64 size) {
    for (u64 k = 0; k < size; k += 16) __asm__("dc cvau, %0" : : "r"(at + k));
    __asm__("dsb ish");
    for (u64 k = 0; k < size; k += 16) __asm__("ic ivau, %0" : : "r"(at + k));
    __asm__("dsb ish\n isb");
}

typedef u64 enter_fn(struct block *, struct context *);
static enter_fn *enter;
static u64 slot;

struct thread {
    struct block block;
    struct context guest;
    u64 area[8];                    // what the real tpidr_el0 points to
    u8 stack[1 << 16];
} __attribute__((aligned(16)));

static void dispatch(struct context *c, uint32_t code, u64 user);

static void prepare(struct thread *t) {
    t->block.magic = 0x647268746F676F62ul;
    t->block.dispatch = (u64)dispatch;
    t->block.host_sp = (u64)t->stack + sizeof t->stack;
    t->area[slot / 8] = (u64)&t->block;
}

static void run(struct thread *t) {
    enter(&t->block, &t->guest);
    die("runner: the program returned\n");
}

// clone(flags, stack, parent_tid, tls, child_tid), then `run(t)` on the new stack.
extern long start_thread(u64 flags, void *stack, u64 parent_tid, void *tls, u64 child_tid, struct thread *t, void (*run)(struct thread *));
__asm__("start_thread:\n mov x8, #220\n svc #0\n cbnz x0, 1f\n mov x0, x5\n blr x6\n1: ret");

static long clone(const struct context *c) {
    enum { VM = 0x100, SETTLS = 0x80000 };
    const u64 *x = c->x;
    if (!(x[0] & VM) || !(x[0] & SETTLS)) die("runner: this program starts another process\n");
    struct thread *t = (struct thread *)map(sizeof *t);
    prepare(t);
    t->guest = *c;
    t->guest.x[0] = 0;
    t->guest.sp = x[1];
    t->block.tpidr = x[3];
    // The guest expects to find its own x18 and no other register changed.
    t->block.x18 = x[18];
    return start_thread(x[0], t->stack + sizeof t->stack - 1024, x[2], t->area, x[4], t, run);
}

enum { RT_SIGACTION = 134, CLONE = 220, CLONE3 = 435, RSEQ = 293, SET_ROBUST_LIST = 99, ENOSYS = 38 };

static void dispatch(struct context *c, uint32_t code, u64 user) {
    (void)user;
    u64 *x = c->x;
    if (code >> 24 == 2) {
        u64 now;
        __asm__("mrs %0, cntvct_el0" : "=r"(now));
        if ((code & 31) != 31) x[code & 31] = now;
        return;
    }
    if (code) die("runner: not a Linux system call\n");
    if (x[8] == RT_SIGACTION) x[0] = 0;
    else if (x[8] == CLONE3 || x[8] == RSEQ || x[8] == SET_ROBUST_LIST) x[0] = -(u64)ENOSYS;
    else if (x[8] == CLONE) x[0] = clone(c);
    else x[0] = syscall6(x[8], x[0], x[1], x[2], x[3], x[4], x[5]);
}

static struct thread first;

// The program's own arguments, and an auxiliary vector that describes it instead of this runner.
static u64 *make_stack(u64 *sp, const u8 *base) {
    enum { PHDR = 3, PHNUM = 5, BASE = 7, ENTRY = 9, EXECFN = 31, VDSO = 33 };
    u64 argc = sp[0] - 1, n = 0;
    u64 *old = sp + 2, *top = (u64 *)(map(64 << 20) + (64 << 20)) - 4096, *to = top;
    to[n++] = argc;
    for (int zeros = 0; zeros < 2; old++) { to[n++] = *old; zeros += *old == 0; }
    for (; old[0]; old += 2) {
        u64 v = old[1];
        if (old[0] == VDSO) continue;
        if (old[0] == PHDR) v = (u64)base + *(const u64 *)(base + 32);
        if (old[0] == PHNUM) v = *(const uint16_t *)(base + 56);
        if (old[0] == ENTRY) v = (u64)base + *(const u64 *)(base + 24);
        if (old[0] == EXECFN) v = to[1];
        if (old[0] == BASE) v = 0;
        to[n++] = old[0];
        to[n++] = v;
    }
    to[n++] = 0;
    to[n++] = 0;
    if (n > 4000) die("runner: too many arguments\n");
    return top;
}

void start(u64 *sp) {
    if (sp[0] < 2) die("usage: runner IMAGE ARGUMENTS...\n");
    struct header h;
    int fd = syscall6(56, -100, sp[2], 0, 0, 0, 0);
    if (fd < 0) die("runner: can't open the image\n");
    fill(fd, (u8 *)&h, sizeof h);
    u8 *base = map(h.code_off + h.code), *gate = map(h.enter);
    fill(fd, base, h.bytes);
    fill(fd, base + h.code_off, h.code);
    fill(fd, gate, h.enter);
    syscall6(57, fd, 0, 0, 0, 0, 0);
    sync_code(base, h.code_off + h.code);
    sync_code(gate, h.enter);
    enter = (enter_fn *)gate;
    slot = h.slot;
    prepare(&first);
    first.guest.sp = (u64)make_stack(sp, base);
    first.guest.pc = (u64)base + *(u64 *)(base + 24);
    __asm__("msr tpidr_el0, %0" : : "r"(first.area));
    run(&first);
}
