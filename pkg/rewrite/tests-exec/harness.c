// Runs rewritten code on AArch64 Linux and compares it with the original. Freestanding, so that
// nothing but this file uses the thread pointer. A signal handler swaps whole register sets in
// and out, which reaches every register, the flags and any stack pointer.
//
//   harness cases IMAGE CASES     random instructions, original against rewritten
//   harness guest IMAGE SECOND    the programs in guest.s, with second.s beside them
//   harness switches IMAGE        the functions in switches.c and shapes.s, original against rewritten
#include <stddef.h>
#include <stdint.h>
#include "labels.h"

typedef uint64_t u64;
typedef uint32_t u32;
typedef uint8_t u8;

// The same addresses as tool.blood.
#define TEXT 0x40000000ul
#define SECOND 0x50000000ul
#define ORIGINAL 0x60000000ul
#define DATA 0x10000000ul
#define STACK 0x20000000ul
#define DATA_SIZE 8192
#define STACK_SIZE 4096
#define SPILL 32
#define CANARY 0x5ca1ab1e0badcafeul
#define MAGIC 0x647268746F676F62ul

extern long syscall6(long n, ...);
extern void into_guest(void), restorer(void), _start(void);
extern long spawn(u64 flags, void *stack, void *tls, void (*fn)(void *), void *arg);
extern u64 call_checked(void *fn, u64 a, u64 b, u64 *broken);

void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; while (n >= 8) { *(u64 *)a = *(const u64 *)b; a += 8; b += 8; n -= 8; } while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { u8 *a = d; while (n--) *a++ = (u8)c; return d; }

static void say(const char *s) { size_t n = 0; while (s[n]) n++; syscall6(64, 1, s, n, 0, 0, 0); }
static void say_hex(u64 v) { char b[19] = "0x0000000000000000"; for (int i = 17; i > 1; i--, v >>= 4) b[i] = "0123456789abcdef"[v & 15]; b[18] = 0; say(b); }
static void say_num(u64 v) { char b[21]; int i = 20; b[i] = 0; do b[--i] = '0' + v % 10; while (v /= 10); say(b + i); }
static void quit(int code) { syscall6(94, code, 0, 0, 0, 0, 0); }
static void fail(const char *why) { say("FAILED: "); say(why); say("\n"); quit(1); }

struct block { u64 magic, tpidrro, tpidr, x18, dispatch, user, host_sp, pad, scratch[8], rest[16]; };
struct context { u64 x[31], sp, pc, nzcv, fpcr, fpsr, q[64]; };

struct state { u64 x[31], sp, pc, nzcv, fpcr, fpsr, q[64], tpidr, tpidrro, sig; };

// The kernel's signal frame layout.
struct fpsimd { u32 magic, size, fpsr, fpcr; u64 q[64]; };
struct mcontext { u64 fault, regs[31], sp, pc, pstate, pad; struct fpsimd fp; };
struct ucontext { u64 flags, link, stack[3], mask, unused[15], pad; struct mcontext m; };
_Static_assert(offsetof(struct ucontext, m) == 176, "ucontext layout");
struct action { void (*handler)(int, void *, struct ucontext *); u64 flags; void (*restore)(void); u64 mask; };

static struct mcontext home;
static struct state *entering, *leaving;
static int rewritten;

static struct block block __attribute__((aligned(16)));
static u64 thread_area[8];          // what the real tpidr_el0 points to
static u8 host_stack[1 << 16] __attribute__((aligned(16)));
static u8 signal_stack[1 << 16] __attribute__((aligned(16)));
static u64 slot, enter_return, enter_leave;
static u8 *enter_code;

static u64 read_tp(void) { u64 v; __asm__("mrs %0, tpidr_el0" : "=r"(v)); return v; }
static void write_tp(u64 v) { __asm__("msr tpidr_el0, %0" : : "r"(v)); }

