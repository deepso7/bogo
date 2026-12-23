// Jumps of every shape a compiler makes, for x18 to be used in. Every s_ function is run with many
// values of `x`. `m` points to eight numbers, then to eight functions.
typedef unsigned long u64;
typedef u64 fn(u64, u64, u64 *);
#define CALLS __attribute__((noinline))

CALLS static u64 far(u64 v) { __asm__ volatile("" : "+r"(v)); return v * 31 + 7; }
CALLS u64 f_one(u64 x, u64 a, u64 *m) { m[0] += x; return a ^ 0x11; }
CALLS u64 f_two(u64 x, u64 a, u64 *m) { m[1] ^= x; return a * 3 + far(x); }

// Six different bodies, so that no switch turns into a table of numbers.
#define SIX(n) \
    case (n) * 6 + 0: r += a * ((n) + 3); break; \
    case (n) * 6 + 1: r ^= m[(n) & 7] + (n); break; \
    case (n) * 6 + 2: r = far(r + (n)); break; \
    case (n) * 6 + 3: m[(n) & 7] = r - (n); break; \
    case (n) * 6 + 4: r = (r << 3) | ((n) + 1); /* falls through */ \
    case (n) * 6 + 5: r -= m[((n) + 1) & 7] * 5; break;
#define FOUR_SIXES(n) SIX(n) SIX((n) + 1) SIX((n) + 2) SIX((n) + 3)
#define MANY(n) FOUR_SIXES(n) FOUR_SIXES((n) + 4) FOUR_SIXES((n) + 8) FOUR_SIXES((n) + 12)

u64 s_dense(u64 x, u64 a, u64 *m) { u64 r = a; switch ((unsigned)x) { FOUR_SIXES(0) default: r = 1; } return r; }
u64 s_wide(u64 x, u64 a, u64 *m) { u64 r = a; switch (x) { FOUR_SIXES(0) default: r = 2; } return r; }
u64 s_offset(u64 x, u64 a, u64 *m) { u64 r = a; switch ((int)x - 7) { FOUR_SIXES(0) default: r = 3; } return r; }
u64 s_masked(u64 x, u64 a, u64 *m) { u64 r = a; switch (x & 15) { SIX(0) SIX(1) case 12: r = 5; break; case 13: r *= 9; break; case 14: r = m[3]; break; case 15: r = far(a); } return r; }
u64 s_byte(u64 x, u64 a, u64 *m) { u64 r = a; switch ((unsigned char)x) { FOUR_SIXES(0) FOUR_SIXES(4) default: r = ~a; } return r; }
u64 s_short(u64 x, u64 a, u64 *m) { u64 r = a; switch ((short)x) { FOUR_SIXES(0) default: r = far(6); } return r; }
u64 s_many(u64 x, u64 a, u64 *m) { u64 r = a; switch (x) { MANY(0) MANY(16) MANY(32) default: r = 4; } return r; }
u64 s_sparse(u64 x, u64 a, u64 *m) {
    u64 r = a;
    switch (x) { SIX(0) SIX(2) SIX(4) SIX(20) SIX(21) SIX(22) SIX(23) case 1000: r = 8; break; case 5000: r = far(r); break; default: r += 9; }
    return r;
}
u64 s_nested(u64 x, u64 a, u64 *m) {
    u64 r = a;
    switch (x) {
        SIX(0) SIX(1)
        case 12: switch (a & 15) { SIX(0) SIX(1) default: r = far(r); } break;
        case 13: switch ((unsigned)a % 37) { FOUR_SIXES(0) default: r += 5; } break;
        default: r = 10;
    }
    return r;
}
u64 s_twice(u64 x, u64 a, u64 *m) {
    u64 r = a;
    switch (x) { SIX(0) SIX(1) SIX(2) default: r = 11; }
    switch (r % 13) { SIX(0) SIX(1) default: r ^= x; }
    return r;
}
// The switch sits in a loop, so the table's address is computed outside it.
u64 s_loop(u64 x, u64 a, u64 *m) {
    u64 r = a;
    for (u64 i = 0; i < 40; i++) switch ((x + i * 7) % 29) { FOUR_SIXES(0) default: r += i; }
    return r;
}
// A small interpreter: the program is the digits of `a`.
u64 s_machine(u64 x, u64 a, u64 *m) {
    u64 r = x, code = a;
    for (;;) {
        unsigned op = code & 15;
        code >>= 4;
        switch (op) {
            case 0: return r;
            case 1: r += 3; break;
            case 2: r *= 5; break;
            case 3: r ^= code; break;
            case 4: m[1] = r; break;
            case 5: r += m[2]; break;
            case 6: r = far(r); break;
            case 7: if (r & 1) code >>= 4; break;
            case 8: r >>= 2; break;
            case 9: r = -r; break;
            case 10: m[2] ^= r; break;
            case 11: r |= 0x100; break;
            case 12: return ~r;
            case 13: r -= code & 7; break;
            case 14: r = r << 7 | r >> 57; break;
            case 15: r += 1; break;
        }
    }
}
// So many values live across the switch that none of x0 to x17 is free.
#define USE(v) v = v * 7 + (v >> 9)
#define CROWDED(name, type, cases) \
    u64 name(u64 x, u64 a, u64 *m) { \
        u64 r = a, b = m[0], c = m[1], d = m[2], e = m[3], f = m[4], g = m[5], h = m[6], i = m[7], j = a + 5, k = a ^ x, l = x * 3, n = b + c, o = d ^ e, p = f + 1, q = g * 3, s = h - i, t = n ^ o, u = p + q, v = s * t; \
        switch ((type)x) { cases default: r = 12; } \
        USE(b); USE(c); USE(d); USE(e); USE(f); USE(g); USE(h); USE(i); USE(j); USE(k); USE(l); USE(n); USE(o); USE(p); USE(q); USE(s); USE(t); USE(u); USE(v); \
        return r + (b ^ c) * (d ^ e) + (f ^ g) * (h ^ i) + (j ^ k) * (l ^ n) + (o ^ p) * (q ^ s) + (t ^ u) * v; \
    }
