/* EA2OY P9: host test of DigiTextView (scrolling, word-wrap, HOLD/CLR, modes, tuning bar, gfx mock). */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <string.h>
#include "../../mchf-eclipse/drivers/digimodes/common/digitext.h"
#include "../../mchf-eclipse/drivers/digimodes/common/digitext_view.h"
#include "../../mchf-eclipse/drivers/digimodes/common/psk_afc.h"
#include "../../mchf-eclipse/drivers/digimodes/cw2/cw2.h"
#include "../../mchf-eclipse/drivers/digimodes/navtex/navtex.h"
#include "../../mchf-eclipse/hardware/uhsdr_keypad.h"
#include "../../mchf-eclipse/drivers/ui/v2/gfx_font.h"
#include "../../mchf-eclipse/drivers/ui/v2/gfx_theme.h"
#include "../../mchf-eclipse/drivers/ui/v2/widgets.h"

/* ---- Lightweight mock of drivers/ui/v2/gfx.h ---- */
static char drawn_texts[64][64];
static int  drawn_count;
static int  fill_calls;
static int  rrect_calls;

static void mock_reset(void)
{
    drawn_count = 0;
    fill_calls = 0;
    rrect_calls = 0;
}

static bool mock_has_text(const char* needle)
{
    for (int i = 0; i < drawn_count; i++)
    {
        if (strstr(drawn_texts[i], needle) != NULL) { return true; }
    }
    return false;
}

const GfxFont Gfx_Font10 = {0}, Gfx_Font12 = {0};
void Screen_SetTouchHandler(const Screen* s, ScreenTouchFn fn) { (void)s; (void)fn; }

void Gfx_Fill(int x, int y, int w, int h, uint16_t c)
{
    (void)x; (void)y; (void)w; (void)h; (void)c;
    fill_calls++;
}

void Gfx_RRect(int x, int y, int w, int h, int r, uint16_t c)
{
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)c;
    rrect_calls++;
}

int Gfx_Text(int x, int y, const char* s, const GfxFont* f, uint16_t fg, uint16_t bg, uint8_t align)
{
    (void)x; (void)y; (void)f; (void)fg; (void)bg; (void)align;
    if (s && drawn_count < 64)
    {
        snprintf(drawn_texts[drawn_count], 64, "%s", s);
        drawn_count++;
    }
    return s ? (int)strlen(s) * 8 : 0;
}

int Gfx_TextWidth(const char* s, const GfxFont* f)
{
    (void)f;
    return s ? (int)strlen(s) * 8 : 0;
}

void Gfx_Icon(int x, int y, const GfxIcon* ic, uint16_t fg, uint16_t bg)
{
    (void)x; (void)y; (void)ic; (void)fg; (void)bg;
}

void Gfx_Blit(int x, int y, int w, int h, const uint16_t* px)
{
    (void)x; (void)y; (void)w; (void)h; (void)px;
}

static void note(const char* s) { (void)Gfx_Text(0, 0, s, 0, 0, 0, 0); }
int  Gfx_TextFixedField(int x, int y, int w, const char* s, const GfxFont* f, uint16_t fg, uint16_t bg, uint8_t al)
{ (void)w; return Gfx_Text(x, y, s, f, fg, bg, al); }
void Gfx_RRectAA(int x, int y, int w, int h, int r, uint16_t c, uint16_t bg) { (void)bg; Gfx_RRect(x, y, w, h, r, c); }
const GfxTheme* Gfx_Theme(void) { static const GfxTheme t; return &t; }
int  Widget_PillWidth(const char* s, const GfxFont* f) { return Gfx_TextWidth(s, f) + 12; }
int  Widget_PillState(int x, int y, int h, const char* s, const GfxFont* f, uint8_t st, uint16_t bg)
{ (void)x; (void)y; (void)h; (void)st; (void)bg; note(s); return Widget_PillWidth(s, f); }
void Widget_SoftKey(int i, const char* s, uint8_t st, const GfxFont* f) { (void)i; (void)st; (void)f; note(s); }

static int exit_cb_count = 0;
static void on_exit_cb(void) { exit_cb_count++; }

static void put_str(const char* s) { while (*s) { DigiText_Put(*s++); } }

