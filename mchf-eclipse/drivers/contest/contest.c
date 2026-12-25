/* EA2OY fork - contest exchange. GPLv3. See contest.h. */
#include "contest.h"
#include "log_storage.h"
#include "qso_log.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    char     magic[4];
    uint16_t serial;
    uint8_t  use_text, cut;
    char     text[CONTEST_TEXT_LEN];
    uint8_t  voice_pause_s, voice_level;        /* 0 in records written before 2.8: factory value */
    uint8_t  spare[12];
    uint16_t crc;
} ee_rec_t;
typedef char contest_rec_must_be_32[(sizeof(ee_rec_t) == 32) ? 1 : -1];

#define PAUSE_DEF 5u
#define LEVEL_DEF 100u
static contest_t s_c = { .serial = 1u, .voice_pause_s = PAUSE_DEF, .voice_level = LEVEL_DEF };
static bool      s_dirty;           /* not in the EEPROM yet */
static bool      s_touched;         /* changed since the last tick */
static uint32_t  s_since;

const contest_t* Contest_Get(void) { return &s_c; }

void Contest_Load(void)
{
    ee_rec_t r;
    memset(&s_c, 0, sizeof(s_c));
    s_c.serial = 1u;
    s_c.voice_pause_s = PAUSE_DEF;
    s_c.voice_level = LEVEL_DEF;
    s_dirty = false;
    if (LogStor_Size() < 0x2000u || !LogStor_Read(CONTEST_EE_ADDR, &r, sizeof(r)) ||
        memcmp(r.magic, "EOC1", 4) != 0 || r.crc != Log_Crc16(0xFFFFu, &r, sizeof(r) - 2u)) { return; }
    if (r.serial >= 1u && r.serial <= CONTEST_SERIAL_MAX) { s_c.serial = r.serial; }
    char t[CONTEST_TEXT_LEN + 1];
    memcpy(t, r.text, CONTEST_TEXT_LEN);
    t[CONTEST_TEXT_LEN] = '\0';
    (void)Contest_SetText(t);
    s_c.use_text = r.use_text != 0u && s_c.text[0] != '\0';
    s_c.cut = r.cut != 0u;
    if (r.voice_pause_s) { Contest_SetVoicePause(r.voice_pause_s); }
    if (r.voice_level)   { Contest_SetVoiceLevel(r.voice_level); }
    s_dirty = false;
}

void Contest_Tick(uint32_t now_ms)
{
    if (s_touched) { s_touched = false; s_since = now_ms; }
    if (!s_dirty || (uint32_t)(now_ms - s_since) < 2000u || Log_Busy() || LogStor_Size() < 0x2000u) { return; }
    ee_rec_t r;
    memset(&r, 0, sizeof(r));
    memcpy(r.magic, "EOC1", 4);
    r.serial = s_c.serial;
    r.use_text = s_c.use_text ? 1u : 0u;
    r.cut = s_c.cut ? 1u : 0u;
    r.voice_pause_s = s_c.voice_pause_s;
    r.voice_level = s_c.voice_level;
    memcpy(r.text, s_c.text, CONTEST_TEXT_LEN);
    r.crc = Log_Crc16(0xFFFFu, &r, sizeof(r) - 2u);
    (void)LogStor_Write(CONTEST_EE_ADDR, &r, sizeof(r));
    s_dirty = false;                     /* a failed write is not retried on every pass */
}

void Contest_SetSerial(int n)
{
    if (n < 1) { n = (int)CONTEST_SERIAL_MAX; }
    if (n > (int)CONTEST_SERIAL_MAX) { n = 1; }
    if (s_c.serial != (uint16_t)n) { s_c.serial = (uint16_t)n; s_dirty = s_touched = true; }
}

void Contest_Advance(void)          { Contest_SetSerial((int)s_c.serial + 1); }
void Contest_SetCut(bool on)        { if (s_c.cut != on) { s_c.cut = on; s_dirty = s_touched = true; } }

static void set_u8(uint8_t* v, int n, int lo, int hi)
{
    n = n < lo ? lo : n > hi ? hi : n;
    if (*v != (uint8_t)n) { *v = (uint8_t)n; s_dirty = s_touched = true; }
}
void Contest_SetVoicePause(int s)   { set_u8(&s_c.voice_pause_s, s, 1, 15); }
void Contest_SetVoiceLevel(int pct) { set_u8(&s_c.voice_level, pct, 10, 200); }

void Contest_SetUseText(bool on)
{
    on = on && s_c.text[0] != '\0';
    if (s_c.use_text != on) { s_c.use_text = on; s_dirty = s_touched = true; }
}

bool Contest_SetText(const char* s)
{
    char t[CONTEST_TEXT_LEN + 1];
    int n = 0;
    for (; *s && *s != ' '; s++) {
        const char c = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s;
        if (n >= CONTEST_TEXT_LEN || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/')) { return false; }
        t[n++] = c;
    }
    t[n] = '\0';
    if (strcmp(t, s_c.text) != 0) { strcpy(s_c.text, t); s_dirty = s_touched = true; }
    if (n == 0) { s_c.use_text = false; }
    return true;
}

void Contest_Exchange(char out[CONTEST_TEXT_LEN + 1], bool cw)
{
    if (s_c.use_text) { strcpy(out, s_c.text); }
    else              { snprintf(out, CONTEST_TEXT_LEN + 1, "%03u", (unsigned)s_c.serial); }
    for (char* p = out; cw && s_c.cut && *p; p++) {
        if (*p == '0') { *p = 'T'; } else if (*p == '9') { *p = 'N'; }
    }
}

uint8_t Contest_Expand(const char* in, char* out, int cap, bool cw)
{
    int n = 0;
    uint8_t next = 0u;
    while (*in && n < cap - 1) {
        if (*in != '#') { out[n++] = *in++; continue; }
        if (in[1] == '+') { next = 1u; in += 2; continue; }
        char x[CONTEST_TEXT_LEN + 1];
        Contest_Exchange(x, cw);
        for (const char* p = x; *p && n < cap - 1; p++) { out[n++] = *p; }
        in++;
    }
    out[n] = '\0';
    return next;
}
