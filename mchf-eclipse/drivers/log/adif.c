/* EA2OY fork - ADIF 3.1.6 export. GPLv3. */
#include "adif.h"
#include "log_util.h"
#include <string.h>

/* ---- tiny bounded text writer ------------------------------------------------------------ */
typedef struct { char* p; int cap; int n; bool over; } wr_t;

static void w_raw(wr_t* w, const char* s, int len)
{
    if (w->n + len >= w->cap) { w->over = true; return; }
    memcpy(w->p + w->n, s, (size_t)len);
    w->n += len;
    w->p[w->n] = 0;
}
static void w_str(wr_t* w, const char* s) { w_raw(w, s, (int)strlen(s)); }

/* one field: <NAME:len>value  followed by a blank */
static void w_field(wr_t* w, const char* name, const char* val, int len)
{
    char num[8];
    int k = 0;
    int t = len;
    char tmp[6];
    do { tmp[k++] = (char)('0' + t % 10); t /= 10; } while (t && k < 5);
    for (int i = 0; i < k; i++) { num[i] = tmp[k - 1 - i]; }
    num[k] = 0;
    w_str(w, "<"); w_str(w, name); w_str(w, ":"); w_str(w, num); w_str(w, ">");
    w_raw(w, val, len);
    w_str(w, " ");
}
static void w_fieldz(wr_t* w, const char* name, const char* val) { w_field(w, name, val, (int)strlen(val)); }