static void load(struct mcontext *m, const struct state *s) {
    memcpy(m->regs, s->x, sizeof s->x);
    m->sp = s->sp;
    m->pc = s->pc;
    m->pstate = (m->pstate & ~0xF0000000ul) | s->nzcv;
    m->fp.fpcr = (u32)s->fpcr;
    m->fp.fpsr = (u32)s->fpsr;
    memcpy(m->fp.q, s->q, sizeof s->q);
    if (rewritten) {
        block.x18 = s->x[18];
        block.tpidr = s->tpidr;
        block.tpidrro = s->tpidrro;
        m->regs[18] = CANARY;
        write_tp((u64)thread_area);
    } else write_tp(s->tpidr);
}

static void store(struct state *s, const struct mcontext *m) {
    memcpy(s->x, m->regs, sizeof s->x);
    s->sp = m->sp;
    s->pc = m->pc;
    s->nzcv = m->pstate & 0xF0000000ul;
    s->fpcr = m->fp.fpcr;
    s->fpsr = m->fp.fpsr;
    memcpy(s->q, m->fp.q, sizeof s->q);
    s->tpidrro = 0;
    if (rewritten) {
        if (m->regs[18] != CANARY) fail("the real x18 changed");
        if (read_tp() != (u64)thread_area) fail("the real tpidr_el0 changed");
        s->x[18] = block.x18;
        s->tpidr = block.tpidr;
        s->tpidrro = block.tpidrro;
    } else s->tpidr = read_tp();
}

static void on_signal(int sig, void *info, struct ucontext *u) {
    (void)info;
    if (entering) {
        if (sig != 5) { say("signal "); say_num(sig); say(" at "); say_hex(u->m.pc); fail(" in the harness"); }
        home = u->m;
        load(&u->m, entering);
        entering = 0;
        return;
    }
    if (!leaving) { say("signal "); say_num(sig); say(" at "); say_hex(u->m.pc); say(" lr "); say_hex(u->m.regs[30]); fail(" outside a case"); }
    store(leaving, &u->m);
    leaving->sig = sig == 5 ? 0 : (u64)sig;
    leaving = 0;
    u->m = home;
    u->m.pc += 4;
}

// Runs from `in` until the next `brk` or fault.
static void run(const struct state *in, struct state *out, int as_rewritten) {
    rewritten = as_rewritten;
    entering = (struct state *)in;
    leaving = out;
    __asm__ volatile("" ::: "memory");
    into_guest();
    __asm__ volatile("" ::: "memory");
}

static void sync_code(u64 at, u64 size) {
    for (u64 p = at & ~15ul; p < at + size; p += 16) __asm__("dc cvau, %0" : : "r"(p));
    __asm__("dsb ish");
    for (u64 p = at & ~15ul; p < at + size; p += 16) __asm__("ic ivau, %0" : : "r"(p));
    __asm__("dsb ish\n isb");
}

static void *map(u64 at, u64 size, int prot) {
    long r = syscall6(222, at, size, prot, at ? 0x100022 : 0x22, -1, 0);
    if (r < 0 && r > -4096) fail("mmap");
    return (void *)r;
}

static u8 *read_file(const char *path) {
    long fd = syscall6(56, -100, path, 0, 0, 0, 0);
    if (fd < 0) fail("open");
    u64 size = syscall6(62, fd, 0, 2, 0, 0, 0);
    syscall6(62, fd, 0, 0, 0, 0, 0);
    u8 *p = map(0, size + 4096, 3);
    for (u64 at = 0; at < size;) {
        long n = syscall6(63, fd, p + at, size - at, 0, 0, 0);
        if (n <= 0) fail("read");
        at += n;
    }
    syscall6(57, fd, 0, 0, 0, 0, 0);
    return p;
}

static const u8 *original, *changed;
static u64 text_size, code_off;
static const u64 *imports;

