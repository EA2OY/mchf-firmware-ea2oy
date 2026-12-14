/* EA2OY fork - FT8/FT4 message packing, formatting, and bounded callsign hash table. GPLv3. */
#include "ftx_internal.h"
#include "ft8lib/text.h"
#include <string.h>

#define HASH_MASK_22   0x3FFFFFu
#define HASH_TOMBSTONE (1u << 23)

static uint32_t compute_n22(const char* callsign)
{
    uint64_t n58 = 0;
    int i = 0;
    while (callsign[i] != '\0' && i < 11)
    {
        int j = ft8_nchar(ft8_to_upper(callsign[i]), FT8_CHAR_TABLE_ALPHANUM_SPACE_SLASH);
        if (j < 0)
            return 0xFFFFFFFFu;
        n58 = 38ull * n58 + (uint64_t)j;
        ++i;
    }
    while (i < 11)
    {
        n58 *= 38ull;
        ++i;
    }
    return (uint32_t)(((47055833459ull * n58) >> (64 - 22)) & HASH_MASK_22);
}

void ftx_hash_reset(ftx_ctx_t* c)
{
    if (!c || !c->hash)
        return;
    memset(c->hash, 0, (size_t)FTX_HASH_ENTRIES * sizeof(ftx_hash_entry_t));
    c->hash_count = 0;
}

void ftx_hash_cleanup(ftx_ctx_t* c, uint8_t max_age)
{
    if (!c || !c->hash)
        return;
    for (int i = 0; i < FTX_HASH_ENTRIES; ++i)
    {
        if (c->hash[i].callsign[0] != '\0')
        {
            uint8_t age = (uint8_t)(c->hash[i].hash >> 24);
            if (age > max_age)
            {
                c->hash[i].callsign[0] = '\0';
                c->hash[i].hash = HASH_TOMBSTONE;
                if (c->hash_count > 0)
                    --c->hash_count;
            }
            else
            {
                c->hash[i].hash = (((uint32_t)age + 1u) << 24) | (c->hash[i].hash & HASH_MASK_22);
            }
        }
    }
}

static void hash_save_cb(const char* callsign, uint32_t n22)
{
    ftx_ctx_t* c = g_ftx;
    if (!c || !c->hash || !callsign || !callsign[0])
        return;

    n22 &= HASH_MASK_22;
    uint16_t hash10 = (uint16_t)((n22 >> 12) & 0x3FFu);
    int idx = (int)((hash10 * 23u) % (uint32_t)FTX_HASH_ENTRIES);
    int free_idx = -1;
    int oldest_idx = idx;
    uint8_t oldest_age = 0;

    for (int step = 0; step < FTX_HASH_ENTRIES; ++step)
    {
        ftx_hash_entry_t* e = &c->hash[idx];
        if (e->callsign[0] == '\0')
        {
            if (free_idx < 0)
                free_idx = idx;
            if (e->hash == 0u)
                break;
        }
        else
        {
            if ((e->hash & HASH_MASK_22) == n22 && strncmp(e->callsign, callsign, 11) == 0)
            {
                e->hash = n22; /* reset age to 0 */
                return;
            }
            uint8_t age = (uint8_t)(e->hash >> 24);
            if (age >= oldest_age)
            {
                oldest_age = age;
                oldest_idx = idx;
            }
        }
        idx = (idx + 1) % FTX_HASH_ENTRIES;
    }

    int target = (free_idx >= 0) ? free_idx : oldest_idx;
    if (c->hash[target].callsign[0] == '\0')
        ++c->hash_count;
    strncpy(c->hash[target].callsign, callsign, 11);
    c->hash[target].callsign[11] = '\0';
    c->hash[target].hash = n22;
}

static bool hash_lookup_cb(ftx_callsign_hash_type_t hash_type, uint32_t hash, char* callsign)
{
    ftx_ctx_t* c = g_ftx;
    if (!c || !c->hash || !callsign)
        return false;

    uint8_t hash_shift = (hash_type == FTX_CALLSIGN_HASH_10_BITS) ? 12u
                       : (hash_type == FTX_CALLSIGN_HASH_12_BITS) ? 10u : 0u;
    uint16_t hash10 = (uint16_t)((hash >> (12u - hash_shift)) & 0x3FFu);
    int idx = (int)((hash10 * 23u) % (uint32_t)FTX_HASH_ENTRIES);

    for (int step = 0; step < FTX_HASH_ENTRIES; ++step)
    {
        const ftx_hash_entry_t* e = &c->hash[idx];
        if (e->callsign[0] == '\0')
        {
            if (e->hash == 0u)
                break;
        }
        else if (((e->hash & HASH_MASK_22) >> hash_shift) == hash)
        {
            strncpy(callsign, e->callsign, 11);
            callsign[11] = '\0';
            return true;
        }
        idx = (idx + 1) % FTX_HASH_ENTRIES;
    }

    callsign[0] = '\0';
    return false;
}

const ftx_callsign_hash_interface_t ftx_hash_if = {
    .lookup_hash = hash_lookup_cb,
    .save_hash   = hash_save_cb
};

void Ftx_HashAdd(const char* callsign)
{
    if (!callsign || !callsign[0])
        return;
    char upper[12];
    int i = 0;
    while (callsign[i] != '\0' && i < 11)
    {
        upper[i] = ft8_to_upper(callsign[i]);
        ++i;
    }
    upper[i] = '\0';
    uint32_t n22 = compute_n22(upper);
    if (n22 != 0xFFFFFFFFu)
        hash_save_cb(upper, n22);
}

