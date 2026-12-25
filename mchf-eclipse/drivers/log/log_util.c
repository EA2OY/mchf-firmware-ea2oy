/* EA2OY fork - compact QSO helpers. GPLv3. */
#include "log_util.h"
#include <string.h>

typedef struct { uint32_t lo, hi; const char* name; } band_t;

/* ADIF 3.1.x band limits (Hz, inclusive); index = QsoBand */
static const band_t bands[QB_COUNT] = {
    { 0, 0, 0 },
    { 1800000u,  2000000u, "160m" },
    { 3500000u,  4000000u, "80m"  },
    { 5060000u,  5450000u, "60m"  },
    { 7000000u,  7300000u, "40m"  },
    { 10100000u, 10150000u, "30m" },
    { 14000000u, 14350000u, "20m" },
    { 18068000u, 18168000u, "17m" },
    { 21000000u, 21450000u, "15m" },
    { 24890000u, 24990000u, "12m" },
    { 28000000u, 29700000u, "10m" },
    { 50000000u, 54000000u, "6m"  },
};

uint8_t Log_BandFromHz(uint32_t hz)
{
    for (uint8_t i = 1; i < QB_COUNT; i++)
    {
        if (hz >= bands[i].lo && hz <= bands[i].hi) { return i; }
    }
    return QB_OTHER;
}

const char* Log_BandName(uint8_t band)
{
    return (band > 0 && band < QB_COUNT) ? bands[band].name : 0;
}

const char* Log_ModeName(uint8_t mode)
{
    static const char* const names[QM_COUNT] = {
        "FT8", "FT4", "SSB", "CW", "RTTY", "PSK", "SSTV", "WSPR", "AM", "FM", "FREEDV", "FT2", "JTTY"
    };
    return mode < QM_COUNT ? names[mode] : "?";
}

static char up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }
static bool is_blank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

bool Log_CallNormalize(const char* in, char out[12])
{
    char tmp[12];
    unsigned n = 0, letters = 0, digits = 0;
    if (!in) { return false; }
    while (is_blank(*in)) { in++; }
    while (*in && !is_blank(*in))
    {
        char c = up(*in++);
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/';
        if (!ok || n >= 12) { return false; }
        if (c == '/' && (n == 0 || tmp[n - 1] == '/')) { return false; }
        if (c >= 'A' && c <= 'Z') { letters++; }
        if (c >= '0' && c <= '9') { digits++; }
        tmp[n++] = c;
    }
    while (is_blank(*in)) { in++; }
    if (*in != 0 || n < 3 || tmp[n - 1] == '/' || letters == 0 || digits == 0) { return false; }
    memset(out, 0, 12);
    memcpy(out, tmp, n);
    return true;
}

bool Log_GridNormalize(const char* in, char out[4])
{
    char t[4];
    if (!in) { return false; }
    size_t n = strlen(in);
    if (n != 4 && n != 6) { return false; }
    for (int i = 0; i < 4; i++) { t[i] = up(in[i]); }
    if (t[0] < 'A' || t[0] > 'R' || t[1] < 'A' || t[1] > 'R') { return false; }
    if (t[2] < '0' || t[2] > '9' || t[3] < '0' || t[3] > '9') { return false; }
    if (n == 6)
    {
        for (int i = 4; i < 6; i++)
        {
            char c = up(in[i]);
            if (c < 'A' || c > 'X') { return false; }
        }
    }
    memcpy(out, t, 4);
    return true;
}
