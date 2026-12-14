/* EA2OY fork - resumable ADIF dump iterator. GPLv3. */
#include "log_cat.h"
#include <string.h>

void LogCat_Start(LogCatIter* it)
{
    memset(it, 0, sizeof *it);
    it->total = Log_Count();
}

/* refill pend with next text; 1 = ok, 0 = end, -1 error, -2 paused */
static int refill(LogCatIter* it)
{
    if (it->phase == 0)
    {
        int n = Adif_FormatHeader(it->pend, (int)sizeof it->pend);
        if (n < 0) { return -1; }
        it->pos = 0; it->len = (uint16_t)n; it->phase = 1;
        return 1;
    }
    while (it->phase == 1)
    {
        if (it->index >= it->total) { it->phase = 2; break; }
        if (Log_Busy()) { return -2; }
        QsoRec r;
        if (!Log_Get(it->index, &r))
        {
            LogErr e = Log_LastError();
            if (e == LOGERR_CORRUPT) { it->index++; continue; }
            if (e == LOGERR_RANGE) { it->phase = 2; break; }
            return e == LOGERR_TX ? -2 : -1;
        }
        it->index++;
        int n = Adif_FormatRecord(&r, it->pend, (int)sizeof it->pend);
        if (n < 0) { return -1; }
        it->pos = 0; it->len = (uint16_t)n;
        return 1;
    }
    return 0;
}

int LogCat_Next(LogCatIter* it, char* out, int cap)
{
    if (cap <= 0) { return LOGCAT_ERROR; }
    if (it->pos >= it->len)
    {
        int r = refill(it);
        if (r == 0) { return LOGCAT_DONE; }
        if (r == -2) { return LOGCAT_PAUSED; }
        if (r < 0) { return LOGCAT_ERROR; }
    }
    int n = it->len - it->pos;
    if (n > cap) { n = cap; }
    memcpy(out, it->pend + it->pos, (size_t)n);
    it->pos = (uint16_t)(it->pos + n);
    return n;
}
