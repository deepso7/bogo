// What the test programs need instead of a C library. They import only three system functions.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed char s8;
typedef short s16;
typedef long long s64;

#ifdef _WIN32
#define IMPORT __declspec(dllimport)
#else
#define IMPORT
#endif
#ifndef REPEAT
#define REPEAT 1
#endif
IMPORT void *GetStdHandle(u32 which);
IMPORT int WriteFile(void *file, const void *bytes, u32 count, u32 *written, void *overlapped);
IMPORT __attribute__((noreturn)) void ExitProcess(u32 code);

#ifdef __clang__
int _fltused;
#else
void __main(void) {}
#endif

void *memset(void *to, int v, u64 n) { for (u64 i = 0; i < n; i++) ((volatile u8 *)to)[i] = v; return to; }
void *memcpy(void *to, const void *from, u64 n) { for (u64 i = 0; i < n; i++) ((volatile u8 *)to)[i] = ((const u8 *)from)[i]; return to; }

static char line[4096];
static u32 used;
static void flush(void) { u32 n; WriteFile(GetStdHandle(-11), line, used, &n, 0); used = 0; }
static void put(char c) { if (used == sizeof line) flush(); line[used++] = c; }
static void text(const char *s) { while (*s) put(*s++); }
static void hex(u64 v) { for (int i = 60; i >= 0; i -= 4) put("0123456789abcdef"[(v >> i) & 15]); }
static void number(s64 v) {
    char d[24];
    int n = 0;
    u64 u = v;
    if (v < 0) { put('-'); u = -u; }
    do d[n++] = '0' + u % 10; while (u /= 10);
    while (n) put(d[--n]);
}
static void show(const char *name, u64 v) { text(name); put(' '); hex(v); put('\n'); }
static u64 bits(double v) { u64 u; __builtin_memcpy(&u, &v, 8); return u; }
static u64 seed = 1;
static u32 next(void) { seed = seed * 6364136223846793005ull + 1442695040888963407ull; return seed >> 33; }

int run(void);
void start(void) { int code; for (int i = 0; i < REPEAT; i++) { used = 0; code = run(); } flush(); ExitProcess(code); }
