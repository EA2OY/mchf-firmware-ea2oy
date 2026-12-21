/* EA2OY fork - pure date/time helpers. GPLv3. */
#include "timesync_util.h"

bool Tsu_IsLeap(int y)
{
    return ((y % 4) == 0 && (y % 100) != 0) || (y % 400) == 0;
}

uint8_t Tsu_DaysInMonth(int y, int m)
{
    static const uint8_t dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) { return 0; }
    return (uint8_t)((m == 2 && Tsu_IsLeap(y)) ? 29 : dm[m - 1]);
}

/* Howard-Hinnant style civil <-> days, shifted so that day 0 = 2000-01-01. */
int32_t Tsu_DaysFromCivil(int y, int m, int d)
{
    if (m <= 2) { y -= 1; }
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const int32_t yoe = y - era * 400;
    const int32_t mp  = (m + 9) % 12;               /* Mar=0 .. Feb=11 */
    const int32_t doy = (153 * mp + 2) / 5 + d - 1;
    const int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468 - 10957;     /* 10957 = days 1970-01-01 .. 2000-01-01 */
}

void Tsu_CivilFromDays(int32_t z, int *year, int *mon, int *day)
{
    z += 10957 + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int32_t doe = z - era * 146097;
    const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int32_t mp  = (5 * doy + 2) / 153;
    const int32_t d   = doy - (153 * mp + 2) / 5 + 1;
    const int32_t m   = mp < 10 ? mp + 3 : mp - 9;
    int32_t y = yoe + era * 400;
    if (m <= 2) { y += 1; }
    *year = (int)y; *mon = (int)m; *day = (int)d;
}

bool Tsu_CivilToMs(const tsu_civil_t *c, uint64_t *ms)
{
    if (c->year < 2000 || c->year > 2099 || c->mon < 1 || c->mon > 12 ||
        c->day < 1 || c->day > Tsu_DaysInMonth(c->year, c->mon) ||
        c->hour > 23 || c->min > 59 || c->sec > 59 || c->ms > 999) {
        return false;
    }
    const uint64_t days = (uint64_t)Tsu_DaysFromCivil(c->year, c->mon, c->day);
    *ms = days * TSU_MS_PER_DAY
        + (uint64_t)c->hour * 3600000ULL + (uint64_t)c->min * 60000ULL
        + (uint64_t)c->sec * 1000ULL + c->ms;
    return true;
}

void Tsu_MsToCivil(uint64_t ms, tsu_civil_t *c)
{
    if (ms >= TSU_MAX_MS) { ms %= TSU_MAX_MS; }
    const uint32_t days = (uint32_t)(ms / TSU_MS_PER_DAY);
    uint32_t rem = (uint32_t)(ms % TSU_MS_PER_DAY);
    int y, m, d;
    Tsu_CivilFromDays((int32_t)days, &y, &m, &d);
    c->year = (uint16_t)y; c->mon = (uint8_t)m; c->day = (uint8_t)d;
    c->ms   = (uint16_t)(rem % 1000u); rem /= 1000u;
    c->sec  = (uint8_t)(rem % 60u);    rem /= 60u;
    c->min  = (uint8_t)(rem % 60u);
    c->hour = (uint8_t)(rem / 60u);
}

bool Tsu_UnixToMs(uint32_t unix_s, uint64_t *ms)
{
    if (unix_s < TSU_UNIX_AT_EPOCH2000) { return false; }
    const uint64_t v = (uint64_t)(unix_s - TSU_UNIX_AT_EPOCH2000) * 1000ULL;
    if (v >= TSU_MAX_MS) { return false; }
    *ms = v;
    return true;
}

uint32_t Tsu_MsToUnix(uint64_t ms)
{
    return (uint32_t)(ms / 1000ULL) + (uint32_t)TSU_UNIX_AT_EPOCH2000;
}

uint8_t Tsu_DayOfWeek(int y, int m, int d)
{
    /* 2000-01-01 was a Saturday (index 5 with Monday = 0). */
    int32_t n = Tsu_DaysFromCivil(y, m, d) + 5;
    n %= 7; if (n < 0) { n += 7; }
    return (uint8_t)n;
}

static void put2(char *p, unsigned v) { p[0] = (char)('0' + (v / 10u) % 10u); p[1] = (char)('0' + v % 10u); }
static void put4(char *p, unsigned v) { put2(p, v / 100u); put2(p + 2, v % 100u); }

void Tsu_FormatTime(char *b, const tsu_civil_t *c)
{
    put2(b, c->hour); b[2] = ':'; put2(b + 3, c->min); b[5] = ':'; put2(b + 6, c->sec);
    b[8] = 'Z'; b[9] = 0;
}

void Tsu_FormatDate(char *b, const tsu_civil_t *c)
{
    put2(b, c->day); b[2] = '-'; put2(b + 3, c->mon); b[5] = '-'; put4(b + 6, c->year); b[10] = 0;
}

void Tsu_FormatIso(char *b, const tsu_civil_t *c)
{
    put4(b, c->year); b[4] = '-'; put2(b + 5, c->mon); b[7] = '-'; put2(b + 8, c->day);
    b[10] = 'T'; put2(b + 11, c->hour); b[13] = ':'; put2(b + 14, c->min); b[16] = ':';
    put2(b + 17, c->sec); b[19] = 'Z'; b[20] = 0;
}

uint32_t Tsu_SlotLengthMs(tsu_proto_t p) { return p == TSU_PROTO_FT4 ? 7500u : (p == TSU_PROTO_FT2 ? 3750u : 15000u); }
uint64_t Tsu_SlotIndex(uint64_t t, tsu_proto_t p) { return t / Tsu_SlotLengthMs(p); }
uint32_t Tsu_SlotPhaseMs(uint64_t t, tsu_proto_t p) { return (uint32_t)(t % Tsu_SlotLengthMs(p)); }
uint8_t  Tsu_SlotParity(uint64_t t, tsu_proto_t p) { return (uint8_t)(Tsu_SlotIndex(t, p) & 1u); }
uint32_t Tsu_MsToNextSlot(uint64_t t, tsu_proto_t p) { return Tsu_SlotLengthMs(p) - Tsu_SlotPhaseMs(t, p); }
