// A library that stands in for an old SDK of the Switch: it writes down what the program wants and sends it to
// the service.
#include "startup.h"
#include "events.h"
#include "renderer.h"

static struct counts counts;
struct counts *sdk_counts(void) { return &counts; }

struct renderer { u32 session, memory; struct parameter p; };
static struct renderer all[4];

// Sends command `command` with `words` of data, and up to two buffers: in and out. Answers its result, with the
// data and a handle that came back.
static u32 ask(u32 session, u32 command, const u32 *data, u32 words, const u32 copies[2], const void *in, u64 in_size, void *out, u64 out_size, u32 back[2], u32 *moved) {
    static u32 m[64] __attribute__((aligned(16)));
    u32 at = 2;
    for (u32 i = 0; i < 64; i++) m[i] = 0;
    m[0] = 4 | (in ? 1u << 20 : 0) | (out ? 1u << 24 : 0);
    if (copies) m[at++] = 1 | 2 << 1, at += 2, m[at++] = copies[0], m[at++] = copies[1];
    const u64 buffers[2][2] = {{(u64)in, in_size}, {(u64)out, out_size}};
    for (u32 i = 0; i < 2; i++) if (buffers[i][0]) {
        // As in SDKs of that time: 36 bits of the address, and the rest is lost.
        u64 place = buffers[i][0];
        m[at++] = (u32)buffers[i][1], m[at++] = (u32)place, m[at++] = (u32)(place >> 32 & 15) << 28;
    }
    u32 body = (at + 3) / 4 * 4;
    m[body] = 0x49434653, m[body + 2] = command;
    for (u32 i = 0; i < words; i++) m[body + 4 + i] = data[i];
    m[1] = (4 + words + 4) | (copies ? 1u << 31 : 0);
    if (send_message(session, m, sizeof m) != 0) return 0xffffffff;
    at = 2;
    if (m[1] >> 31) { u32 special = m[at++]; if (moved && (special >> 5 & 15)) *moved = m[at + (special >> 1 & 15)]; at += (special >> 1 & 15) + (special >> 5 & 15); }
    at = (at + 3) / 4 * 4;
    if (m[at] != 0x4f434653) return 0xfffffffe;
    if (back) back[0] = m[at + 4], back[1] = m[at + 5];
    return m[at + 2];
}

u64 renderer_size(const struct parameter *p) {
    u32 manager, back[2] = {0};
    if (connect(&manager, "audren:u") != 0) return 0;
    if (ask(manager, 1, (const u32 *)p, 13, 0, 0, 0, 0, 0, back, 0) != 0) back[0] = 0;
    disconnect(manager);
    return back[0];
}

u32 open_renderer(struct handle *out, const struct parameter *p, void *work, u64 size) {
    struct renderer *r = all;
    while (r < all + 3 && r->session) r++;
    // The service gets the memory: until it is closed, the program has no access.
    u64 x[6] = {0, (u64)work, size, 0};
    SVC(0x15, x);
    if ((u32)x[0] != 0) return (u32)x[0];
    u32 manager, session = 0, data[18] = {0}, copies[2] = {(u32)x[1], CURRENT_PROCESS};
    u32 result = connect(&manager, "audren:u");
    if (result == 0) {
        for (u32 i = 0; i < 13; i++) data[i] = ((const u32 *)p)[i];
        data[14] = (u32)size, data[16] = 1;
        result = ask(manager, 0, data, 18, copies, 0, 0, 0, 0, 0, &session);
        disconnect(manager);
    }
    if (result != 0) { call_close(x[1], 0, 0, 0); return result; }
    *r = (struct renderer){session, (u32)x[1], *p};
    out->renderer = r;
    u32 rate[2];
    if (ask(session, 0, 0, 0, 0, 0, 0, 0, 0, rate, 0) == 0) counts.rate = rate[0];
    return 0;
}

// bogo makes the event itself.
u32 open_with_event(struct handle *out, struct event *e, const struct parameter *p, void *work, u64 size) { (void)e; add_to(&counts.wrong, 1); return open_renderer(out, p, work, size); }

EXPORT void take_reader(struct event *e, u32 reader, int is_managed, u32 clears_itself) __asm__("_ZN2nn2os33AttachReadableHandleToSystemEventEPNS0_15SystemEventTypeEjbNS0_14EventClearModeE");
void take_reader(struct event *e, u32 reader, int is_managed, u32 clears_itself) { add_to(&counts.wrong, is_managed != 1 || clears_itself != 1), e->writer = 0, e->reader = reader; }

u32 query_event(struct handle *h, struct event *e) { (void)h, (void)e; add_to(&counts.wrong, 1); return 1; }

