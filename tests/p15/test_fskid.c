/* EA2OY fork - SSTV: the callsign after the picture, from the transmitter to the receiver, and forced modes. GPLv3. */
#include "sstv.h"
#include "sstv_tx.h"
#include "fskid.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static uint64_t rs = 12345;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return ((double)(rs >> 11) + 0.5) / 9007199254740992.0; }
static double gauss(void) { return sqrt(-2.0 * log(rnd())) * cos(6.283185307179586 * rnd()); }

static uint16_t img[320 * 616];
static uint64_t block1[4096], block2[4096], txm[32];
static int rows;
static void line(void* c, uint16_t y, const uint16_t* p, uint16_t w) { (void)c; (void)y; (void)p; (void)w; rows++; }

/* one picture; shift: receiver off tune. Returns what the receiver shows after it */
static Sstv_Status_t picture(int mode, bool vis, const char* id, double snr_db, double shift)
{
    Sstv_TxOpts_t o;
    Sstv_Status_t st;
    memset(&o, 0, sizeof o);
    o.vis = vis; o.amp = 1.0f; o.first_anchor = -1.0f; o.id = id;
    CHECK(Sstv_TxStart(txm, sizeof txm, mode, img, Sstv_ModeHeight(mode), &o));
    const double sd = sqrt(2.0 * 0.5 / pow(10.0, snr_db / 10.0));       /* in 3 kHz */
    const uint32_t n = Sstv_TxFrameSamples() + 12000u;
    double a = 0.0, prev = 0.0;
    for (uint32_t i = 0; i < n; i += 8) {
        float x[8];
        Sstv_TxGen(x, 8);
        for (int k = 0; k < 8; k++) {
            if (shift != 0.0) {                                         /* image at the far side: good enough for a few Hz */
                a += 6.283185307179586 * shift / 12000.0;
                const double q = (x[k] - prev) / 0.9;                   /* rough quadrature */
                prev = x[k];
                x[k] = (float)(x[k] * cos(a) + q * sin(a));
            }
            x[k] += (float)(sd * gauss());
        }
        Sstv_IsrRx12k(x, 8);
        if ((i & 127u) == 0u) { Sstv_Step(1000000u); }
    }
    Sstv_Step(1000000u);
    Sstv_Status(&st);
    return st;
}

int main(void)
{
    for (int i = 0; i < 320 * 616; i++) { img[i] = (uint16_t)(i * 2654435761u >> 16); }
    CHECK(Sstv_WorkBytes() - SSTV_HIST_BYTES <= sizeof block1);
    printf("block 1: %u bytes, block 2: %u\n", (unsigned)(Sstv_WorkBytes() - SSTV_HIST_BYTES), (unsigned)SSTV_HIST_BYTES);
    CHECK(Sstv_StartSplit(block1, sizeof block1, block2, sizeof block2, line, 0));
    CHECK(!Sstv_StartSplit(block1, sizeof block1, block2, sizeof block2 - 8u, line, 0));

    Sstv_Status_t st = picture(SSTV_PD50, true, "EA2OY", 20.0, 0.0);
    printf("PD 50 20 dB: %d rows, \"%s\"\n", rows, st.id);
    CHECK(st.mode == SSTV_PD50 && rows == 256 && !strcmp(st.id, "EA2OY") && st.state == SSTV_ST_DONE);
    st = picture(SSTV_PD50, true, "", 20.0, 0.0);                       /* the next one sends no callsign: the old one goes */
    CHECK(st.id[0] == '\0' && st.image_id == 2u);
    st = picture(SSTV_MARTIN_M2, true, "EA8/DL1ABC/P", 5.0, 0.0);
    printf("Martin M2 5 dB: \"%s\"\n", st.id);
    CHECK(!strcmp(st.id, "EA8/DL1ABC/P"));

    CHECK(Sstv_ForceMode(SSTV_PD50));                                   /* a forced mode, without VIS */
    const uint32_t before = st.image_id;
    rows = 0;
    st = picture(SSTV_PD50, false, "K1ABC", 20.0, 0.0);
    printf("forced: %d rows, \"%s\", image %u\n", rows, st.id, (unsigned)(st.image_id - before));
    CHECK(rows >= 254 && !strcmp(st.id, "K1ABC") && st.image_id == before + 1u);

    /* the receiver of the callsign alone: weak, off tune, and only noise */
    static Fskid_t f;
    char out[FSKID_MAX + 1];
    static const double db[4] = { 5.0, 0.0, -3.0, -6.0 };
    for (int s = 0; s < 6; s++) {
        int ok = 0, wrong = 0;
        const double snr = s < 4 ? db[s] : 5.0, off = s == 4 ? 50.0 : s == 5 ? -50.0 : 0.0, sd = sqrt(1.0 / pow(10.0, snr / 10.0));
        for (int t = 0; t < 40; t++) {
            double p = 6.28 * rnd();
            const int n = (int)(Fskid_Ms("EA2OY") * 12.0f);
            Fskid_Begin(&f);
            for (int i = -3000; i < n + 3000; i++) {
                const double hz = i < 0 || i >= n ? 1500.0 : Fskid_Tone("EA2OY", (float)i / 12.0f);
                p += 6.283185307179586 * (hz + off) / 12000.0;
                if (Fskid_Hear(&f, (float)(cos(p) + sd * gauss()), out)) { if (!strcmp(out, "EA2OY")) { ok++; } else { wrong++; } break; }
            }
        }
        printf("callsign %4.0f dB %+3.0f Hz: %d/40, %d wrong\n", snr, off, ok, wrong);
        CHECK(!wrong && (s == 2 || s == 3 || ok >= 38));
    }
    int ghosts = 0;
    Fskid_Begin(&f);
    for (int i = 0; i < 12000 * 600; i++) { ghosts += Fskid_Hear(&f, (float)gauss(), out); }
    printf("10 min of noise: %d callsigns\n", ghosts);
    CHECK(ghosts <= 1);
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
