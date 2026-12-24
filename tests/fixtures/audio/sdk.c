// A library that stands in for the Switch's SDK: threads, locks and events, and a renderer that leaves
// its result in memory in the form that the real one has. What it renders is a single tone.
#include "startup.h"
#include "events.h"
#include "locks.h"
#include "renderer.h"

static struct counts counts;
struct counts *sdk_counts(void) { return &counts; }

// Threads and locks

struct thread { u32 handle; void (*entry)(void *); void *argument; u64 place, stack, size; };
SDK(u32, create_thread, "_ZN2nn2os12CreateThreadEPNS0_10ThreadTypeEPFvPvES3_S3_mi", struct thread *, void (*)(void *), void *, void *, u64, s32);
SDK(void, start_thread, "_ZN2nn2os11StartThreadEPNS0_10ThreadTypeE", struct thread *);
SDK(void, wait_thread, "_ZN2nn2os10WaitThreadEPNS0_10ThreadTypeE", struct thread *);
SDK(void, destroy_thread, "_ZN2nn2os13DestroyThreadEPNS0_10ThreadTypeE", struct thread *);
SDK(void, new_mutex, "_ZN2nn2os15InitializeMutexEPNS0_9MutexTypeEbi", u32 *, int, int);
SDK(void, lock_mutex, "_ZN2nn2os9LockMutexEPNS0_9MutexTypeE", u32 *);
SDK(void, unlock_mutex, "_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE", u32 *);

static u32 self(void) {
    u8 *region;
    __asm__("mrs %0, tpidrro_el0" : "=r"(region));
    return *(u32 *)(region + 0x110);
}

static void run(void *thread) {
    struct thread *t = thread;
    add_to(&counts.threads, 1);
    t->entry(t->argument);
    add_to(&counts.threads, (u32)-1);
}

u32 create_thread(struct thread *t, void (*entry)(void *), void *argument, void *stack, u64 size, s32 priority) {
    if (((u64)stack | size) & 0xfff || priority < 0 || priority > 31) return 0x1234;
    // The real one shows the stack a second time, which not all memory allows.
    static u64 place, region;
    if (region == 0) call_info(&region, 14, CURRENT_PROCESS, 0), place = region + 0x1000000;
    u32 result = call_map_memory(place, (u64)stack, size, 0);
    if (result != 0) return result;
    t->entry = entry, t->argument = argument, t->place = place, t->stack = (u64)stack, t->size = size;
    result = call_create_thread(&t->handle, run, t, (void *)(place + size), 28 + priority, -2);
    place += size + 0x10000;
    return result;
}
void start_thread(struct thread *t) { call_start_thread(t->handle, 0, 0, 0); }
void wait_thread(struct thread *t) { u32 index; call_wait(&index, &t->handle, 1, -1); }
void destroy_thread(struct thread *t) {
    if (call_unmap_memory(t->place, t->stack, t->size, 0) != 0) add_to(&counts.strangers, 1);
    call_close(t->handle, 0, 0, 0), t->handle = 0;
}

void new_mutex(u32 *mutex, int recursive, int level) { (void)recursive, (void)level, *mutex = 0; }
void lock_mutex(u32 *mutex) { lock(mutex, self()); }
void unlock_mutex(u32 *mutex) { unlock(mutex, self()); }

// The renderer

struct list { u32 size, commands; s32 *mix; u32 channels, samples, rate, unused; };
struct command { u32 magic; u8 on, id; u16 size; u32 time, node; u64 unused[2]; };
struct sink { struct command head; char name[0x100]; u32 more[2]; void *upsampled; u32 count; s16 inputs[6]; u32 rest; };
struct renderer { u32 magic, busy, started, time, new_effect, hidden; s32 loud; struct parameter p; };

#define ALIVE 0x52454e44u
#define LIST 0x4000
#define MIX 0x8000
#define NEEDED 0x100000ul

static void fail_loudly(void) { *(volatile u32 *)0x666 = 0; }

u64 renderer_size(const struct parameter *p) {
    // The size for the other processor is a service's to tell, which nobody has.
    if (p->processor != 1) fail_loudly();
    return NEEDED;
}

SDK(u64, user_id, "_ZN2nn6applet23GetAppletResourceUserIdEv", void);
static volatile u64 nobody;
NOINLINE u64 user_id(void) { return nobody; }

u32 open_renderer(struct handle *out, const struct parameter *p, void *work, u64 size) {
    if (p->processor != 1 || p->starter != 1 || user_id() == 0) fail_loudly();
    if (p->revision != REVISION || ((u64)work & 0xfff) || size < NEEDED || p->effects == 99) return 0x499;
    struct renderer *r = work;
    *r = (struct renderer){.magic = ALIVE, .p = *p, .hidden = p->performance == 77};
    *out = (struct handle){r, 0};
    return 0;
}

u32 open_with_event(struct handle *out, struct event *e, const struct parameter *p, void *work, u64 size) {
    // As the real one does it. This must not come back to the host.
    u32 result = open_renderer(out, p, work, size);
    if (result == 0) out->event = e;
    return result;
}

static struct renderer *enter(struct handle h) {
    struct renderer *r = h.renderer;
    if (r->magic != ALIVE) add_to(&counts.strangers, 1);
    if (add_to(&r->busy, 1) != 0) add_to(&counts.overlaps, 1);
    return r;
}
static void leave(struct renderer *r) { add_to(&r->busy, (u32)-1); }

