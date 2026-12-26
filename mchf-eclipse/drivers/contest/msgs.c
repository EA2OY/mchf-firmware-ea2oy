/* EA2OY fork - prepared texts. GPLv3. See msgs.h. */
#include "uhsdr_board.h"           /* core headers first: see uhsdr_types.h */
#include "msgs.h"
#include "contest.h"
#include "station_id.h"
#include "ui_v2_app.h"
#include <stdio.h>
#include <string.h>

static char s_his[MSG_HIS_LEN + 1];

static const struct { const char* name; const char* text; } k_msg[MSG_FIXED] = {
    { "CQ",       "CQ CQ CQ DE @ @ @ K" },
    { "LLAMAR",   "! DE @ @ K" },
    { "CONTROL",  "! DE @ TNX CALL UR 599 599 LOC & & K" },
    { "REPITE",   "! DE @ PSE AGN K" },
    { "73",       "! DE @ TNX QSO 73 73 SK" },
    { "QRZ",      "QRZ? DE @ K" },
};

const char* Msg_His(void) { return s_his; }
void Msg_SetHis(const char* call) { snprintf(s_his, sizeof s_his, "%s", call); }

const char* Msg_Name(int n)
{
    static const char* const own[KEYER_BUTTONS] = { "TEXTO 1", "TEXTO 2", "TEXTO 3" };
    return n < MSG_FIXED ? k_msg[n].name : own[n - MSG_FIXED];
}

const char* Msg_Text(int n) { return n < MSG_FIXED ? k_msg[n].text : (const char*)ts.keyer_mode.macro[n - MSG_FIXED]; }

const char* Msg_Expand(const char* in, char* out, int cap, bool cw, uint8_t* next)
{
    const char* wrong = NULL;
    int n = 0;
    if (next) { *next = 0u; }
    for (; *in && n < cap - 1; in++) {
        char x[CONTEST_TEXT_LEN + 1];
        const char* p = NULL;
        switch (*in) {
        case '@':
            p = UiV2_GetCallsign();
            if (!Station_CallValid(p)) { p = "___"; wrong = "Falta tu indicativo"; }
            break;
        case '!':
            p = s_his;
            if (!s_his[0]) { p = "___"; if (!wrong) { wrong = "Falta su indicativo (APPS, TEXTOS)"; } }
            break;
        case '&':
            p = UiV2_GetGrid();
            if (!Station_GridValid(p)) { p = "___"; if (!wrong) { wrong = "Falta tu locator"; } }
            break;
        case '#':
            if (in[1] == '+') { in++; if (next) { *next = 1u; } continue; }
            Contest_Exchange(x, cw);
            p = x;
            break;
        default: out[n++] = *in; continue;
        }
        while (*p && n < cap - 1) { out[n++] = *p++; }
        if (*p) { break; }
    }
    if (*in && !wrong) { wrong = "Texto demasiado largo"; }
    out[n] = '\0';
    return wrong;
}
