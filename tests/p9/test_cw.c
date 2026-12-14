/* EA2OY P9: host test of the cw2 decoder. Generates keyed tones at 12 kHz with noise, jitter and QSB. */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <time.h>
#include "testutil.h"
#include "../../mchf-eclipse/drivers/digimodes/common/digitext.h"
#include "../../mchf-eclipse/drivers/digimodes/cw2/cw2.h"

#define FS 12000

typedef struct { const char* tok; const char* pat; } Mdef;
static const Mdef tdef[] = {
    {"A",".-"},{"B","-..."},{"C","-.-."},{"D","-.."},{"E","."},{"F","..-."},{"G","--."},{"H","...."},{"I",".."},
    {"J",".---"},{"K","-.-"},{"L",".-.."},{"M","--"},{"N","-."},{"O","---"},{"P",".--."},{"Q","--.-"},{"R",".-."},
    {"S","..."},{"T","-"},{"U","..-"},{"V","...-"},{"W",".--"},{"X","-..-"},{"Y","-.--"},{"Z","--.."},
    {"0","-----"},{"1",".----"},{"2","..---"},{"3","...--"},{"4","....-"},{"5","....."},{"6","-...."},{"7","--..."},
    {"8","---.."},{"9","----."},{".",".-.-.-"},{",","--..--"},{"?","..--.."},{"/","-..-."},
    {"<AR>",".-.-."},{"<SK>","...-.-"},{"<BT>","-...-"},{"<KN>","-.--."}
};
#define NT ((int)(sizeof(tdef) / sizeof(tdef[0])))

static const char* pat_of(const char* tok)
{
    for (int i = 0; i < NT; i++) if (!strcmp(tdef[i].tok, tok)) return tdef[i].pat;
    return NULL;
}

/* build random text with ~nchars symbols; prosigns written as <XX> */
static void make_text(char* out, int nchars)
{
    static const char alnum[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    static const char* pros[] = { "<AR>", "<SK>", "<BT>", "<KN>" };
    strcpy(out, "VVV VVV VVV ");
    int n = 12;
    while (n < nchars)
    {
        int r = tu_int(100);
        if (r < 8) { strcat(out, pros[tu_int(4)]); n += 4; }
        else
        {
            int len = 2 + tu_int(4);
            for (int i = 0; i < len; i++) { size_t l = strlen(out); out[l] = alnum[tu_int(36)]; out[l + 1] = 0; n++; }
            if (tu_int(100) < 12) { const char* p = ".,?/"; size_t l = strlen(out); out[l] = p[tu_int(4)]; out[l + 1] = 0; n++; }
        }
        strcat(out, " "); n++;
    }
    size_t l = strlen(out);
    while (l && out[l - 1] == ' ') out[--l] = 0;
    strcat(out, " <AR>");
}

/* returns number of samples; buf must be large enough */
static size_t gen_cw(float* buf, size_t cap, const char* text, double wpm, double jitter, double tone,
                     double snr_db, int qsb, double lead_s, double tail_s)
{
    double dot = 1.2 / wpm * FS;
    size_t n = (size_t)(lead_s * FS);
    unsigned char* key = (unsigned char*)calloc(cap, 1);
    const char* p = text;
    #define ADD(state, units) do { double d_ = (units) * dot * (1.0 + jitter * (2.0 * tu_uni() - 1.0)); \
        size_t k_ = (size_t)(d_ + 0.5); for (size_t q_ = 0; q_ < k_ && n < cap - 1; q_++) key[n++] = (unsigned char)(state); } while (0)
    while (*p)
    {
        char tok[8]; int tl = 0;
        if (*p == '<') { while (*p && *p != '>' && tl < 6) tok[tl++] = *p++; if (*p == '>') tok[tl++] = *p++; }
        else tok[tl++] = *p++;
        tok[tl] = 0;
        if (!strcmp(tok, " ")) { ADD(0, 4.0); continue; }        /* + 3 of the previous char gap = 7 */
        const char* pat = pat_of(tok);
        if (!pat) continue;
        for (const char* e = pat; *e; e++)
        {
            ADD(1, *e == '-' ? 3.0 : 1.0);
            if (e[1]) ADD(0, 1.0);
        }
        ADD(0, 3.0);
    }
    size_t total = n + (size_t)(tail_s * FS);
    if (total > cap) total = cap;
    /* shape the keying with a ~5 ms raised cosine (moving average of 2 x 30 samples) */
    float* env = (float*)malloc(total * sizeof(float));
    for (size_t i = 0; i < total; i++) env[i] = key[i];
    for (int pass = 0; pass < 2; pass++)
    {
        double acc = 0; const int W = 30;
        float* tmp = (float*)malloc(total * sizeof(float));
        for (size_t i = 0; i < total; i++)
        {
            acc += env[i]; if (i >= (size_t)W) acc -= env[i - W];
            tmp[i] = (float)(acc / W);
        }
        memcpy(env, tmp, total * sizeof(float)); free(tmp);
    }
    double A = 0.5;
    double sigma = sqrt((A * A / 2.0) / pow(10.0, snr_db / 10.0) * (6000.0 / 500.0));
    double ph = 0.0, w = 2.0 * PI_D * tone / FS;
    for (size_t i = 0; i < total; i++)
    {
        double amp = A;
        if (qsb) amp *= 0.65 + 0.35 * sin(2.0 * PI_D * 0.25 * (double)i / FS);   /* 0.3 .. 1.0 */
        buf[i] = (float)(amp * env[i] * sin(ph) + sigma * tu_gauss());
        ph += w;
    }
    free(env); free(key);
    return total;
}

