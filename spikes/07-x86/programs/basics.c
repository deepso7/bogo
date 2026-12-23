// Integers, control flow, recursion, structs and function pointers.
#include "rt.h"
#define KEEP __attribute__((noinline))

KEEP static u32 fib(u32 n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
KEEP static u32 ackermann(u32 m, u32 n) { return m == 0 ? n + 1 : n == 0 ? ackermann(m - 1, 1) : ackermann(m - 1, ackermann(m, n - 1)); }

// A small machine: a dense switch, which becomes a jump table.
KEEP static s64 machine(const u8 *code, s64 a) {
    s64 stack[16], b = 1;
    int top = 0;
    for (;;) {
        switch (*code++) {
        case 0: return a ^ b;
        case 1: a += *code++; break;
        case 2: a = a * 3 - b; break;
        case 3: stack[top++ & 15] = a; break;
        case 4: a = stack[--top & 15]; break;
        case 5: { s64 t = a; a = b; b = t; break; }
        case 6: if (a & 1) code++; break;
        case 7: a = (s64)((u64)a << 3) | ((u64)a >> 61); break;
        case 8: a >>= 2; break;
        case 9: b ^= a; break;
        case 10: a = -a; break;
        case 11: a = (int)a / 7; break;
        case 12: b = a % 1000003; break;
        default: a ^= 0x5555; break;
        }
    }
}

struct shape { int kind; int w, h; s16 tag; u8 flags[3]; int (*area)(const struct shape *); };
static int box(const struct shape *s) { return s->w * s->h + s->tag; }
static int triangle(const struct shape *s) { return s->w * s->h / 2 - s->flags[1]; }
static int nothing(const struct shape *s) { return s->kind == 2 ? -1 : -2; }
static int (*const areas[])(const struct shape *) = { box, triangle, nothing };

KEEP static struct shape make(int i) {
    struct shape s = { i % 3, i * 7 % 31, i * 5 % 17, (s16)(i * 1001), { i, i >> 1, i >> 2 }, areas[i % 3] };
    return s;
}

struct node { struct node *left, *right; u32 key; };
static struct node pool[2000];
KEEP static struct node *insert(struct node *t, struct node *n) {
    if (!t) return n;
    if (n->key < t->key) t->left = insert(t->left, n); else t->right = insert(t->right, n);
    return t;
}
KEEP static u64 walk(const struct node *t, u64 h) { return t ? walk(t->right, (walk(t->left, h) ^ t->key) * 1099511628211ull) : h; }

// Narrow and mixed widths, carries, rotates, comparisons of every kind.
static u32 bits_set(u32 v) { u32 n = 0; for (; v; v &= v - 1) n++; return n; }
KEEP static u64 widths(u32 n) {
    u64 h = 14695981039346656037ull;
    u8 a = 3; s8 b = -5; u16 c = 777; s16 d = -999; u32 e = 1; int f = -1; s64 g = 1;
    unsigned __int128 wide = 1;
    for (u32 i = 0; i < n; i++) {
        u32 r = next();
        a = a * 5 + r; b = b - (r >> 3); c = (c << 3) | (c >> 13); d ^= r; e += a * c; f = f * 31 + d; g = g * f - e;
        wide = wide * g + r;
        if (a > 200) h ^= 1;
        if (b < -100) h += 7;
        if ((s8)a >= b) h = h << 7 | h >> 57;
        if (c <= (u16)d) h -= e;
        if (f > (int)e) h ^= g;
        if ((u64)g > h) h += c;
        h = (h ^ (u8)a ^ (u64)(u16)d) * 1099511628211ull;
        h += bits_set(e) + (e ? __builtin_ctz(e) : 40) + (g ? __builtin_clzll(g) : 70);
        h ^= __builtin_bswap32(e) + (u32)(g / (d | 1)) + e % (c | 1) + (u64)g % (r | 1);
        int t; h += __builtin_add_overflow(f, (int)r, &t); h ^= t;
        s64 q; h += __builtin_mul_overflow(g, (s64)f, &q); h ^= q;
    }
    return h ^ (u64)(wide >> 64);
}

int run(void) {
    show("fib", fib(24));
    show("ackermann", ackermann(2, 300));
    static const u8 code[] = { 1, 200, 2, 3, 7, 9, 5, 12, 6, 1, 99, 11, 9, 13, 2, 10, 8, 3, 4, 5, 6, 7, 2, 9, 77, 1, 3, 0 };
    s64 v = 5;
    for (int i = 0; i < 2000; i++) v = machine(code, v + i);
    show("machine", v);
    s64 sum = 0;
    for (int i = 0; i < 500; i++) { struct shape s = make(i); sum = sum * 3 + s.area(&s); }
    show("shapes", sum);
    struct node *root = 0;
    for (int i = 0; i < 2000; i++) { pool[i] = (struct node){ 0 }; pool[i].key = next(); root = insert(root, &pool[i]); }
    show("tree", walk(root, 1));
    show("widths", widths(20000));
    number(-1234567890123ll); put('\n');
    return 42;
}