#define ONE(n, v, w) case n: r += v * (n + 3); v ^= w; break;
#define ALL_VALUES ONE(0, b, c) ONE(1, c, d) ONE(2, d, e) ONE(3, e, f) ONE(4, f, g) ONE(5, g, h) ONE(6, h, i) ONE(7, i, j) ONE(8, j, k) ONE(9, k, l) ONE(10, l, n) ONE(11, n, o) ONE(12, o, p) ONE(13, p, q) ONE(14, q, s) ONE(15, s, t) ONE(16, t, u) ONE(17, u, v)
CROWDED(s_crowded, unsigned, ALL_VALUES)
CROWDED(s_crowded_byte, unsigned char, ALL_VALUES ONE(18, v, b) ONE(19, b, d))

// Calls in tail position through a pointer, with and without a stack frame.
u64 s_tail(u64 x, u64 a, u64 *m) { return ((fn *)m[8 + (x & 1)])(x, a, m); }
u64 s_tail_after(u64 x, u64 a, u64 *m) { a = far(a) + far(x); m[4] = a; return ((fn *)m[8 + (x & 1)])(a, x, m); }
u64 s_tail_or_switch(u64 x, u64 a, u64 *m) {
    u64 r = far(a);
    switch (x) { SIX(0) SIX(1) SIX(2) default: return ((fn *)m[9])(r, a, m); }
    return ((fn *)m[8])(r, x, m);
}

// Jumps to labels whose addresses are kept in memory, as in an interpreter. The code computes the
// addresses, because these test modules have no relocations for a constant table.
#define LABEL(l) ({ void *p = &&l; __asm__("" : "+r"(p)); p; })
u64 s_labels(u64 x, u64 a, u64 *m) {
    void *volatile to[] = { LABEL(done), LABEL(add), LABEL(multiply), LABEL(mix) };
    u64 r = a;
    goto *to[x & 3];
add: r += m[1]; x >>= 2; goto *to[x & 3];
multiply: r *= m[5] | 1; x >>= 2; goto *to[x & 3];
mix: r ^= r >> 7 ^ m[6]; x >>= 2; goto *to[x & 3];
done: return r;
}