void close_renderer(struct handle h) { struct renderer *r = enter(h); leave(r), r->magic = 0; }
u32 start_renderer(struct handle h) { struct renderer *r = enter(h); r->started = 1, leave(r); return 0; }
void stop_renderer(struct handle h) { struct renderer *r = enter(h); r->started = 0, leave(r); }
s32 renderer_state(struct handle h) { return ((struct renderer *)h.renderer)->started ? 0 : 1; }
NOINLINE void *upsampler(void *manager) {
    if (nobody == 0) fail_loudly();
    return manager;
}

u32 update(struct handle h, const struct config *c) {
    struct renderer *r = enter(h);
    add_to(&counts.updates, 1);
    // Here, because the next frame may come before the program can look.
    counts.frames_before = load(&counts.frames);
    if (r->new_effect) add_to(&counts.forgotten, 1);
    r->new_effect = c->new_effect != 0, r->loud = c->loud;
    // Long enough to be caught in the middle.
    for (volatile u32 i = 0; i < 2000; i++) {}
    leave(r);
    return 0;
}

static struct command *next(struct command *at, u32 id, u32 size) {
    *at = (struct command){0xcafebabe, 1, (u8)id, (u16)size, 0, 0, {0}};
    return (struct command *)((u8 *)at + size);
}

u32 execute(struct handle h) {
    struct renderer *r = enter(h);
    add_to(&counts.frames, 1);
    r->new_effect = 0;
    if (r->p.rate != 48000 && upsampler(0) != 0) fail_loudly();
    struct list *list = (struct list *)((u8 *)r + LIST);
    s32 *mix = (s32 *)((u8 *)r + MIX);
    u32 samples = (u32)r->p.samples, channels = (u32)r->p.channels + 6;
    struct command *at = (struct command *)(list + 1);
    at = next(at, 1, 224);
    at = next(at, 23, 64);
    struct sink *sink = (struct sink *)at;
    at = next(at, 19, sizeof *sink);
    for (u32 i = 0; "MainAudioOut"[i]; i++) sink->name[i] = "MainAudioOut"[i];
    sink->count = 2, sink->inputs[0] = 1, sink->inputs[1] = 4;
    *list = (struct list){(u32)((u8 *)at - (u8 *)list), r->hidden ? 9 : 3, mix, channels, samples, (u32)r->p.rate, 0};
    // A triangle of 300 Hz, whose steps would be heard if a frame were missing or came twice.
    u32 turn = (u32)r->p.rate / 300;
    for (u32 i = 0; i < samples; i++) {
        s32 place = (s32)((r->time + i) % turn), half = (s32)turn / 2, v = (place < half ? place : (s32)turn - place) * 2 - half;
        mix[samples + i] = mix[4 * samples + i] = v * r->loud / half;
    }
    r->time = (r->time + samples) % turn;
    leave(r);
    return 0;
}

// The decoder in software. Its record is larger than the program's object.
struct decoder { u32 magic; s32 rate, channels; u8 *buffer; u32 resets, large[80]; };
#define DECODES 0x4f505553u

SDK(u64, decoder_size, "_ZN2nn5codec28GetOpusDecoderWorkBufferSizeEii", s32, s32);
SDK(u32, decoder_start, "_ZN2nn5codec21InitializeOpusDecoderEPNS0_15OpusDecoderTypeEiiPvm", struct decoder *, s32, s32, void *, u64);
SDK(void, decoder_end, "_ZN2nn5codec19FinalizeOpusDecoderEPNS0_15OpusDecoderTypeE", struct decoder *);
SDK(void, decoder_reset, "_ZN2nn5codec16ResetOpusDecoderEPNS0_15OpusDecoderTypeE", struct decoder *);
SDK(u32, decoder_decode, "_ZN2nn5codec21DecodeOpusInterleavedEPNS0_15OpusDecoderTypeEPmPiPsmPKvm", struct decoder *, u64 *, s32 *, s16 *, u64, const void *, u64);

u64 decoder_size(s32 rate, s32 channels) { return (u64)(rate / 4 * channels); }
u32 decoder_start(struct decoder *d, s32 rate, s32 channels, void *buffer, u64 size) {
    if (size < decoder_size(rate, channels) || channels > 2) return 3;
    *d = (struct decoder){DECODES, rate, channels, buffer, 0, {0}}, add_to(&counts.decoders, 1);
    d->large[79] = 1;
    return 0;
}
void decoder_end(struct decoder *d) { if (d->magic != DECODES || d->large[79] != 1) add_to(&counts.strangers, 1); d->magic = 0, add_to(&counts.decoders, (u32)-1); }
void decoder_reset(struct decoder *d) { d->resets++; }
u32 decoder_decode(struct decoder *d, u64 *used, s32 *samples, s16 *out, u64 room, const void *packet, u64 size) {
    if (d->magic != DECODES) add_to(&counts.strangers, 1);
    if (room < (u64)d->channels * 2 * 960) return 5;
    for (s32 i = 0; i < 960 * d->channels; i++) out[i] = (s16)(((const u8 *)packet)[size - 1] + d->resets);
    *used = size, *samples = 960;
    return 0;
}

HIDDEN int fixture_entry(void) { return 0; }
