// Jumps that must be refused: nothing shows how far the table goes, or where a pointer leads.
typedef unsigned long u64;
#define CASES case 0: r += a; break; case 1: r ^= m[1]; break; case 2: r = m[2]; break; case 3: m[3] = r; break; case 4: r <<= 3; break; case 5: r -= 9; break; \
    case 6: r *= a; break; case 7: r = ~r; break; case 8: r >>= 1; break; case 9: r |= m[4]; break; case 10: r &= a; break; case 11: r += 1; break; case 12: m[1] = 0; break;

u64 s_no_default(u64 x, u64 a, u64 *m) { u64 r = a * 3; switch (x) { CASES default: __builtin_unreachable(); } return r; }
// The compiler knows the remainder is small and drops the check. The code alone doesn't show it.
u64 s_remainder(u64 x, u64 a, u64 *m) { u64 r = a * 3; switch ((unsigned)x % 13) { CASES } return r; }
u64 s_labels(u64 x, u64 a, u64 *m) {
    void *const to[] = { &&one, &&two, &&three };
    void *volatile *box = (void *volatile *)m;
    box[0] = to[0]; box[1] = to[1]; box[2] = to[2];
    goto *box[x % 3];
one: return a + 1;
two: return a * m[5];
three: return a ^ m[6];
}