int main(void)
{
    int fail = 0;

    Cw2_Init();
    Navtex_Init();
    PskAfc_Init();
    DigiText_Clear();

    DigiTextView_Init(DTV_MODE_NAVTEX);
    DigiTextView_SetExitCallback(on_exit_cb);

    /* 1. Full draw & header/softkeys */
    mock_reset();
    DigiTextView_Screen.enter();
    DigiTextView_Screen.draw_full();
    if (!mock_has_text("NAVTEX") || !mock_has_text("avisos") ||
        !mock_has_text("PAUSA") || !mock_has_text("AVISOS") || !mock_has_text("SALIR"))
    {
        printf("FAIL [1]: missing expected header/softkeys\n");
        fail++;
    }

    /* 2. Multi-line scrolling + word-wrap (12 lines pushed -> visible 8 are lines 5..12) */
    for (int i = 1; i <= 12; i++)
    {
        char ln[32];
        snprintf(ln, sizeof(ln), "LINE %02d\n", i);
        put_str(ln);
    }
    mock_reset();
    DigiTextView_Screen.update();
    char vis[DTV_VIS_LINES][DTV_LINE_CAP];
    int nv = DigiTextView_GetVisibleLines(vis);
    if (nv != DTV_VIS_LINES || strcmp(vis[0], "LINE 06") != 0 || strcmp(vis[6], "LINE 12") != 0)
    {
        printf("FAIL [2]: scroll window mismatch nv=%d vis[0]='%s' vis[6]='%s'\n", nv, vis[0], vis[6]);
        fail++;
    }

    /* 3. Word wrap on long line */
    DigiTextView_Clear();
    put_str("GALE WARNING IN METAREA TWO FOR ALL SHIPS NEAR BISCAY\n");
    DigiTextView_PollText();
    nv = DigiTextView_GetVisibleLines(vis);
    if (nv < 2 || strlen(vis[0]) > DTV_LINE_COLS || strlen(vis[1]) == 0)
    {
        printf("FAIL [3]: word wrap nv=%d '%s' / '%s'\n", nv, vis[0], vis[1]);
        fail++;
    }

    /* 4. Scroll up / down via softkeys F3/F4 and encoder ENC3 */
    DigiTextView_Clear();
    for (int i = 1; i <= 14; i++)
    {
        char ln[24];
        snprintf(ln, sizeof(ln), "MSG %02d\n", i);
        put_str(ln);
    }
    DigiTextView_PollText();
    DigiTextView_Screen.on_key(BUTTON_F3_PRESSED, false); /* up 2 */
    DigiTextView_GetVisibleLines(vis);
    if (strcmp(vis[7], "MSG 13") != 0)
    {
        printf("FAIL [4a]: scroll up expected MSG 13 at bottom, got '%s'\n", vis[7]);
        fail++;
    }
    DigiTextView_Screen.on_enc(2, 2); /* scroll down 2 -> back to bottom */
    DigiTextView_GetVisibleLines(vis);
    if (strcmp(vis[6], "MSG 14") != 0)
    {
        printf("FAIL [4b]: scroll down expected MSG 14 near bottom, got '%s'\n", vis[6]);
        fail++;
    }

    /* 5. HOLD freezes text and shows HOLD pill; releasing drains */
    DigiTextView_Screen.on_key(BUTTON_F1_PRESSED, false); /* HOLD ON */
    if (!DigiTextView_IsHold()) { printf("FAIL [5a]: expected hold\n"); fail++; }
    put_str("HELD_TEXT\n");
    mock_reset();
    DigiTextView_Screen.update();
    DigiTextView_GetVisibleLines(vis);
    if (!mock_has_text("PAUSA") || strcmp(vis[6], "MSG 14") != 0)
    {
        printf("FAIL [5b]: hold did not freeze text: vis[6]='%s'\n", vis[6]);
        fail++;
    }
    DigiTextView_Screen.on_key(BUTTON_F1_PRESSED, false); /* HOLD OFF */
    DigiTextView_Screen.update();
    DigiTextView_GetVisibleLines(vis);
    if (strcmp(vis[6], "HELD_TEXT") != 0)
    {
        printf("FAIL [5c]: unhold did not drain HELD_TEXT: vis[6]='%s'\n", vis[6]);
        fail++;
    }

    /* 6. CLR empties view & DigiText ring (in NAVTEX, F2 is the list of kinds) */
    DigiTextView_SetMode(DTV_MODE_CW);
    put_str("MORE\n");
    DigiTextView_Screen.on_key(BUTTON_F2_PRESSED, false);
    DigiTextView_GetVisibleLines(vis);
    char tmp[16];
    if (vis[0][0] != '\0' || DigiText_Get(tmp, sizeof(tmp)) != 0)
    {
        printf("FAIL [6]: CLR failed\n");
        fail++;
    }

    /* 7. Mode switching & metrics formatting (CW WPM + PSK31 31.2 Bd) */
    DigiTextView_SetMode(DTV_MODE_CW);
    DigiTextView_SetMetrics(24.0f, -15, 11.0f, true);
    mock_reset();
    DigiTextView_Screen.draw_full();
    if (!mock_has_text("CW") || !mock_has_text("24 PPM") || !mock_has_text("SENAL"))
    {
        printf("FAIL [7a]: CW metrics draw\n"); fail++;
    }

    DigiTextView_SetMode(DTV_MODE_PSK31);
    DigiTextView_SetMetrics(31.25f, 18, 9.0f, true);
    mock_reset();
    DigiTextView_Screen.draw_full();
    if (!mock_has_text("PSK31") || !mock_has_text("31.3 Bd") || !mock_has_text("+18 Hz"))
    {
        printf("FAIL [7b]: PSK31 metrics draw\n"); fail++;
    }

    /* 8. EXIT key triggers the callback once and is consumed */
    bool consumed = DigiTextView_Screen.on_key(BUTTON_F5_PRESSED, false);
    if (!consumed || exit_cb_count != 1)
    {
        printf("FAIL [8]: EXIT key consumed=%d exit_cb_count=%d\n", consumed, exit_cb_count);
        fail++;
    }

    printf("DIGITEXT_VIEW RESULT: %s\n", fail ? "FAIL" : "PASS");
    return fail ? 1 : 0;
}