static int g_verbose;
typedef struct { double cer; double wpm_err; double lock_s; int errs, syms; } Res;

static Res run_one(const float* buf, size_t n, const char* full, const char* ref, double wpm)
{
    static char dec[8192];
    int dl = 0;
    Cw2_Init();
    DigiText_Clear();
    double lock_s = -1;
    for (size_t i = 0; i + 8 <= n; i += 8)
    {
        Cw2_IsrRx12k(buf + i, 8);
        if (((i / 8) & 7) == 7)
        {
            Cw2_Step(1000);
            char tmp[64]; int g = DigiText_Get(tmp, 64);
            for (int k = 0; k < g && dl < 8190; k++) dec[dl++] = tmp[k];
            if (lock_s < 0 && Cw2_IsLocked()) lock_s = (double)i / FS;
        }
    }
    for (int r = 0; r < 4; r++) Cw2_Step(1000);
    { char tmp[512]; int g = DigiText_Get(tmp, 512); for (int k = 0; k < g && dl < 8190; k++) dec[dl++] = tmp[k]; }
    dec[dl] = 0;
    static int rt[2048], dt[8192];
    int nr = tu_tokenize(ref, rt, 2048), nd = tu_tokenize(dec, dt, 8192);
    if (g_verbose) printf("FULL: %s\nDEC: %s\n  wpm=%.1f tone=%.0f snr=%.1f\n", full, dec, Cw2_Wpm(), Cw2_ToneHz(), Cw2_Snr());
    if (g_verbose) { extern void Cw2_DebugLevels(float*,float*,float*); float a,b,c; Cw2_DebugLevels(&a,&b,&c); printf("  sp=%.4f hi=%.4f dot=%.1f\n",a,b,c); }
    Res r;
    r.errs = tu_edit_semi(rt, nr, dt, nd);
    r.syms = nr;
    r.cer = (double)r.errs / nr;
    r.wpm_err = fabs((double)Cw2_Wpm() - wpm) / wpm;
    r.lock_s = lock_s;
    return r;
}

