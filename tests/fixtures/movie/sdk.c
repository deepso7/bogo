// A library that stands in for the Switch's SDK and its `movie`. Its `Decoder` passes everything on to its
// `DecoderImpl` through the table of its own functions, as the real one does. That one can only pretend to decode
// sound, and fails loudly when it is asked for video, for which it would need a Switch.
#define MEMORY_FUNCTIONS
#include "startup.h"
#define THREADS (&counts.threads)
#define STRANGERS (&counts.strangers)
#include "names.h"

static struct counts counts;
struct counts *sdk_counts(void) { return &counts; }

#include "os.h"

// Holds a call in the middle, so that others come at a bad time.
static void linger(u32 *milliseconds) {
    u32 n = load(milliseconds);
    if (n == 0) return;
    add_to(&counts.inside, 1);
    call_sleep(n * MILLISECOND, 0, 0, 0);
    add_to(&counts.inside, (u32)-1);
}

void set_event(struct event *e) { linger(&counts.slow_signal), add_to(&e->times, 1); }

// Blocks of one size, which are enough here. What is freed is spoiled.
#define BLOCK 0x18000ul
static u8 blocks[16][BLOCK] __attribute__((aligned(16)));
static u32 used[16];
void *new_memory(u64 size) {
    for (u32 i = 0; i < 16 && size <= BLOCK; i++) if (swap_if(&used[i], 0, 1) == 0) { add_to(&counts.memory, 1); return blocks[i]; }
    return 0;
}
void delete_memory(void *at) {
    u64 i = (u64)((u8 *)at - blocks[0]) / BLOCK;
    if (at == 0) return;
    memset(at, 0xee, BLOCK);
    if (i >= 16 || swap_if(&used[i], 1, 0) != 1) add_to(&counts.strangers, 1);
    add_to(&counts.memory, (u32)-1);
}

void buffer_set(struct buffer *b, void *data, u64 capacity) { *b = (struct buffer){data, capacity, 0, 0}; }
void buffer_range(struct buffer *b, s32 offset, s32 size) { b->offset = offset, b->size = size; }
void *buffer_data(const struct buffer *b) { linger(&counts.slow_data); return b->data + b->offset; }
u64 buffer_capacity(const struct buffer *b) { return b->capacity; }

static int same(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
void set_rectangle(struct values *v, const char *name, s32 a, s32 b, s32 c, s32 d) {
    u32 i = 0;
    while (i < v->count && !same(v->all[i].name, name)) i++;
    if (i == 16) { add_to(&counts.strangers, 1); return; }
    if (i == v->count) { v->count++; for (u32 n = 0; n < 23 && (v->all[i].name[n] = name[n]); n++) {} }
    v->all[i].v[0] = a, v->all[i].v[1] = b, v->all[i].v[2] = c, v->all[i].v[3] = d;
}
void set_number(struct values *v, const char *name, s32 value) { set_rectangle(v, name, value, 0, 0, 0); }
int find_number(const struct values *v, const char *name, s32 *value) {
    for (u32 i = 0; i < v->count; i++) if (same(v->all[i].name, name)) { *value = v->all[i].v[0], linger(&counts.slow_find); return 1; }
    return 0;
}

#define DECLARE_WORK(result, name, symbol, parameters, arguments) EXPORT result work_##name parameters __asm__("_ZN5movie11DecoderImpl" symbol);
FUNCTIONS(DECLARE_WORK, u32)
SDK(void, work_create, "_ZN5movie11DecoderImplC1ENS_11DecoderTypeENS_19DecoderOutputFormatENS_11DecoderModeEi", u32 *, s32, s32, s32, s32);
SDK(void, work_destroy, "_ZN5movie11DecoderImplD1Ev", u32 *);

#define SOUND 0x534f554eu
static void fail_loudly(void) { call_print((u64)"the Switch's own decoder was used\n", 34, 0, 0), call_break(1, 0, 0, 0); }
static u32 pass(const u32 *d) { if (*d != SOUND) add_to(&counts.strangers, 1); return 100 + add_to(&counts.passed, 1); }
NOINLINE void work_create(u32 *d, s32 type, s32 format, s32 mode, s32 priority) {
    (void)format, (void)mode, (void)priority;
    if (type < 4) fail_loudly();
    *d = SOUND, add_to(&counts.passed, 1);
}
NOINLINE void work_destroy(u32 *d) { pass(d), *d = 0; }
#define WORK(result, name, symbol, parameters, arguments) NOINLINE result work_##name parameters { return pass(d); }
#pragma clang diagnostic ignored "-Wunused-parameter"
FUNCTIONS(WORK, u32)

void create(struct decoder *d, s32 type, s32 format, s32 mode, s32 priority) { d->implementation = new_memory(0x200), work_create(d->implementation, type, format, mode, priority); }
void destroy(struct decoder *d) { work_destroy(d->implementation), delete_memory(d->implementation), d->implementation = 0; }
#define PASS_ON(result, name, symbol, parameters, arguments) result name parameters { d = ((struct decoder *)d)->implementation; return work_##name arguments; }
FUNCTIONS(PASS_ON, u32)

HIDDEN int fixture_entry(void) { return 0; }
