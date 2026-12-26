/* EA2OY fork - WSPR receiver: weak signals, late and early starts, drift, eight at once, noise alone, a slot started late. GPLv3. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wspr.h"
#include "wspr_rx.h"

#define FS 12000
#define N  (FS * 120)
static int fails;
static double y[N];
static uint64_t rs;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (double)(rs >> 11) / 9007199254740992.0; }
static double gauss(void) { return sqrt(-2.0 * log(rnd() + 1e-300)) * cos(6.283185307179586 * rnd()); }

typedef struct { const char *call, *grid; int dbm; double hz, snr, dt, drift; } Sig;

static void add(const Sig* s)       /* noise: 1 in FS / 2, so 2500 Hz hold 2500 / 6000 of it */
{
    uint8_t sy[WSPR_SYMBOL_COUNT];
    if (!Wspr_Encode(s->call, s->grid, s->dbm, sy)) { printf("FAIL encode %s\n", s->call); fails++; return; }
    double ph = 0.0;
    const double amp = sqrt(2.0 * 2500.0 / 6000.0) * pow(10.0, s->snr / 20.0);
    const int a = (int)((1.0 + s->dt) * FS), len = 162 * 8192;
    for (int i = 0; i < len; i++) {
        ph += (s->hz + (sy[i / 8192] - 1.5) * FS / 8192.0 + s->drift * ((double)i / len - 0.5)) / FS;
        if (a + i >= 0 && a + i < N) { y[a + i] += amp * sin(6.283185307179586 * ph); }
    }
}

static uint64_t blk_a[5120], blk_b[4096];
static uint32_t pieces;
static uint32_t clk(void) { return 100000u * pieces++; }

static int run(double level, uint32_t late_ms, uint64_t seed, WsprSpot* out)
{
    rs = seed * 0x9E3779B97F4A7C15ull + 1u;
    if (!WsprRx_Init(blk_a, sizeof blk_a, blk_b, sizeof blk_b)) { printf("FAIL memory\n"); exit(1); }
    WsprRx_Begin(late_ms);
    for (int i = (int)(late_ms * 12u); i + 8 <= N; i += 8) {
        float x[8];
        for (int k = 0; k < 8; k++) { x[k] = (float)((y[i + k] + gauss()) * level); }
        WsprRx_IsrRx12k(x, 8);
    }
    if (WsprRx_State() != WSPR_RX_FULL) { printf("FAIL state %d\n", (int)WsprRx_State()); fails++; return 0; }
    int n = 0;
    WsprRx_Decode();
    while (WsprRx_State() == WSPR_RX_DECODING) { if (WsprRx_Step(1u, clk, &out[n]) && n < 39) { n++; } }
    memset(y, 0, sizeof y);
    return n;
}

static void one(const char* name, Sig s, uint32_t late_ms, int times, int least)
{
    int ok = 0, more = 0;
    WsprSpot o[40], l = { 0 };
    for (int v = 0; v < times; v++) {
        Sig t = s;
        t.hz = s.hz + 17.3 * v;
        add(&t);
        const int n = run(v & 1 ? 0.001 : 700.0, late_ms, 10u + (unsigned)v, o);
        for (int i = 0; i < n; i++) {
            if (!strcmp(o[i].call, s.call) && !strcmp(o[i].grid, s.grid) && o[i].dbm == s.dbm) {
                ok++; l = o[i];
                if (fabs(l.hz10 / 10.0 + 1500.0 - t.hz) > 0.4 || abs(l.dt10 - (int)(10 * s.dt)) > 2 || fabs(l.snr - s.snr) > 3) {
                    printf("FAIL %s: %.1f Hz, dt %d, %d dB\n", name, l.hz10 / 10.0 + 1500.0, l.dt10, l.snr); fails++;
                }
            } else { more++; printf("  false: %s %s %d\n", o[i].call, o[i].grid, o[i].dbm); }
        }
    }
    printf("%-8s %5.1f dB: %d/%d  (SNR %d, dt %d, drift %d)\n", name, s.snr, ok, times, l.snr, l.dt10, l.drift);
    if (ok < least || more) { printf("FAIL %s\n", name); fails++; }
}

int main(void)
{
    const Sig e = { "EA2OY", "IN91", 37, 1430.0, 0, 0, 0 };
    Sig s = e;
    WsprSpot o[40];
    (void)s; (void)o;
#if PART == 1
    s.snr = -10; one("normal", s, 0, 2, 2);
    s.snr = -24; one("weak", s, 0, 8, 8);
    s.snr = -26; one("weak", s, 0, 8, 6);
    s.snr = -28; one("weak", s, 0, 8, 2);
#elif PART == 2
    s = e; s.snr = -20; s.dt = 2.0; one("late", s, 0, 2, 2);
    s.dt = -1.0; one("early", s, 0, 2, 2);
    s.dt = 0; s.drift = 3; one("drift", s, 0, 2, 2);
    s.drift = -2; one("drift", s, 0, 2, 2);
    s.drift = 0; s.snr = -22; one("busy 8 s", s, 8000, 4, 3);
    const Sig w = { "W1AW", "FN31", 60, 1420, -20, 0, 0 }, c = { "9A1CC", "JN75", 0, 1590, -20, 0, 0 };
    one("other", w, 0, 1, 1); one("other", c, 0, 1, 1);
#else
    static const Sig L[8] = {
        { "EA2OY", "IN91", 37, 1412, -10, 0, 0 }, { "K1ABC", "FN42", 33, 1433.3, -18, .7, 1 }, { "G4XYZ", "IO91", 23, 1460, -22, -.7, 0 },
        { "DL1AA", "JO62", 30, 1481.7, -5, 0, 1 }, { "VK3QQ", "QF22", 37, 1502, -24, .7, 0 }, { "JA1AAA", "PM95", 40, 1523, -15, -.7, 1 },
        { "LU1DZ", "GF05", 20, 1550, -20, 0, 0 }, { "F5ZZ", "JN18", 10, 1580, 0, .7, 1 } };
    for (int i = 0; i < 8; i++) { add(&L[i]); }
    int n = run(700.0, 0, 77, o), got = 0;
    for (int i = 0; i < n; i++) { for (int k = 0; k < 8; k++) { got += !strcmp(o[i].call, L[k].call) && !strcmp(o[i].grid, L[k].grid); } }
    printf("eight at once: %d of %d read, pieces %u\n", got, n, pieces);
    if (got != 8 || n != 8) { printf("FAIL eight\n"); fails++; }
    for (unsigned k = 0; k < 8u; k++) {
        pieces = 0;
        n = run(700.0, 0, 500u + k, o);
        if (n) { printf("FAIL noise %u: %s\n", k, o[0].call); fails++; }
    }
    printf("noise alone: pieces %u\n", pieces);
#endif
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
