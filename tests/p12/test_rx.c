/* JTTY receiver and transmitter on the PC.
 *   test_rx wav FILE...            decode 12 kHz mono files
 *   test_rx syn SNR F0 N TEXT      N messages from our own transmitter in noise; prints how many arrive whole
 *   test_rx noise SECONDS          only noise: false messages and candidate rate */
#include "jtty.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t s_rng = 1u;
static double rnd(void) { s_rng = s_rng * 1664525u + 1013904223u; return ((s_rng >> 8) + 0.5) / 16777216.0; }
static double gauss(void) { return sqrt(-2.0 * log(rnd())) * cos(6.283185307 * rnd()); }

static int16_t s_m1[17000];
static uint64_t s_m2[8000];
static double s_now;

static void feed(const float* x, int n, int print)
{
    for (int i = 0; i + 96 <= n; i += 96) {
        for (int k = 0; k < 96; k += 8) { Jtty_IsrRx12k(x + i + k, 8); }
        s_now += 96 / 12000.0;
        Jtty_Step((uint32_t)s_now);
        Jtty_Step((uint32_t)s_now);
    }
    (void)print;
}

static void show(void)
{
    for (int i = 0; i < Jtty_LineCount(); i++) {
        const jtty_line_t* l = Jtty_Line(i);
        printf("%4us %+3d %4u %c %s\n", (unsigned)l->utc_s, l->snr, l->hz, l->open ? '.' : ' ', l->text);
    }
}

static void start(void)
{
    if (!Jtty_Start(s_m1, sizeof(s_m1), s_m2, sizeof(s_m2), NULL)) { printf("no memory: %u\n", (unsigned)Jtty_Mem2Needed()); exit(2); }
}

int main(int argc, char** argv)
{
    static float x[12000 * 40];
    jtty_stats_t st;
    if (argc > 2 && !strcmp(argv[1], "wav")) {
        for (int a = 2; a < argc; a++) {
            FILE* f = fopen(argv[a], "rb");
            if (!f) { return 2; }
            static int16_t b[12000 * 40];
            fseek(f, 44, SEEK_SET);
            int n = (int)fread(b, 2, 12000 * 38, f);
            fclose(f);
            for (int i = 0; i < n; i++) { x[i] = b[i] * 0.25f; }
            memset(x + n, 0, 12000 * 2 * sizeof(float));
            start(); s_now = 0;
            feed(x, n + 24000, 1);
            Jtty_GetStats(&st);
            printf("## %s frames %u tried %u\n", argv[a], (unsigned)st.frames, (unsigned)st.tried);
            show();
        }
        return 0;
    }
    if (argc > 5 && !strcmp(argv[1], "syn")) {
        const double snr = atof(argv[2]);
        const int f0 = atoi(argv[3]), total = atoi(argv[4]);
        int ok = 0, extra = 0;
        double rep = 0;
        for (int k = 0; k < total; k++) {
            s_rng = 1000u + (uint32_t)k * 7919u;
            start(); s_now = 0;
            const int lead = 6000 + (int)(rnd() * 4000), hz = f0 + (int)(rnd() * 31);
            if (!Jtty_TxPrepare(argv[5], JTTY_PROF_NONE, (uint16_t)hz) || !Jtty_TxStart()) { return 3; }
            int n = 0;
            for (int i = 0; i < lead; i++) { x[n++] = 0; }
            while (Jtty_TxActive()) {
                x[n++] = Jtty_IsrTxSample48k();
                for (int i = 0; i < 3; i++) { Jtty_IsrTxSample48k(); }
            }
            for (int i = 0; i < 14000; i++) { x[n++] = 0; }
            const double amp = 1000.0, sg = amp / sqrt(2.0) * sqrt(6000.0 / 2500.0) * pow(10, -snr / 20);
            const double scale = fmin(1.0, 6000.0 / sg);
            for (int i = 0; i < n; i++) { x[i] = (float)((x[i] / 16000.0 * amp + sg * gauss()) * scale * 0.25); }
            feed(x, n, 0);
            int hit = 0;
            for (int i = 0; i < Jtty_LineCount(); i++) {
                const jtty_line_t* l = Jtty_Line(i);
                char t[90];
                strcpy(t, l->text);
                for (int q = (int)strlen(t); q > 0 && t[q - 1] == ' '; q--) { t[q - 1] = 0; }
                if (!strcmp(t, argv[5]) && abs(l->hz - hz) <= 6) { hit = 1; rep += l->snr; } else { extra++; }
            }
            ok += hit;
        }
        printf("syn %+5.1f dB  %3d/%d whole, report %+.1f, other lines %d\n", snr, ok, total, ok ? rep / ok : 0.0, extra);
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "noise")) {
        const int secs = atoi(argv[2]);
        start(); s_now = 0;
        uint32_t last = 0;
        int lines = 0;
        s_rng = argc > 3 ? (uint32_t)atoi(argv[3]) : 5u;
        for (int s = 0; s < secs; s++) {
            for (int i = 0; i < 12000; i++) { x[i] = (float)(750.0 * gauss()); }
            feed(x, 12000, 0);
            for (int i = 0; i < Jtty_LineCount(); i++) {
                const jtty_line_t* l = Jtty_Line(i);
                if (l->id > last) { last = l->id; lines++; printf("  false: %s\n", l->text); }
            }
        }
        Jtty_GetStats(&st);
        printf("noise %d s: %d false lines, %.1f candidates/s decoded, dropped %u\n", secs, lines, (double)st.tried / secs, (unsigned)st.dropped);
        return 0;
    }
    return 1;
}