static int u_to_dec(char* out, uint32_t v, int mindigits)
{
    char t[11];
    int k = 0;
    do { t[k++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (k < mindigits) { t[k++] = '0'; }
    for (int i = 0; i < k; i++) { out[i] = t[k - 1 - i]; }
    return k;
}

/* ---- time -------------------------------------------------------------------------------- */
void Adif_UtcToCivil(uint32_t utc_s, uint16_t* y, uint8_t* mo, uint8_t* d, uint8_t* h, uint8_t* mi, uint8_t* s)
{
    uint32_t days = utc_s / 86400u;
    uint32_t sod = utc_s % 86400u;
    /* civil-from-days, era based; 2000-01-01 is day 730425 after 0000-03-01 */
    uint32_t z = days + 730425u;
    uint32_t era = z / 146097u;
    uint32_t doe = z - era * 146097u;
    uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    uint32_t yy = yoe + era * 400u;
    uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    uint32_t mp = (5u * doy + 2u) / 153u;
    uint32_t dd = doy - (153u * mp + 2u) / 5u + 1u;
    uint32_t mm = mp < 10u ? mp + 3u : mp - 9u;
    if (mm <= 2u) { yy++; }
    *y = (uint16_t)yy; *mo = (uint8_t)mm; *d = (uint8_t)dd;
    *h = (uint8_t)(sod / 3600u); *mi = (uint8_t)((sod % 3600u) / 60u); *s = (uint8_t)(sod % 60u);
}

bool Adif_TimeUncertain(uint8_t t) { return t == 0 || t == 1; }

const char* Adif_TimeSrcName(uint8_t t)
{
    static const char* const n[] = { "NONE", "EEPROM_EST", "MANUAL", "FT8", "RWM", "WWV", "CAT" };
    return t < sizeof n / sizeof n[0] ? n[t] : "UNKNOWN";
}

/* ---- header / record --------------------------------------------------------------------- */
int Adif_FormatHeader(char* buf, int cap)
{
    wr_t w = { buf, cap, 0, false };
    if (cap < 1) { return -1; }
    buf[0] = 0;
    w_str(&w, "EA2OY mcHF QSO log\n");
    w_fieldz(&w, "ADIF_VER", ADIF_VERSION_STR);
    w_fieldz(&w, "PROGRAMID", ADIF_PROGRAMID);
    w_fieldz(&w, "PROGRAMVERSION", ADIF_PROGRAMVERSION);
    w_str(&w, "<EOH>\n");
    return w.over ? -1 : w.n;
}

static int fmt_rst(char* out, int8_t v, uint8_t mode)
{
    int k = 0;
    int a = v < 0 ? -(int)v : (int)v;
    if (mode == QM_FT8 || mode == QM_FT4 || mode == QM_FT2 || mode == QM_WSPR)
    {
        out[k++] = v < 0 ? '-' : '+';
        k += u_to_dec(out + k, (uint32_t)a, 2);
    }
    else
    {
        if (v < 0) { out[k++] = '-'; }
        k += u_to_dec(out + k, (uint32_t)a, 1);
        if ((mode == QM_CW || mode == QM_RTTY || mode == QM_PSK || mode == QM_JTTY) && v >= 11 && v <= 59) { out[k++] = '9'; }
    }
    out[k] = 0;
    return k;
}

int Adif_FormatRecord(const QsoRec* r, char* buf, int cap)
{
    wr_t w = { buf, cap, 0, false };
    char t[24];
    if (cap < 1) { return -1; }
    buf[0] = 0;

    int cl = 0;
    while (cl < 12 && r->call[cl]) { cl++; }
    w_field(&w, "CALL", r->call, cl);

    uint16_t y; uint8_t mo, d, h, mi, s;
    Adif_UtcToCivil(r->utc_s, &y, &mo, &d, &h, &mi, &s);
    int k = u_to_dec(t, y, 4); k += u_to_dec(t + k, mo, 2); k += u_to_dec(t + k, d, 2);
    w_field(&w, "QSO_DATE", t, k);
    k = u_to_dec(t, h, 2); k += u_to_dec(t + k, mi, 2); k += u_to_dec(t + k, s, 2);
    w_field(&w, "TIME_ON", t, k);

    const char* bn = Log_BandName(r->band);
    if (bn) { w_fieldz(&w, "BAND", bn); }

    k = u_to_dec(t, r->freq_hz / 1000000u, 1);
    t[k++] = '.';
    k += u_to_dec(t + k, r->freq_hz % 1000000u, 6);
    w_field(&w, "FREQ", t, k);

    switch (r->mode)
    {
    case QM_FT4:    w_fieldz(&w, "MODE", "MFSK"); w_fieldz(&w, "SUBMODE", "FT4"); break;
    case QM_FT2:    w_fieldz(&w, "MODE", "MFSK"); w_fieldz(&w, "SUBMODE", "FT2"); break;
    case QM_JTTY:   w_fieldz(&w, "MODE", "MFSK"); w_fieldz(&w, "SUBMODE", "JTTY"); break;
    case QM_FREEDV: w_fieldz(&w, "MODE", "DIGITALVOICE"); w_fieldz(&w, "SUBMODE", "FREEDV"); break;
    case QM_FT8: case QM_SSB: case QM_CW: case QM_RTTY: case QM_PSK: case QM_SSTV:
    case QM_WSPR: case QM_AM: case QM_FM:
        w_fieldz(&w, "MODE", Log_ModeName(r->mode)); break;
    default: break;
    }

    if (r->flags & QSOF_CONTEST)
    {
        w_fieldz(&w, "RST_SENT", "599");
        w_fieldz(&w, "RST_RCVD", "599");
        if (Qso_SentSerial(r)) { k = u_to_dec(t, Qso_SentSerial(r), 1); w_field(&w, "STX", t, k); }
        k = 0;
        bool num = true;
        while (k < 4 && r->grid[k]) { num = num && r->grid[k] >= '0' && r->grid[k] <= '9'; k++; }
        if (k) { w_field(&w, num ? "SRX" : "SRX_STRING", r->grid, k); }
    }
    else if (!(r->flags & QSOF_NO_RST))
    {
        if (r->rst_sent != QSO_RST_NONE) { k = fmt_rst(t, r->rst_sent, r->mode); w_field(&w, "RST_SENT", t, k); }
        if (r->rst_rcvd != QSO_RST_NONE) { k = fmt_rst(t, r->rst_rcvd, r->mode); w_field(&w, "RST_RCVD", t, k); }
    }
    if (r->grid[0] && !(r->flags & QSOF_CONTEST)) { w_field(&w, "GRIDSQUARE", r->grid, 4); }

    w_fieldz(&w, "APP_EA2OY_TIMESRC", Adif_TimeSrcName(r->time_src));
    if (Adif_TimeUncertain(r->time_src))
    {
        char c[48];
        c[0] = 0;
        strcpy(c, "UTC unverified (src=");
        strcat(c, Adif_TimeSrcName(r->time_src));
        strcat(c, ")");
        w_fieldz(&w, "COMMENT", c);
    }
    w_str(&w, "<EOR>\n");
    return w.over ? -1 : w.n;
}

int Adif_WriteHeader(AdifWriteFn wf, void* ctx)
{
    char b[ADIF_MAX_HEADER];
    int n = Adif_FormatHeader(b, (int)sizeof b);
    if (n < 0) { return -1; }
    return wf(ctx, b, n) < 0 ? -1 : n;
}

int Adif_WriteRecord(const QsoRec* r, AdifWriteFn wf, void* ctx)
{
    char b[ADIF_MAX_RECORD];
    int n = Adif_FormatRecord(r, b, (int)sizeof b);
    if (n < 0) { return -1; }
    return wf(ctx, b, n) < 0 ? -1 : n;
}
