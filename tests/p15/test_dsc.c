/* EA2OY fork - DSC receiver: calls made here by the rules of ITU-R M.493 (own encoder), with noise, off frequency and fades. GPLv3. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsc.h"

static int fails;
static uint64_t rs = 88172645463325252ull;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (double)(rs >> 11) / 9007199254740992.0; }
static double gauss(void) { return sqrt(-2.0 * log(rnd() + 1e-300)) * cos(6.283185307179586 * rnd()); }

static dsc_message_t got[8];
static int ngot;
static void heard(const dsc_message_t* m, void* u) { (void)u; if (ngot < 8) { got[ngot++] = *m; } }

static uint64_t mem[5120];
static dsc_decoder_t* d;
static double ph;
static float buf[8];
static int nb;

static void sample(double v)
{
    buf[nb++] = (float)(v * 500.0);
    if (nb < 8) { return; }
    nb = 0;
    dsc_decoder_isr(d, buf, 8);
    static int k;
    if (++k % 40 == 0) { while (dsc_decoder_step(d) > 0) { } }
}
static void noise(double sec) { for (int i = 0; i < (int)(sec * 12000); i++) { sample(gauss()); } }

static void character(int v, double centre, double amp)     /* 7 bits LSB first, then the number of zeros in three. 1: low tone */
{
    int zeros = 7, b[10];
    for (int k = 0; k < 7; k++) { b[k] = v >> k & 1; zeros -= b[k]; }
    for (int k = 0; k < 3; k++) { b[7 + k] = zeros >> (2 - k) & 1; }
    for (int k = 0; k < 10; k++) {
        for (int i = 0; i < 120; i++) {
            ph += 6.283185307179586 * (centre + (b[k] ? -85.0 : 85.0)) / 12000.0;
            sample(amp * sin(ph) + gauss());
        }
    }
}

/* msg: from the format (once) to the end of sequence; the format goes twice, then the check */
static void call(const int* msg, int n, double centre, double snr_db, int hole)
{
    int s[80], k = 0, x = 0;
    s[k++] = msg[0];
    for (int i = 0; i < n; i++) { s[k++] = msg[i]; x ^= msg[i]; }
    s[k++] = x; s[k++] = msg[n - 1]; s[k++] = msg[n - 1];
    const double amp = sqrt(2.0 * 2500.0 / 6000.0) * pow(10.0, snr_db / 20.0);
    for (int i = 0; i < 100; i++) { ph += 6.283185307179586 * (centre + (i / 10 & 1 ? -85.0 : 85.0)) / 12000.0; }
    for (int i = 0; i < 6 + k; i++) {
        const int j = i - 8, bad = hole && i >= 20 && i < 20 + hole;
        character(i < 6 ? 125 : s[i - 6], centre, bad ? 0.0 : amp);
        character(j < 0 ? 111 - i : s[j], centre, bad ? 0.0 : amp);
    }
}

static void check(const char* name, const int* msg0, int n, double off, double snr, int hole, int times, int least, uint32_t ch, const char* const* want)
{
    int ok = 0, wrong = 0;
    char l[DSC_LINES][39] = { { 0 } };
    uint32_t cls = 9, k = 0;
    for (int t = 0; t < times; t++) {
        int msg[40];
        memcpy(msg, msg0, (size_t)n * sizeof *msg);
        for (int j = 1; j < 6 && t; j++) { msg[j] = (int)(rnd() * 100.0); }      /* the same call twice in 30 s is shown once */
        ngot = 0;
        noise(0.7);
        call(msg, n, 1700.0 + off, snr, hole);
        noise(4.5);
        for (int i = 0; i < ngot; i++) {
            if (!got[i].verified) { continue; }
            if (got[i].n != n + 2 || got[i].sym[0] != msg[0]) { wrong++; continue; }
            int same = 1;
            for (int j = 0; j < n; j++) { same &= got[i].sym[j + 1] == msg[j]; }
            if (same) { ok++; if (t == 0) k = Dsc_Text(&got[i], ch, l, &cls); } else { wrong++; }
        }
    }
    printf("%-10s %5.0f Hz %4.0f dB: %d/%d verified, %d wrong\n", name, off, snr, ok, times, wrong);
    for (uint32_t i = 0; i < k; i++) { printf("    %s\n", l[i]); }
    if (ok < least || ok > times || wrong) { printf("FAIL %s\n", name); fails++; }
    for (uint32_t i = 0; want && want[i]; i++) { if (i >= k || strcmp(want[i], l[i])) { printf("FAIL text %u: \"%s\"\n", i, want[i]); fails++; } }
}

int main(void)
{
    /* distress: ship 224123456, fire, 43 21 N 008 24 W at 12:34 UTC, follows by voice */
    static const int sos[] = { 112, 22, 41, 23, 45, 60, 100, 14, 32, 10, 8, 24, 12, 34, 100, 127 };
    /* individual call to coast 002241022 from ship 227006760, safety, test */
    static const int test[] = { 120, 0, 22, 41, 2, 20, 108, 22, 70, 6, 76, 0, 118, 126, 126, 126, 126, 126, 126, 126, 117 };
    /* routine, to a ship, voice on 8291.0 / 8291.0 */
    static const int voice[] = { 120, 21, 12, 34, 56, 70, 100, 0, 22, 41, 2, 20, 109, 126, 8, 29, 10, 8, 29, 10, 117 };
    static const char* const t_sos[] = { "SOCORRO: INCENDIO O EXPLOSION", "DE BARCO 224123456 ESPANA", "EN 43 21'N 008 24'W  12:34 UTC", "SIGUE POR VOZ EN 8291.0 kHz", 0 };
    static const char* const t_test[] = { "SEGURIDAD: PRUEBA", "DE BARCO 227006760 FRANCIA", "A COSTERA 002241022 ESPANA", 0 };
    static const char* const t_voice[] = { "RUTINA: LLAMADA PARA VOZ", "DE COSTERA 002241022 ESPANA", "A BARCO 211234567 ALEMANIA", "EN 8291.0 kHz", 0 };
    printf("memory %u bytes\n", (unsigned)dsc_decoder_bytes());
    if (dsc_decoder_bytes() > sizeof mem) { printf("FAIL memory\n"); return 1; }
    d = dsc_decoder_init(mem, 1700.0f, heard, 0);
    check("distress", sos, 16, 0, 10, 0, 2, 2, 8414500u, t_sos);
    check("test", test, 21, 0, 10, 0, 2, 2, 2187500u, t_test);
    check("voice", voice, 21, 0, 10, 0, 2, 2, 8414500u, t_voice);
    check("off freq", test, 21, 47, 5, 0, 4, 4, 0, 0);
    check("off freq", test, 21, -45, 5, 0, 4, 4, 0, 0);
    check("weak", test, 21, 0, 0, 0, 10, 9, 0, 0);
    check("weak", test, 21, 0, -3, 0, 10, 5, 0, 0);
    check("weak", test, 21, 0, -6, 0, 10, 0, 0, 0);
    check("fade", test, 21, 0, 8, 2, 4, 4, 0, 0);
    ngot = 0;
    noise(200.0);
    dsc_decoder_flush(d);
    int v = 0;
    for (int i = 0; i < ngot; i++) { v += got[i].verified; }
    printf("noise 200 s: %d calls, %d verified\n", ngot, v);
    if (v || ngot > 1) { printf("FAIL noise\n"); fails++; }
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