static void load_image(const char *path) {
    const u8 *f = read_file(path);
    const u64 *h = (const u64 *)f;
    text_size = h[0];
    code_off = h[1];
    enter_return = h[5];
    enter_leave = h[6];
    slot = h[7];
    imports = h + 8;
    original = (const u8 *)(imports + h[3]);
    changed = original + text_size;
    map(TEXT, code_off + h[2], 7);
    memcpy((void *)(TEXT + code_off), changed + text_size, h[2]);
    enter_code = map(0, 4096, 7);
    memcpy(enter_code, changed + text_size + h[2], h[4]);
    sync_code(TEXT, code_off + h[2]);
    sync_code((u64)enter_code, h[4]);
}

// Another module, only as rewritten.
static struct { u64 code, end, import; } second;

static void load_second(const char *path) {
    const u8 *f = read_file(path);
    const u64 *h = (const u64 *)f;
    const u8 *bytes = (const u8 *)(h + 8 + h[3]) + h[0];
    second.code = SECOND + h[1];
    second.end = second.code + h[2];
    second.import = SECOND + h[8];
    map(SECOND, h[1] + h[2], 7);
    memcpy((void *)SECOND, bytes, h[0]);
    memcpy((void *)second.code, bytes + h[0], h[2]);
    sync_code(SECOND, h[1] + h[2]);
}

static void put_text(const u8 *from, u64 at, u64 size) {
    memcpy((void *)(TEXT + at), from + at, size);
    sync_code(TEXT + at, size);
}

static u64 seed = 88172645463325252ul;
static u64 next(void) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return seed; }

static u8 pattern[DATA_SIZE + STACK_SIZE];
static void reset_memory(void) { memcpy((void *)DATA, pattern, DATA_SIZE); memcpy((void *)STACK, pattern + DATA_SIZE, STACK_SIZE); }
static void save_memory(u8 *to) { memcpy(to, (void *)DATA, DATA_SIZE); memcpy(to + DATA_SIZE, (void *)STACK, STACK_SIZE); }

static int mismatch(const char *what, u64 number, u64 want, u64 got) {
    say(what); say(" "); say_num(number); say(": want "); say_hex(want); say(", got "); say_hex(got); say("\n");
    return 1;
}

static int compare(const struct state *want, const struct state *got, u64 ignore) {
    int bad = 0;
    if (want->sig != got->sig) return mismatch("signal", 0, want->sig, got->sig);
    if (want->sig) return 0;
    for (int r = 0; r < 31; r++) if (!(ignore >> r & 1) && want->x[r] != got->x[r]) bad |= mismatch("x", r, want->x[r], got->x[r]);
    for (int r = 0; r < 64; r++) if (want->q[r] != got->q[r]) bad |= mismatch("half of q", r, want->q[r], got->q[r]);
    if (want->sp != got->sp) bad |= mismatch("sp", 0, want->sp, got->sp);
    if (want->pc != got->pc) bad |= mismatch("pc", 0, want->pc, got->pc);
    if (want->nzcv != got->nzcv) bad |= mismatch("nzcv", 0, want->nzcv, got->nzcv);
    if (want->fpcr != got->fpcr) bad |= mismatch("fpcr", 0, want->fpcr, got->fpcr);
    if (want->fpsr != got->fpsr) bad |= mismatch("fpsr", 0, want->fpsr, got->fpsr);
    if (want->tpidr != got->tpidr) bad |= mismatch("tpidr", 0, want->tpidr, got->tpidr);
    return bad;
}

// Memory may differ only in the bytes stubs may use, and there only if the original left them
// alone. `depth` is how far below its first value the case moves `sp`.
static int compare_memory(const u8 *want, const u8 *got, u64 sp, u64 depth) {
    for (u64 i = 0; i < DATA_SIZE + STACK_SIZE; i += 8) {
        if (*(const u64 *)(want + i) == *(const u64 *)(got + i)) continue;
        for (u64 k = i; k < i + 8; k++) {
            if (want[k] == got[k]) continue;
            u64 at = k < DATA_SIZE ? DATA + k : STACK + k - DATA_SIZE;
            if (at >= sp - depth - SPILL && at < sp && want[k] == pattern[k]) continue;
            return mismatch("memory at", at, want[k], got[k]);
        }
    }
    return 0;
}

