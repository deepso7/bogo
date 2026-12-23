// Doubles, floats, conversions, and loops the compiler turns into vectors.
#include "rt.h"
#define KEEP __attribute__((noinline))
#define N 48
static double a[N][N], b[N][N], c[N][N];
static float x[4096], y[4096];
static s16 left[2048], right[2048];
static u8 image[4096], other[4096];

KEEP static void multiply(void) {
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) {
        double s = 0;
        for (int k = 0; k < N; k++) s += a[i][k] * b[k][j];
        c[i][j] = s;
    }
}

struct body { double p[3], v[3], m; };
static struct body sky[5];
KEEP static void step(double dt) {
    for (int i = 0; i < 5; i++) for (int j = i + 1; j < 5; j++) {
        double d[3], r = 0.01;
        for (int k = 0; k < 3; k++) { d[k] = sky[i].p[k] - sky[j].p[k]; r += d[k] * d[k]; }
        double f = dt / (r * __builtin_sqrt(r));
        for (int k = 0; k < 3; k++) { sky[i].v[k] -= d[k] * sky[j].m * f; sky[j].v[k] += d[k] * sky[i].m * f; }
    }
    for (int i = 0; i < 5; i++) for (int k = 0; k < 3; k++) sky[i].p[k] += dt * sky[i].v[k];
}

KEEP static u32 mandelbrot(void) {
    u32 total = 0;
    for (int i = 0; i < 64; i++) for (int j = 0; j < 64; j++) {
        float cr = j / 24.0f - 2, ci = i / 32.0f - 1, zr = 0, zi = 0;
        int n = 0;
        while (n < 200 && zr * zr + zi * zi <= 4) { float t = zr * zr - zi * zi + cr; zi = 2 * zr * zi + ci; zr = t; n++; }
        total = total * 31 + n;
    }
    return total;
}

KEEP static float saxpy(float k) {
    for (int i = 0; i < 4096; i++) y[i] = x[i] * k + y[i];
    float m = -1e30f;
    for (int i = 0; i < 4096; i++) m = y[i] > m ? y[i] : m;
    return m;
}
KEEP static int dot(void) { int s = 0; for (int i = 0; i < 2048; i++) s += left[i] * right[i]; return s; }
KEEP static int distance(void) { int s = 0; for (int i = 0; i < 4096; i++) { int d = image[i] - other[i]; s += d < 0 ? -d : d; } return s; }
KEEP static void blend(void) { for (int i = 0; i < 4096; i++) image[i] = (image[i] * 3 + other[i] * 5 + 4) >> 3; }

// Every ordered and unordered comparison, with NaN among the values.
KEEP static u32 compare(double p, double q) {
    u32 r = 0;
    if (p < q) r |= 1;
    if (p <= q) r |= 2;
    if (p > q) r |= 4;
    if (p >= q) r |= 8;
    if (p == q) r |= 16;
    if (p != q) r |= 32;
    if (__builtin_isunordered(p, q)) r |= 64;
    return r;
}
KEEP static s64 convert(double v) { return (s64)v ^ (int)(float)v ^ (u32)(s64)v; }

int run(void) {
    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) { a[i][j] = next() / 1e9; b[i][j] = (int)next() / 3e8 - 1; }
    multiply();
    double s = 0;
    for (int i = 0; i < N; i++) s += c[i][i] - c[i][N - 1 - i];
    show("matrix", bits(s));
    for (int i = 0; i < 5; i++) { sky[i].m = 1 + i; for (int k = 0; k < 3; k++) { sky[i].p[k] = next() / 4e8; sky[i].v[k] = 0; } }
    for (int i = 0; i < 2000; i++) step(0.001);
    for (int i = 0; i < 5; i++) show("body", bits(sky[i].p[i % 3]));
    show("mandelbrot", mandelbrot());
    for (int i = 0; i < 4096; i++) { x[i] = (float)next() / 1e6f; y[i] = i; image[i] = next(); other[i] = next(); }
    for (int i = 0; i < 2048; i++) { left[i] = next(); right[i] = next(); }
    show("saxpy", bits(saxpy(0.37f)));
    show("dot", dot());
    show("distance", distance());
    blend();
    show("blend", distance());
    static const double some[] = { 0, -0.0, 1, 1.5, -2, 1e300, -1e300, 0x1p31, -0x1p31, 0x1p-1060, __builtin_nan(""), __builtin_inf(), -__builtin_inf() };
    u64 h = 0;
    for (int i = 0; i < 13; i++) for (int j = 0; j < 13; j++) h = h * 131 + compare(some[i], some[j]);
    show("compare", h);
    for (int i = 0; i < 10; i++) h = h * 131 + convert(some[i] / 1e282) + convert(some[i] > 1e200 || some[i] < -1e200 ? 3.99 : some[i]);
    show("convert", h);
    return 7;
}