static u32 plain(struct handle h, u32 command) { return ask(((struct renderer *)h.renderer)->session, command, 0, 0, 0, 0, 0, 0, 0, 0, 0); }
u32 start_renderer(struct handle h) { return plain(h, 5); }
void stop_renderer(struct handle h) { if (plain(h, 6) != 0) add_to(&counts.wrong, 1); }
s32 renderer_state(struct handle h) { u32 back[2]; ask(((struct renderer *)h.renderer)->session, 3, 0, 0, 0, 0, 0, 0, 0, back, 0); return (s32)back[0]; }
void close_renderer(struct handle h) {
    struct renderer *r = h.renderer;
    disconnect(r->session), call_close(r->memory, 0, 0, 0), r->session = 0;
}

static void word(u8 *at, u32 v) { *(u32 *)at = v; }
static void number(u8 *at, float v) { *(float *)at = v; }

// One final mix with two buffers, a device, and `VOICES` voices of 16 bits.
u32 update(struct handle h, struct config *c) {
    struct renderer *r = h.renderer;
    static u8 in[0x2000] __attribute__((aligned(16))), out[0x1000] __attribute__((aligned(16)));
    const u32 effects = (u32)r->p.effects, pools = 4 * VOICES + effects;
    const u32 sizes[9] = {0x10, pools * 0x20, VOICES * 0x170, VOICES * 0x70, effects * 0xc0, 0x930, 0x140, 0x10, 0};
    u32 total = 0x40;
    for (u32 i = 0; i < sizeof in; i++) in[i] = 0;
    for (u32 i = 0; i < 9; i++) word(in + 4 + i * 4, sizes[i]), total += sizes[i];
    word(in, r->p.revision), word(in + 0x3c, total);
    u8 *at = in + 0x40;
    word(at, r->p.revision), at += 0x10;
    *(u64 *)at = (u64)c->pool, *(u64 *)(at + 8) = c->pool_size, word(at + 16, c->pool_state), at += sizes[1];
    for (u32 i = 0; i < VOICES; i++, at += 0x70) word(at, i), number(at + 4, 1), number(at + 8, 1), at[0x64] = 1;
    for (u32 i = 0; i < VOICES; i++, at += 0x170) {
        struct voice *v = &c->voice[i];
        word(at, i), at[8] = v->is_new, at[9] = v->used, at[10] = v->state, at[11] = 2;
        word(at + 12, (u32)r->p.rate), word(at + 24, 1), number(at + 28, 1), number(at + 32, v->volume);
        word(at + 60, v->waves), word(at + 64, v->first), word(at + 320, i);
        for (u32 k = 0; k < 4; k++) {
            u8 *w = at + 96 + k * 0x38;
            // Those that were sent before are marked so, and new ones only once.
            *(const s16 **)w = v->wave[k].samples, *(u64 *)(w + 8) = v->wave[k].count * 2, word(w + 20, v->wave[k].count), w[24] = v->wave[k].loops, w[26] = v->wave[k].samples == 0;
        }
        v->is_new = 0;
        for (u32 k = 0; k < 4; k++) v->wave[k].samples = 0;
    }
    if (effects) {
        at[0] = 2, at[1] = c->aux_is_new, at[2] = c->aux_is_on, c->aux_is_new = 0;
        // Buffers 0 and 1, from and to.
        at[32 + 1] = 1, at[32 + 24 + 1] = 1, word(at + 32 + 0x30, 2), word(at + 32 + 0x34, (u32)r->p.rate), word(at + 32 + 0x38, RING_ROOM);
        for (u32 i = 0; i < 2; i++) *(u64 *)(at + 32 + 0x40 + i * 0x10) = (u64)&c->rings[i], *(u64 *)(at + 32 + 0x48 + i * 0x10) = (u64)c->rings[i].samples;
        at += 0xc0;
    }
    number(at, 1), word(at + 4, (u32)r->p.rate), word(at + 8, 2), at[12] = 1, word(at + 0x924, 0x7fffffff), at += 0x930;
    at[0] = 1, at[1] = 1, word(at + 0x120, 2), at[0x125] = 1;
    u32 result = ask(r->session, 4, 0, 0, 0, in, total, out, sizeof out, 0, 0);
    if (result != 0) return result;
    const u32 back[9] = {0xb0, pools * 0x10, VOICES * 0x10, 0, effects * 0x10, 0, 0x20, 0x10, 0};
    total = 0x40;
    for (u32 i = 0; i < 9; i++) total += back[i], add_to(&counts.wrong, *(u32 *)(out + 4 + i * 4) != back[i]);
    add_to(&counts.wrong, *(u32 *)(out + 0x3c) != total);
    // Errors about addresses.
    add_to(&counts.wrong, *(u32 *)(out + total - 0x10) != 0);
    if (effects) c->aux_answer = *(u32 *)(out + 0x40 + back[1] + back[2]);
    c->pool_answer = *(u32 *)(out + 0x40);
    for (u32 i = 0; i < VOICES; i++) c->played[i] = *(u64 *)(out + 0x40 + back[1] + i * 0x10), c->finished[i] = *(u32 *)(out + 0x48 + back[1] + i * 0x10);
    return 0;
}

HIDDEN int fixture_entry(void) { return 0; }