static void fill(struct state *s) {
    for (int r = 0; r < 64; r++) s->q[r] = next();
    s->fpcr = (next() & 3) << 22;
    s->fpsr = next() & 0x9f;
    s->tpidr = next() & ~15ul;
    s->tpidrro = 0;
    s->sig = 0;
}

struct record { u64 at, x[31], sp, nzcv, ignore; };
#define BATCH 256
static struct state in[BATCH], want[BATCH], got;
static u8 (*memory)[DATA_SIZE + STACK_SIZE];

static int random_cases(const char *path) {
    const u8 *f = read_file(path);
    u64 count = *(const u64 *)f, faults = 0, bad = 0;
    const struct record *c = (const struct record *)(f + 8);
    memory = map(0, sizeof *memory * (BATCH + 1), 3);
    for (u64 first = 0; first < count; first += BATCH) {
        u64 n = count - first < BATCH ? count - first : BATCH;
        u64 from = c[first].at, size = c[first + n - 1].at + 16 - from;
        put_text(original, from, size);
        for (u64 k = 0; k < n; k++) {
            const struct record *r = c + first + k;
            fill(&in[k]);
            memcpy(in[k].x, r->x, sizeof r->x);
            in[k].sp = r->sp;
            in[k].nzcv = r->nzcv;
            in[k].pc = TEXT + r->at;
            reset_memory();
            run(&in[k], &want[k], 0);
            save_memory(memory[k]);
        }
        put_text(changed, from, size);
        for (u64 k = 0; k < n; k++) {
            const struct record *r = c + first + k;
            reset_memory();
            run(&in[k], &got, 1);
            save_memory(memory[BATCH]);
            faults += want[k].sig != 0;
            if (compare(&want[k], &got, r->ignore) || (!want[k].sig && compare_memory(memory[k], memory[BATCH], r->sp, 0))) {
                say("  in the word "); say_hex(*(const u32 *)(original + r->at)); say(" at "); say_hex(r->at); say("\n");
                if (++bad == 20) fail("too many differences");
            }
        }
    }
    say_num(count); say(" random instructions, "); say_num(faults); say(" of them faulted both ways, "); say_num(bad); say(" differences\n");
    return bad != 0 || faults * 4 > count;
}

// The host's side of the gate. `script` says what the current test expects.
static struct { u32 code; u64 user; int calls; int change; struct context seen; } script;
static u64 last_nested;
static int two_modules;

typedef u64 enter_fn(struct block *, struct context *);
typedef void leave_fn(struct block *, u64);

static void call_guest(struct context *c, u64 pc, u64 a, u64 b, u64 sp) {
    memset(c, 0, sizeof *c);
    c->x[0] = a;
    c->x[1] = b;
    c->x[30] = (u64)enter_code + enter_return;
    c->sp = sp;
    c->pc = pc;
}

static struct block *current(void) { return *(struct block **)(read_tp() + slot); }

