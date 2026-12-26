/* Streaming WAV decoder harness using the production EA2OY P5 Ftx_* API. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "ftx.h"

static LARGE_INTEGER g_qpc_freq;

static uint32_t host_now_us(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (uint32_t)((now.QuadPart * 1000000LL) / g_qpc_freq.QuadPart);
}

static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t* p) { return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24)); }

static bool load_wav_12k(const char* path, float** out_samples, int* out_n, int* out_fs)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 44) { fclose(f); return false; }

    uint8_t* raw = (uint8_t*)malloc((size_t)sz);
    if (!raw || fread(raw, 1, (size_t)sz, f) != (size_t)sz)
    {
        free(raw);
        fclose(f);
        return false;
    }
    fclose(f);

    if (memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0)
    {
        free(raw);
        return false;
    }

    int channels = 0, fs = 0, bps = 0;
    const uint8_t* pcm = NULL;
    uint32_t pcm_bytes = 0;
    size_t pos = 12;
    while (pos + 8 <= (size_t)sz)
    {
        uint32_t csz = rd32(raw + pos + 4);
        if (pos + 8 + csz > (size_t)sz)
            csz = (uint32_t)((size_t)sz - (pos + 8));
        if (memcmp(raw + pos, "fmt ", 4) == 0 && csz >= 16)
        {
            uint16_t fmt = rd16(raw + pos + 8);
            channels = rd16(raw + pos + 10);
            fs = (int)rd32(raw + pos + 12);
            bps = rd16(raw + pos + 22);
            if (fmt != 1 || bps != 16 || channels < 1)
            {
                free(raw);
                return false;
            }
        }
        else if (memcmp(raw + pos, "data", 4) == 0)
        {
            pcm = raw + pos + 8;
            pcm_bytes = csz;
        }
        pos += 8 + csz + (csz & 1u);
    }

    if (!pcm || fs <= 0 || channels < 1)
    {
        free(raw);
        return false;
    }

    int n_in = (int)(pcm_bytes / (uint32_t)(2 * channels));
    if (fs == 12000)
    {
        float* buf = (float*)malloc(sizeof(float) * (size_t)n_in);
        for (int i = 0; i < n_in; ++i)
        {
            int16_t s = (int16_t)rd16(pcm + (size_t)i * (size_t)channels * 2u);
            buf[i] = (float)s / 32768.0f;
        }
        *out_samples = buf;
        *out_n = n_in;
    }
    else
    {
        /* Linear resample to 12000 Hz */
        int n_out = (int)(((int64_t)n_in * 12000LL) / fs);
        float* buf = (float*)malloc(sizeof(float) * (size_t)n_out);
        for (int i = 0; i < n_out; ++i)
        {
            double t = (double)i * (double)fs / 12000.0;
            int k = (int)t;
            float frac = (float)(t - (double)k);
            int k1 = (k + 1 < n_in) ? (k + 1) : (n_in - 1);
            int16_t s0 = (int16_t)rd16(pcm + (size_t)k * (size_t)channels * 2u);
            int16_t s1 = (int16_t)rd16(pcm + (size_t)k1 * (size_t)channels * 2u);
            buf[i] = ((float)s0 + frac * (float)(s1 - s0)) / 32768.0f;
        }
        *out_samples = buf;
        *out_n = n_out;
    }
    *out_fs = fs;
    free(raw);
    return true;
}

static void decode_one(const char* path, uint32_t slot_utc_s, uint32_t budget_us, bool verbose)
{
    float* samples = NULL;
    int n_samples = 0, orig_fs = 0;
    if (!load_wav_12k(path, &samples, &n_samples, &orig_fs))
    {
        fprintf(stderr, "ERROR: cannot load %s\n", path);
        return;
    }

    Ftx_SlotStart(slot_utc_s);
    bool done = false;
    for (int pos = 0; pos < n_samples; pos += 8)
    {
        int chunk = (n_samples - pos < 8) ? (n_samples - pos) : 8;
        Ftx_IsrRx12k(samples + pos, chunk);
        if ((pos & 127) == 0 && !done)
        {
            if (Ftx_Step(budget_us))
                done = true;
        }
    }
    int guard = 0;
    while (!done && guard++ < 200000)
    {
        if (Ftx_Step(budget_us))
            done = true;
    }

    ftx_decode_t dec[64];
    int ndec = Ftx_Decodes(dec, 64);
    for (int i = 0; i < ndec; ++i)
    {
        printf("%06u %3d %5.2f %4u ~  %s\n",
               dec[i].slot_utc_s, (int)dec[i].snr, dec[i].dt_10ms * 0.01f,
               dec[i].freq_hz, dec[i].text);
    }
    if (verbose)
    {
        ftx_stats_t st;
        Ftx_GetStats(&st);
        fprintf(stderr, "# %s (fs=%d): dec=%d cands=%u steps=%u max_step=%u us cap=%u srch=%u dec_us=%u\n",
                path, orig_fs, ndec, st.candidates, st.steps, st.step_max_us,
                st.us_capture, st.us_search, st.us_decode);
    }
    free(samples);
}

int main(int argc, char** argv)
{
    QueryPerformanceFrequency(&g_qpc_freq);

    ftx_proto_t proto = FTX_FT8;
    int time_osr = 1, freq_osr = 1;
    uint32_t budget_us = 2000;
    bool keep_hash = false;
    bool verbose = false;
    const char *mycall = NULL, *dxcall = NULL;
    const char* files[256];
    int nfiles = 0;

    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "-ft4") == 0) proto = FTX_FT4;
        else if (strcmp(argv[i], "-ft2") == 0) proto = FTX_FT2;
        else if (strcmp(argv[i], "-fine") == 0) Ftx_SetFine(true);
        else if (strcmp(argv[i], "-call") == 0 && i + 1 < argc) mycall = argv[++i];
        else if (strcmp(argv[i], "-dx") == 0 && i + 1 < argc) dxcall = argv[++i];
        else if (strcmp(argv[i], "-keep") == 0) keep_hash = true;
        else if (strcmp(argv[i], "-v") == 0) verbose = true;
        else if (strcmp(argv[i], "-osr") == 0 && i + 2 < argc)
        {
            time_osr = atoi(argv[++i]);
            freq_osr = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "-budget") == 0 && i + 1 < argc)
        {
            budget_us = (uint32_t)atoi(argv[++i]);
        }
        else if (nfiles < 256)
        {
            files[nfiles++] = argv[i];
        }
    }

    if (nfiles == 0)
    {
        fprintf(stderr, "Usage: wav_decode [-ft4|-ft2] [-osr T F] [-budget US] [-keep] [-v] file1.wav ...\n");
        return 1;
    }

    Ftx_SetOsr(time_osr, freq_osr);
    Ftx_SetKnown(mycall, dxcall);
    Ftx_SetRxScale(32767.0f);
    Ftx_SetTimeSource(host_now_us);
    uint32_t needed = Ftx_MemNeeded(proto, NULL);
    void* mem = malloc(needed);
    if (!mem) return 2;

    if (keep_hash)
        Ftx_Start(proto, mem, needed);

    uint32_t step_s = (proto == FTX_FT4) ? 7u : 15u;
    for (int i = 0; i < nfiles; ++i)
    {
        if (!keep_hash)
            Ftx_Start(proto, mem, needed);
        decode_one(files[i], (uint32_t)i * step_s, budget_us, verbose);
        if (!keep_hash)
            Ftx_Stop();
    }

    if (keep_hash)
        Ftx_Stop();
    free(mem);
    return 0;
}
