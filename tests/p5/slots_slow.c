/* EA2OY P5: consecutive FT8 slots on a slow processor. The recordings are played one after another without a pause; the clock
 * runs K times as fast as this computer, as if the modem ran on a processor K times slower, and only a share of it is for
 * the modem. Shows what isolated recordings cannot: slots lost or cut because the one before is still being decoded, and
 * how late the answer comes. slots_slow [-fine] [-slow K] [-share PCT] [-call C] [-dx C] a.wav b.wav ...   GPLv3. */
#define main wav_main
#include "test_wav.c"
#undef main

static double s_slow = 50.0;
static uint32_t slow_us(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint32_t)(uint64_t)((double)now.QuadPart * 1e6 / (double)g_qpc_freq.QuadPart * s_slow);
}

int main(int argc, char** argv)
{
    const char *my = NULL, *dx = NULL, *files[256];
    int nf = 0, share = 50;
    QueryPerformanceFrequency(&g_qpc_freq);
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "-fine")) Ftx_SetFine(true);
        else if (!strcmp(argv[i], "-slow")) s_slow = atof(argv[++i]);
        else if (!strcmp(argv[i], "-share")) share = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-call")) my = argv[++i];
        else if (!strcmp(argv[i], "-dx")) dx = argv[++i];
        else if (nf < 256) files[nf++] = argv[i];
    }
    static uint64_t sram[40 * 1024 / 8], ccm[33 * 1024 / 8];       /* as the radio: 40 kB and the spectrum's arrays */
    Ftx_SetKnown(my, dx);
    Ftx_SetTimeSource(slow_us);
    if (!Ftx_StartEx(FTX_FT8, ccm, 32768, sram, sizeof(sram))) { puts("does not fit"); return 1; }

    float block[8];
    double behind = 0;                      /* audio time still to be delivered, samples */
    int cut = 0, late = 0, worst = 0, pending_max = 0, slots = 0;
    for (int f = 0; f <= nf; ++f)
    {
        float* x = NULL;
        int n = 0, fs = 0;
        if (f < nf && !load_wav_12k(files[f], &x, &n, &fs)) return 1;
        Ftx_SlotStart((uint32_t)f * 15u);
        const int total = f < nf ? 180000 : 24000;                 /* and 2 s more at the end */
        for (int pos = 0; pos < total;)
        {
            const uint32_t t0 = slow_us();
            const bool done = Ftx_Step(6000);
            const uint32_t us = slow_us() - t0;
            if (Ftx_RxPending() && pos > pending_max) pending_max = pos;
            if (done)
            {
                ftx_stats_t st;
                ftx_decode_t d[64];
                Ftx_GetStats(&st);
                const int k = Ftx_Decodes(d, 64);
                for (int i = 0; i < k; ++i)
                    printf("%06u %3d %5.2f %4u ~  %s\n", d[i].slot_utc_s, d[i].snr, d[i].dt_10ms * 0.01f, d[i].freq_hz, d[i].text);
                ++slots;
                cut += st.cut;
                late += st.first_block > 0;
                if (st.decode_ms > worst) worst = st.decode_ms;
            }
            behind += ((double)us * 100.0 / share + 200.0) * 0.012;  /* plus the rest of the main loop */
            for (; behind >= 8 && pos < total; behind -= 8, pos += 8)
            {
                for (int i = 0; i < 8; ++i) block[i] = pos + i < n ? x[pos + i] : 0.0f;
                Ftx_IsrRx12k(block, 8);
            }
        }
        free(x);
    }
    ftx_stats_t st;
    Ftx_GetStats(&st);
    fprintf(stderr, "# slots %d of %d, cut %d, begun late %d, overruns %u, slowest decode %d ms, answer ready at most %d ms into the next slot, mem %u\n",
            slots, nf, cut, late, st.overruns, worst, pending_max / 12, st.mem_used);
    return 0;
}