static void dispatch(struct context *c, u32 code, u64 user) {
    if (code == 1) {                // g_sum: a nested guest call on a deeper stack of the same thread
        struct block *b = current();
        struct context inner;
        u64 here = b->host_sp;
        b->host_sp = (u64)__builtin_frame_address(0) & ~15ul;
        call_guest(&inner, TEXT + g_leaf, c->x[0], 0, c->sp - 256);
        c->x[0] = last_nested = ((enter_fn *)enter_code)(b, &inner);
        b->host_sp = here;
        return;
    }
    if (code == 2) { ((leave_fn *)(enter_code + enter_leave))(current(), 77); fail("leave returned"); }
    if (code == 3) return;
    if (two_modules) {              // the same code from both modules: only `pc` tells them apart
        if (code != 1u << 24) fail("not import 0");
        if (c->pc == TEXT + imports[0]) c->x[0] = 100;
        else if (c->pc >= second.code && c->pc < second.end && c->pc == second.import) c->x[0] = 200;
        else fail("an import from neither module");
        return;
    }
    script.code = code;
    script.user = user;
    script.calls++;
    script.seen = *c;
    if ((u64)c & 15) fail("the context is not aligned");
    // Clobber what C may clobber, so that anything the gate forgets to reload shows.
    __asm__ volatile("mov x1, #-1\n mov x7, #-1\n mov x9, #-1\n mov x15, #-1\n mov x16, #-1\n mov x17, #-1\n movi v0.16b, #255\n movi v31.16b, #255\n msr fpsr, xzr\n cmp x1, x1" ::: "x1", "x7", "x9", "x15", "x16", "x17", "v0", "v31", "cc");
    if (script.change) {
        for (int r = 0; r < 31; r++) if (r != 30) c->x[r] = 0x1000 + r;
        for (int r = 0; r < 64; r++) c->q[r] = 0x2000 + r;
        c->sp -= 64;
        c->nzcv = 0x60000000;
        c->fpsr = 1;
        c->fpcr = 1ul << 22;
        // Only an import continues at x30. The pc is not read back.
        if (code >> 24 == 1) c->x[30] = TEXT + r_svc_max + 4;
        c->pc = 0xbad;
    }
}

static void prepare(struct state *s, u64 at) {
    fill(s);
    for (int r = 0; r < 31; r++) s->x[r] = next();
    s->sp = STACK + 2048;
    s->pc = TEXT + at;
    s->nzcv = next() & 0xF0000000ul;
    s->x[0] = DATA + 4096;
    s->x[1] = 41;
    s->x[3] = DATA + 4096;
    s->x[4] = *(u64 *)(pattern + 4096);
}

static u8 want_memory[DATA_SIZE + STACK_SIZE], got_memory[DATA_SIZE + STACK_SIZE];

static int same_both_ways(const char *name, u64 at, u64 depth, u64 word) {
    struct state s, a, b;
    prepare(&s, at);
    *(u64 *)(pattern + 4096) = word;
    s.x[4] = word;
    put_text(original, 0, text_size);
    reset_memory();
    run(&s, &a, 0);
    save_memory(want_memory);
    put_text(changed, 0, text_size);
    reset_memory();
    run(&s, &b, 1);
    save_memory(got_memory);
    if (!a.sig && !compare(&a, &b, 0) && !compare_memory(want_memory, got_memory, s.sp, depth)) return 0;
    say("  in "); say(name); say("\n");
    return 1;
}