int main(int argc, char** argv)
{
    g_verbose = getenv("CW2_V") != NULL;
    if (argc > 1 && !strcmp(argv[1], "tune"))
    {
        /* tuning aid: tune <snr> <jitter> <qsb> */
        extern float cw2_tune[8]; for (int q = 0; q < 8 && 5 + q < argc; q++) cw2_tune[q] = (float)atof(argv[5 + q]);
        double snr = argc > 2 ? atof(argv[2]) : 3.0, jit = argc > 3 ? atof(argv[3]) : 0.0; int qs = argc > 4 ? atoi(argv[4]) : 0;
        const double w4[] = { 12, 18, 25, 35 }; const double tn[] = { 620, 700, 777, 840, 910 };
        size_t cap2 = (size_t)FS * 200; float* b2 = (float*)malloc(cap2 * sizeof(float)); double tot = 0;
        for (int wi = 0; wi < 4; wi++)
        {
            int e = 0, s = 0;
            for (int t = 0; t < 6; t++)
            {
                tu_seed((uint64_t)(77 + t * 31 + wi)); char text[1024]; make_text(text, 60);
                size_t n = gen_cw(b2, cap2, text, w4[wi], jit, tn[t % 5], snr, qs, 0.5, 1.5);
                Res r = run_one(b2, n, text, text + 12, w4[wi]); if (g_verbose && wi == 3) printf("  trial %d errs %d\n", t, r.errs); e += r.errs; s += r.syms;
            }
            printf("wpm %2.0f: CER %5.1f%%   ", w4[wi], 100.0 * e / s); tot += 100.0 * e / s;
        }
        printf(" mean %.1f\n", tot / 4); free(b2); return 0;
    }
    int quick = (argc > 1 && !strcmp(argv[1], "quick"));
    g_verbose = (argc > 2 && !strcmp(argv[2], "v"));
    const double wpms[] = { 12, 18, 25, 35 };
    const double snrs[] = { 10, 3, 0, -3 };
    const char* modes[] = { "machine", "jitter10", "jit+QSB" };
    const double tones[] = { 620, 700, 777, 840, 910 };
    int trials = quick ? 1 : 3;
    size_t cap = (size_t)FS * 240;
    float* buf = (float*)malloc(cap * sizeof(float));
    int fail = 0;

    printf("CW2 decoder test: CER = symbol errors / reference symbols (semi-global alignment, prosign = 1 symbol)\n");
    printf("SNR is in 500 Hz noise bandwidth, peak (unfaded) signal. Lead-in VVV VVV counted in the score.\n\n");
    printf("%-9s %4s %5s | %6s %7s %8s %7s\n", "mode", "WPM", "SNR", "syms", "CER%", "WPMerr%", "lock_s");
    for (int m = 0; m < 3; m++)
    for (int wi = 0; wi < 4; wi++)
    for (int si = 0; si < 4; si++)
    {
        int errs = 0, syms = 0; double we = 0, ls = 0; int nl = 0;
        for (int t = 0; t < trials; t++)
        {
            tu_seed((uint64_t)(1000 + m * 100 + wi * 10 + si + t * 7919));
            char text[1024]; make_text(text, quick ? 44 : 74);
            size_t n = gen_cw(buf, cap, text, wpms[wi], m ? 0.10 : 0.0, tones[(t + wi + si) % 5], snrs[si], m == 2, 0.5, 1.5);
            Res r = run_one(buf, n, text, text + 12, wpms[wi]);
            errs += r.errs; syms += r.syms; we += r.wpm_err;
            if (r.lock_s >= 0) { ls += r.lock_s; nl++; }
        }
        double cer = 100.0 * errs / syms;
        printf("%-9s %4.0f %+5.0f | %6d %7.2f %8.1f %7.2f\n", modes[m], wpms[wi], snrs[si], syms, cer, 100.0 * we / trials, nl ? ls / nl : -1.0);
        if (m == 0 && snrs[si] >= 3.0 && cer >= 2.0) { fail++; printf("   ^^^ target CER < 2%% missed\n"); }
    }

    /* CPU indicator: 60 s of audio */
    {
        tu_seed(5);
        char text[1024]; make_text(text, 160);
        size_t n = gen_cw(buf, cap, text, 20, 0.05, 700, 6, 0, 0.5, 0.5);
        while (n < (size_t)FS * 60) { memcpy(buf + n, buf, sizeof(float) * (n < cap - n ? n : cap - n)); n *= 2; if (n > cap) n = cap; if (n >= (size_t)FS * 60) break; }
        n = (size_t)FS * 60; if (n > cap) n = cap;
        Cw2_Init();
        clock_t t0 = clock();
        for (size_t i = 0; i + 8 <= n; i += 8) Cw2_IsrRx12k(buf + i, 8);
        clock_t t1 = clock();
        double isr_us = 1e6 * (double)(t1 - t0) / CLOCKS_PER_SEC / 60.0;
        t0 = clock();
        for (int k = 0; k < 60 * 100; k++) Cw2_Step(1000);
        t1 = clock();
        printf("\nCPU (PC, MSVC -O2): ISR %.0f us per second of audio (%.3f us/sample); Step %.0f us per second of audio\n",
               isr_us, isr_us / FS, 1e6 * (double)(t1 - t0) / CLOCKS_PER_SEC / 60.0);
    }
    free(buf);
    printf("\nCW2 RESULT: %s\n", fail ? "FAIL" : "PASS");
    return fail ? 1 : 0;
}
