// Sorting, hashing and compression: byte loads, table lookups, unpredictable branches.
#include "rt.h"
#define KEEP __attribute__((noinline))
#define COUNT 20000
static u32 list[COUNT], spare[COUNT];
static u8 plain[60000], packed[80000], back[60000];

typedef int (*order)(const void *, const void *);
static int up(const void *a, const void *b) { u32 x = *(u32 *)a, y = *(u32 *)b; return x < y ? -1 : x > y; }
static int low_byte(const void *a, const void *b) { u32 x = *(u32 *)a, y = *(u32 *)b; return (x & 255) != (y & 255) ? (int)(x & 255) - (int)(y & 255) : up(a, b); }
KEEP static void quick(u32 *v, int n, order f) {
    while (n > 1) {
        u32 p = v[n / 2];
        int i = 0, j = n - 1;
        while (i <= j) {
            while (f(&v[i], &p) < 0) i++;
            while (f(&v[j], &p) > 0) j--;
            if (i <= j) { u32 t = v[i]; v[i++] = v[j]; v[j--] = t; }
        }
        quick(v, j + 1, f);
        v += i; n -= i;
    }
}
KEEP static void radix(void) {
    for (int s = 0; s < 32; s += 8) {
        u32 at[257] = { 0 };
        for (int i = 0; i < COUNT; i++) at[(list[i] >> s & 255) + 1]++;
        for (int i = 0; i < 256; i++) at[i + 1] += at[i];
        for (int i = 0; i < COUNT; i++) spare[at[list[i] >> s & 255]++] = list[i];
        for (int i = 0; i < COUNT; i++) list[i] = spare[i];
    }
}

static u32 crc_table[256];
KEEP static u32 crc(const u8 *p, u32 n) { u32 c = ~0u; while (n--) c = c >> 8 ^ crc_table[(c ^ *p++) & 255]; return ~c; }

static u32 K[64];
#define R(v, n) ((v) >> (n) | (v) << (32 - (n)))
KEEP static void sha(u32 *h, const u8 *p) {
    u32 w[64], s[8];
    for (int i = 0; i < 16; i++) w[i] = (u32)p[i * 4] << 24 | p[i * 4 + 1] << 16 | p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ w[i - 15] >> 3) + (R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ w[i - 2] >> 10);
    for (int i = 0; i < 8; i++) s[i] = h[i];
    for (int i = 0; i < 64; i++) {
        u32 t = s[7] + (R(s[4], 6) ^ R(s[4], 11) ^ R(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        u32 q = (R(s[0], 2) ^ R(s[0], 13) ^ R(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + t; s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = t + q;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
}

// A small LZ77: a literal is 0 and a byte, a match is its length and a 16-bit distance.
KEEP static u32 squeeze(const u8 *in, u32 n, u8 *out) {
    static int heads[4096];
    for (int i = 0; i < 4096; i++) heads[i] = -1;
    u32 o = 0;
    for (u32 i = 0; i < n;) {
        u32 best = 0, from = 0;
        if (i + 3 < n) {
            u32 k = (in[i] | in[i + 1] << 8 | in[i + 2] << 16) * 2654435761u >> 20;
            int h = heads[k];
            heads[k] = i;
            if (h >= 0 && i - h < 65536) { while (best < 255 && i + best < n && in[h + best] == in[i + best]) best++; from = i - h; }
        }
        if (best >= 4) { out[o++] = best; out[o++] = from; out[o++] = from >> 8; i += best; } else { out[o++] = 0; out[o++] = in[i++]; }
    }
    return o;
}
KEEP static u32 expand(const u8 *in, u32 n, u8 *out) {
    u32 o = 0;
    for (u32 i = 0; i < n;) {
        u32 len = in[i++];
        if (!len) { out[o++] = in[i++]; continue; }
        u32 d = in[i] | in[i + 1] << 8;
        i += 2;
        while (len--) { out[o] = out[o - d]; o++; }
    }
    return o;
}

int run(void) {
    for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); crc_table[i] = c; }
    for (int i = 0; i < COUNT; i++) list[i] = next();
    quick(list, COUNT, low_byte);
    show("by low byte", crc((u8 *)list, sizeof list));
    quick(list, COUNT, up);
    show("quick", crc((u8 *)list, sizeof list));
    for (int i = 0; i < COUNT; i++) list[i] = next();
    radix();
    int sorted = 1;
    for (int i = 1; i < COUNT; i++) sorted &= list[i - 1] <= list[i];
    show("radix", crc((u8 *)list, sizeof list) + sorted);
    for (int i = 0; i < 64; i++) K[i] = next();
    for (u32 i = 0; i < sizeof plain; i++) plain[i] = i % 97 < 60 ? "the quick brown fox jumps over"[(i * 7 + i / 300) % 30] : next() >> 27;
    u32 h[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    for (u32 i = 0; i + 64 <= sizeof plain; i += 64) sha(h, plain + i);
    show("hash", (u64)h[0] << 32 | h[7]);
    u32 n = squeeze(plain, sizeof plain, packed), m = expand(packed, n, back);
    show("packed", (u64)n << 32 | crc(packed, n));
    show("unpacked", (u64)m << 32 | (crc(back, m) == crc(plain, sizeof plain)));
    return 0;
}