bool Ftx_HashLookup(uint32_t hash22, char callsign[12])
{
    if (!callsign)
        return false;
    return hash_lookup_cb(FTX_CALLSIGN_HASH_22_BITS, hash22 & HASH_MASK_22, callsign);
}

bool Ftx_PackMessage(const char* text, uint8_t payload[10])
{
    if (!text || !payload)
        return false;

    char upper[64];
    int n = 0;
    char last = 0;
    for (int i = 0; text[i] != '\0' && n < (int)sizeof(upper) - 1; ++i)
    {
        char ch = ft8_to_upper(text[i]);
        if (ch == ' ' && (n == 0 || last == ' '))
            continue;
        upper[n++] = ch;
        last = ch;
    }
    while (n > 0 && upper[n - 1] == ' ')
        --n;
    upper[n] = '\0';
    if (n == 0)
        return false;

    ftx_message_t msg;
    ftx_message_init(&msg);
    ftx_callsign_hash_interface_t* hif = (g_ftx && g_ftx->hash) ? (ftx_callsign_hash_interface_t*)&ftx_hash_if : NULL;
    if (ftx_message_encode(&msg, hif, upper) != FTX_MESSAGE_RC_OK)
        return false;

    memcpy(payload, msg.payload, FTX_PAYLOAD_LENGTH_BYTES);
    return true;
}

bool Ftx_UnpackMessage(const uint8_t payload[10], char out[FTX_MSG_LEN])
{
    if (!payload || !out)
        return false;

    ftx_message_t msg;
    memcpy(msg.payload, payload, FTX_PAYLOAD_LENGTH_BYTES);
    msg.hash = 0;

    char tmp[FTX_MAX_MESSAGE_LENGTH + 4];
    ftx_message_offsets_t offsets;
    ftx_callsign_hash_interface_t* hif = (g_ftx && g_ftx->hash) ? (ftx_callsign_hash_interface_t*)&ftx_hash_if : NULL;
    if (ftx_message_decode(&msg, hif, tmp, &offsets) != FTX_MESSAGE_RC_OK)
    {
        out[0] = '\0';
        return false;
    }

    strncpy(out, tmp, FTX_MSG_LEN - 1);
    out[FTX_MSG_LEN - 1] = '\0';
    return true;
}

void Ftx_FormatReport(int snr, char out[4])
{
    if (!out)
        return;
    if (snr < -30)
        snr = -30;
    else if (snr > 32)
        snr = 32;

    out[0] = (snr < 0) ? '-' : '+';
    int v = (snr < 0) ? -snr : snr;
    out[1] = (char)('0' + (v / 10));
    out[2] = (char)('0' + (v % 10));
    out[3] = '\0';
}

static int append_upper(char* dst, int pos, int cap, const char* src)
{
    if (!src)
        return pos;
    for (int i = 0; src[i] != '\0' && pos < cap - 1; ++i)
    {
        dst[pos++] = ft8_to_upper(src[i]);
    }
    dst[pos] = '\0';
    return pos;
}

static int append_char(char* dst, int pos, int cap, char ch)
{
    if (pos < cap - 1)
    {
        dst[pos++] = ch;
        dst[pos] = '\0';
    }
    return pos;
}

static void fmt_three(char out[FTX_MSG_LEN], const char* a, const char* b, const char* c)
{
    int pos = 0;
    out[0] = '\0';
    pos = append_upper(out, pos, FTX_MSG_LEN, a);
    if (b && b[0])
    {
        pos = append_char(out, pos, FTX_MSG_LEN, ' ');
        pos = append_upper(out, pos, FTX_MSG_LEN, b);
    }
    if (c && c[0])
    {
        pos = append_char(out, pos, FTX_MSG_LEN, ' ');
        (void)append_upper(out, pos, FTX_MSG_LEN, c);
    }
}

void Ftx_FormatRrr(const char* mycall, const char* dxcall, char out[FTX_MSG_LEN])
{
    if (!out)
        return;
    if (!mycall || !mycall[0] || !dxcall || !dxcall[0])
    {
        out[0] = '\0';
        return;
    }
    fmt_three(out, dxcall, mycall, "RRR");
}

int Ftx_FormatStandardMsgs(const char* mycall, const char* mygrid, const char* dxcall, int snr, char out[6][FTX_MSG_LEN])
{
    if (!out)
        return 0;
    for (int i = 0; i < 6; ++i)
        out[i][0] = '\0';

    if (!mycall || !mycall[0])
        return 0;

    const char* grid = (mygrid && mygrid[0]) ? mygrid : NULL;
    fmt_three(out[0], "CQ", mycall, grid);

    if (!dxcall || !dxcall[0])
        return 1;

    char rpt[4];
    char r_rpt[5];
    Ftx_FormatReport(snr, rpt);
    r_rpt[0] = 'R';
    memcpy(r_rpt + 1, rpt, 4);

    fmt_three(out[1], dxcall, mycall, grid);
    fmt_three(out[2], dxcall, mycall, rpt);
    fmt_three(out[3], dxcall, mycall, r_rpt);
    fmt_three(out[4], dxcall, mycall, "RR73");
    fmt_three(out[5], dxcall, mycall, "73");
    return 6;
}