// A host call at `at` that dispatch leaves alone, then one where it changes everything.
static int host_call(const char *name, u64 at, u32 code, int is_import, u64 next_at) {
    int bad = 0;
    for (int change = 0; change < 2; change++) {
        struct state s, want_state, out;
        prepare(&s, at);
        s.tpidrro = 0x1234560;
        want_state = s;
        want_state.pc = TEXT + next_at;
        if (is_import) s.x[30] = want_state.x[30] = want_state.pc;
        u64 seen_pc = is_import ? s.pc : want_state.pc;
        script.calls = 0;
        script.change = change;
        reset_memory();
        run(&s, &out, 1);
        save_memory(got_memory);
        if (out.sig) bad |= mismatch("signal", 0, 0, out.sig);
        if (script.calls != 1 || script.code != code || script.user != 0x7573657200ul) bad |= mismatch("dispatch code", script.calls, code, script.code);
        for (int r = 0; r < 31; r++) if (script.seen.x[r] != s.x[r]) bad |= mismatch("seen x", r, s.x[r], script.seen.x[r]);
        for (int r = 0; r < 64; r++) if (script.seen.q[r] != s.q[r]) bad |= mismatch("seen half of q", r, s.q[r], script.seen.q[r]);
        if (script.seen.sp != s.sp || script.seen.nzcv != s.nzcv || script.seen.fpcr != s.fpcr || script.seen.fpsr != s.fpsr) bad |= mismatch("seen status", 0, s.nzcv, script.seen.nzcv);
        if (script.seen.pc != seen_pc) bad |= mismatch("seen pc", 0, seen_pc, script.seen.pc);
        if (change) {
            for (int r = 0; r < 31; r++) if (r != 30) want_state.x[r] = 0x1000 + r;
            for (int r = 0; r < 64; r++) want_state.q[r] = 0x2000 + r;
            want_state.sp -= 64;
            want_state.nzcv = 0x60000000;
            want_state.fpsr = 1;
            want_state.fpcr = 1ul << 22;
            if (is_import) want_state.x[30] = want_state.pc = TEXT + r_svc_max + 4;
        }
        bad |= compare(&want_state, &out, 0) | compare_memory(pattern, got_memory, s.sp, 0);
    }
    if (bad) { say("  in "); say(name); say("\n"); }
    return bad;
}

static int thread_pointers(void) {
    struct state s, out;
    prepare(&s, r_tls);
    s.tpidr = 0x111;
    s.tpidrro = 0x222;
    s.x[16] = 0x333;
    run(&s, &out, 1);
    int bad = out.sig != 0;
    if (out.x[3] != 0x222 || out.x[4] != 0x222 || out.x[5] != 0x222) bad |= mismatch("tpidrro", 0, 0x222, out.x[3]);
    if (out.x[30] != 0) bad |= mismatch("tpidr after xzr", 0, 0, out.x[30]);
    if (out.x[16] != 0x222 || out.tpidr != 0x333 || out.x[18] != 0x333) bad |= mismatch("tpidr", 0, 0x333, out.tpidr);
    return bad;
}

// The counter's rate is the one tool.blood asked for, and reading it changes nothing else and asks no one.
static int frequency(void) {
    struct state s, want_state, out;
    prepare(&s, r_frequency);
    want_state = s;
    want_state.x[5] = want_state.x[6] = want_state.x[18] = 19200000;
    want_state.pc += 16;
    script.calls = 0;
    reset_memory();
    run(&s, &out, 1);
    save_memory(got_memory);
    if (compare(&want_state, &out, 0) || compare_memory(pattern, got_memory, s.sp, 0) || script.calls) { say("  in r_frequency\n"); return 1; }
    return 0;
}

static u8 guest_stack[1 << 16] __attribute__((aligned(16)));
static struct context guest;

static int calls_and_leave(void) {
    u64 broken = 0, outer = block.host_sp;
    int bad = 0;
    write_tp((u64)thread_area);
    call_guest(&guest, TEXT + g_sum, 5, 7, (u64)guest_stack + sizeof guest_stack);
    guest.fpcr = 1ul << 22;
    u64 r = call_checked(enter_code, (u64)&block, (u64)&guest, &broken);
    // g_leaf(5) = 5000, and g_sum gets its own x18 back although g_leaf changed it.
    if (r != 5000 + 7 + 5 || last_nested != 5000) bad |= mismatch("g_sum", 0, 5012, r);
    if (broken) bad |= mismatch("registers lost by enter", broken, 0, broken);
    if (block.host_sp != outer) bad |= mismatch("host sp", 0, outer, block.host_sp);
    u64 fpcr;
    __asm__("mrs %0, fpcr" : "=r"(fpcr));
    if (fpcr) bad |= mismatch("host fpcr", 0, 0, fpcr);
    call_guest(&guest, TEXT + g_never_returns, 0, 0, (u64)guest_stack + sizeof guest_stack);
    r = call_checked(enter_code, (u64)&block, (u64)&guest, &broken);
    if (r != 77 || broken || block.host_sp != outer) bad |= mismatch("leave", broken, 77, r);
    return bad;
}

static int imports_of_two_modules(void) {
    u64 broken = 0;
    if (second.import - SECOND == imports[0]) fail("both import stubs have the same offset");
    write_tp((u64)thread_area);
    call_guest(&guest, TEXT + g_two_modules, TEXT + imports[0], SECOND + s_use_import, (u64)guest_stack + sizeof guest_stack);
    guest.x[2] = second.import;
    two_modules = 1;
    u64 r = call_checked(enter_code, (u64)&block, (u64)&guest, &broken);
    two_modules = 0;
    return r == (100 << 16 | 201) && !broken ? 0 : mismatch("imports of two modules", broken, 100 << 16 | 201, r);
}

#define THREADS 4
#define TIMES 100000
static struct thread { struct block block; u64 area[8]; struct context c; int done; u8 stack[1 << 14] __attribute__((aligned(16))), guest[1 << 12] __attribute__((aligned(16))); } threads[THREADS] __attribute__((aligned(16)));
static u64 counter;

static void count(void *arg) {
    struct thread *t = arg;
    call_guest(&t->c, TEXT + g_count, (u64)&counter, TIMES, (u64)t->guest + sizeof t->guest);
    ((enter_fn *)enter_code)(&t->block, &t->c);
    __atomic_store_n(&t->done, 1, __ATOMIC_RELEASE);
}

static int contended_counter(void) {
    for (int i = 0; i < THREADS; i++) {
        struct thread *t = &threads[i];
        t->block.magic = MAGIC;
        t->area[slot / 8] = (u64)&t->block;
        if (spawn(0xD0F00, t->stack + sizeof t->stack, t->area, count, t) < 0) fail("clone");
    }
    for (int i = 0; i < THREADS; i++) while (!__atomic_load_n(&threads[i].done, __ATOMIC_ACQUIRE)) syscall6(124, 0, 0, 0, 0, 0, 0);
    return counter == THREADS * TIMES ? 0 : mismatch("contended counter", 0, THREADS * TIMES, counter);
}

static int guest_programs(void) {
    static const struct { const char *name; u64 at, depth; } both[] = {
#define BOTH(n, depth) { #n, n, depth },
        BOTH(d_add, 0) BOTH(d_cas_equal, 0) BOTH(d_cas_differs, 0) BOTH(d_status, 0) BOTH(d_base, 0) BOTH(d_pair, 0) BOTH(d_out_of_line, 0) BOTH(d_address, 0)
        BOTH(d_spin, 0) BOTH(d_thread_pointer, 0) BOTH(d_untouched, 0) BOTH(d_frame, 96) BOTH(d_dynamic_stack, 160)
    };
    int bad = 0;
    for (u64 k = 0; k < sizeof both / sizeof *both; k++) for (u64 round = 0; round < 16; round++) bad |= same_both_ways(both[k].name, both[k].at, both[k].depth, next() << 4 | round);
    bad |= host_call("r_svc", r_svc, 0x27, 0, r_svc + 4);
    bad |= host_call("r_svc_max", r_svc_max, 0xffff, 0, r_svc_max + 4);
    bad |= host_call("r_counter_x5", r_counter_x5, 2u << 24 | 5, 0, r_counter_x5 + 4);
    bad |= host_call("r_counter_x18", r_counter_x18, 2u << 24 | 18, 0, r_counter_x18 + 4);
    bad |= host_call("r_counter_zero", r_counter_zero, 2u << 24 | 31, 0, r_counter_zero + 4);
    bad |= host_call("the third import", imports[2], 1u << 24 | 2, 1, r_svc + 4);
    bad |= thread_pointers();
    bad |= frequency();
    bad |= calls_and_leave();
    bad |= imports_of_two_modules();
    bad |= contended_counter();
    say(bad ? "guest programs differ\n" : "guest programs, host calls, nesting, leaving, two modules and 4 threads agree\n");
    return bad;
}

#ifdef SWITCHES
// Calls the function in both forms with the same numbers. `m` holds eight numbers and two functions.
static int same_result(const char *name, u64 at, u64 x, u64 a) {
    static u64 want[8], m[10];
    u64 r[2], broken, seed_was = seed;
    for (int form = 0; form < 2; form++) {
        u64 base = form ? TEXT : ORIGINAL;
        seed = seed_was;
        for (int i = 0; i < 8; i++) m[i] = next() >> (i * 5);
        m[8] = base + f_one;
        m[9] = base + f_two;
        call_guest(&guest, base + at, x, a, (u64)guest_stack + sizeof guest_stack);
        guest.x[2] = (u64)m;
        write_tp((u64)thread_area);
        if (form) {
            r[1] = call_checked(enter_code, (u64)&block, (u64)&guest, &broken);
            if (broken) return mismatch(name, x, 0, broken);
        } else {
            r[0] = ((u64 (*)(u64, u64, u64 *))(base + at))(x, a, m);
            memcpy(want, m, sizeof want);
        }
    }
    if (r[0] != r[1]) return mismatch(name, x, r[0], r[1]);
    for (int i = 0; i < 8; i++) if (want[i] != m[i]) return mismatch(name, x, want[i], m[i]);
    return 0;
}

static int switches(void) {
    static const struct { const char *name; u64 at; } all[] = { SWITCHES };
    u64 calls = 0, count = sizeof all / sizeof *all;
    map(ORIGINAL, text_size, 7);
    memcpy((void *)ORIGINAL, original, text_size);
    sync_code(ORIGINAL, text_size);
    put_text(changed, 0, text_size);
    for (u64 k = 0; k < count; k++) {
        for (u64 x = 0; x < 330; x++, calls++) if (same_result(all[k].name, all[k].at, x - 8, next())) return 1;
        static const u64 far[] = { 1000, 5000, 5001, 0x100000003, 0xffffffff00000005, 0x7fffffff, 0x8000000000000000, 0x10009 };
        for (u64 i = 0; i < sizeof far / sizeof *far; i++, calls++) if (same_result(all[k].name, all[k].at, far[i], next())) return 1;
    }
    say_num(count); say(" functions agree over "); say_num(calls); say(" calls\n");
    return 0;
}
#else
static int switches(void) { return 1; }
#endif

void start(u64 *sp) {
    u64 argc = sp[0];
    char **argv = (char **)(sp + 1);
    if (argc < 3 || (argc < 4 && argv[1][0] != 's')) fail("usage: harness cases IMAGE CASES | guest IMAGE SECOND | switches IMAGE");
    struct { void *sp; u64 flags, size; } alternate = { signal_stack, 0, sizeof signal_stack };
    syscall6(132, &alternate, 0, 0, 0, 0, 0);
    struct action a = { on_signal, 4 | 0x08000000 | 0x04000000 | 0x40000000, restorer, 0 };
    static const int signals[] = { 4, 5, 7, 11 };
    for (int i = 0; i < 4; i++) if (syscall6(134, signals[i], &a, 0, 8, 0, 0)) fail("sigaction");
    load_image(argv[2]);
    map(DATA, DATA_SIZE, 3);
    map(STACK, STACK_SIZE, 3);
    for (u64 i = 0; i < sizeof pattern; i += 8) *(u64 *)(pattern + i) = next();
    thread_area[slot / 8] = (u64)&block;
    block.magic = MAGIC;
    block.dispatch = (u64)dispatch;
    block.user = 0x7573657200ul;
    block.host_sp = (u64)host_stack + sizeof host_stack;
    if (argv[1][0] == 'g') load_second(argv[3]);
    if (argv[1][0] == 's') quit(switches());
    quit(argv[1][0] == 'c' ? random_cases(argv[3]) : guest_programs());
}
