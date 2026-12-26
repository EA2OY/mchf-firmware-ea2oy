/* EA2OY fork - one-line text editor. GPLv3. See text_edit.h. */
#include "text_edit.h"
#include "gfx.h"
#include "gfx_fonts_gen.h"
#include "gfx_theme.h"
#include "menu_v2.h"
#include "uhsdr_keypad.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

static struct {
    const char*   title;
    char          buf[TEXT_EDIT_MAX + 1];
    int           len, cur;
    bool          slash_only, bad, dirty, fresh;
    bool        (*done)(const char*);
    const Screen* ret;
} E;

static const char k_chars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/-.+?!@&#=:";

static int n_chars(void) { return E.slash_only ? 38 : E.len <= TEXT_EDIT_NAME ? 41 : (int)sizeof(k_chars) - 1; }   /* up to "/", to "+", all */

static void step_char(int d)
{
    const int n = n_chars();
    const char* p = E.buf[E.cur] ? strchr(k_chars, E.buf[E.cur]) : k_chars;
    int i = p ? (int)(p - k_chars) : 0;
    i = ((i + d) % n + n) % n;
    E.buf[E.cur] = k_chars[i];
    E.fresh = false;
    E.bad = false;
    E.dirty = true;
}

static void move(int d) { E.fresh = false; E.cur = ((E.cur + d) % E.len + E.len) % E.len; E.dirty = true; }

/* box i: position and size */
static void box(int i, int* x, int* y, int* w, int* h)
{
    if (E.len <= TEXT_EDIT_NAME) { *x = 160 - (E.len * 25 - 3) / 2 + i * 25; *y = 76; *w = 22; *h = 34; return; }
    *x = 10 + i % 20 * 15; *y = 40 + i / 20 * 28; *w = 14; *h = 24;
}

static void te_draw(void)
{
    const GfxTheme* t = Gfx_Theme();
    Gfx_Fill(0, 0, GFX_SCR_W, GFX_SCR_H, t->bg);
    Gfx_Fill(0, 0, GFX_SCR_W, 19, t->panel);
    Gfx_Text(6, 2, E.title, &Gfx_Font12, t->text, t->panel, GFX_ALIGN_LEFT);
    Gfx_RRectAA(6, 28, 308, 152, 5, t->panel, t->bg);
    for (int i = 0; i < E.len; i++) {
        const bool sel = i == E.cur;
        const uint16_t bg = sel ? t->accent : t->panel_alt;
        const char ch[2] = { E.buf[i] ? E.buf[i] : ' ', '\0' };
        int x, y, w, h;
        box(i, &x, &y, &w, &h);
        Gfx_RRectAA(x, y, w, h, E.len <= TEXT_EDIT_NAME ? 4 : 2, bg, t->panel);
        Gfx_Text(x + w / 2, y + (w > 14 ? 8 : 5), ch, w > 14 ? &Gfx_Font16 : &Gfx_Font12, sel ? t->on_accent : t->text, bg, GFX_ALIGN_CENTER);
    }
    Gfx_Text(160, E.len > TEXT_EDIT_NAME ? 142 : 134, "ENC2: Mover cursor   ENC3: Cambiar caracter", &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_CENTER);
    if (E.len > TEXT_EDIT_NAME) { Gfx_Text(160, 125, "@ tu indic.  ! el suyo  & tu locator  # numero", &Gfx_Font10, t->text_dim, t->panel, GFX_ALIGN_CENTER); }
    if (E.bad) { Gfx_Text(160, 158, "Texto no valido", &Gfx_Font10, t->warn, t->panel, GFX_ALIGN_CENTER); }
    static const char* const sk[WIDGET_SOFTKEY_COUNT] = { "GUARDAR", "CAR -", "CAR +", "BORRAR", "SALIR" };
    Widget_SoftKeys(sk, 0u, &Gfx_Font10);
    E.dirty = false;
}

static void te_update(void) { if (E.dirty) { te_draw(); } }

static bool te_key(uint8_t key, bool hold)
{
    (void)hold;
    switch (key) {
    case BUTTON_F1_PRESSED: {
        char b[TEXT_EDIT_MAX + 1];
        for (int i = 0; i < E.len; i++) { b[i] = E.buf[i] ? E.buf[i] : ' '; }
        int n = E.len;
        while (n > 0 && b[n - 1] == ' ') { n--; }
        b[n] = '\0';
        if (E.done(b)) { Screen_Switch(E.ret); } else { E.bad = E.dirty = true; }
        return true;
    }
    case BUTTON_F2_PRESSED: step_char(-1); return true;
    case BUTTON_F3_PRESSED: step_char(+1); return true;
    case BUTTON_F4_PRESSED: memset(E.buf, 0, sizeof(E.buf)); E.cur = 0; E.dirty = true; return true;
    case BUTTON_F5_PRESSED: Screen_Switch(E.ret); return true;
    default: return false;
    }
}

static void te_enc(uint8_t enc, int delta)
{
    if (enc == UIV2_ENC3) { step_char(delta); } else { move(delta); }
}

static bool te_touch(int x, int y, bool hold)
{
    static const uint8_t kmap[WIDGET_SOFTKEY_COUNT] = {
        BUTTON_F1_PRESSED, BUTTON_F2_PRESSED, BUTTON_F3_PRESSED, BUTTON_F4_PRESSED, BUTTON_F5_PRESSED
    };
    if (y >= WIDGET_SOFTKEY_Y) {
        const int i = (x - 1) / (WIDGET_SOFTKEY_W + WIDGET_SOFTKEY_GAP);
        return i >= 0 && i < WIDGET_SOFTKEY_COUNT && te_key(kmap[i], hold);
    }
    for (int i = 0; i < E.len; i++) {
        int bx, by, w, h;
        box(i, &bx, &by, &w, &h);
        if (y >= by - 3 && y < by + h + 3 && x >= bx && x < bx + w + 1) { E.cur = i; E.dirty = true; return true; }
    }
    return false;
}

static const Screen TextEdit_Screen = { .name = "Texto", .draw_full = te_draw, .update = te_update, .on_key = te_key, .on_enc = te_enc };

bool TextEdit_TypeKey(char* buf, int len, int* cur, bool* fresh, const usbkbd_key_t* k, char ch)
{
    int c = *cur;
    switch (k->usage) {
    case UK_BACKSPACE:
        if (*fresh) { memset(buf, 0, (size_t)len); c = 0; break; }
        if (c == len - 1 && buf[c]) { buf[c] = '\0'; break; }       /* the cursor stays on the last box once it is full */
        if (c > 0) { c--; memmove(buf + c, buf + c + 1, (size_t)(len - 1 - c)); buf[len - 1] = '\0'; }
        break;
    case UK_DEL:  memmove(buf + c, buf + c + 1, (size_t)(len - 1 - c)); buf[len - 1] = '\0'; break;
    case UK_LEFT: if (c > 0) { c--; } break;
    case UK_RIGHT: if (c < len - 1) { c++; } break;
    case UK_HOME: c = 0; break;
    case UK_END:  for (c = len - 1; c > 0 && !buf[c - 1]; c--) { } break;
    default:
        if (!ch || k->ctrl || k->alt) { return false; }
        if (*fresh) { memset(buf, 0, (size_t)len); c = 0; }
        buf[c] = ch;
        if (c < len - 1) { c++; }
        break;
    }
    *fresh = false;
    *cur = c;
    return true;
}

bool TextEdit_OnUsbKey(const usbkbd_key_t* k)
{
    if (Screen_Current() != &TextEdit_Screen) { return false; }
    if (k->usage == UK_ESC) { return te_key(BUTTON_F5_PRESSED, false); }
    if (k->usage == UK_ENTER || k->usage == UK_KP_ENTER) { return k->repeat || te_key(BUTTON_F1_PRESSED, false); }
    char ch = k->ch >= 'a' && k->ch <= 'z' ? (char)(k->ch - 32) : k->ch == ',' ? '.' : k->ch;
    const char* p = ch ? strchr(k_chars, ch) : NULL;
    if (!p || p - k_chars >= n_chars() || (E.slash_only && p == k_chars)) { ch = '\0'; }
    if (TextEdit_TypeKey(E.buf, E.len, &E.cur, &E.fresh, k, ch)) { E.bad = false; E.dirty = true; }
    return true;
}

void TextEdit_RegisterTouch(void) { Screen_SetTouchHandler(&TextEdit_Screen, te_touch); }

void TextEdit_Open(const char* title, const char* text, int max_len, bool slash_only,
                   bool (*done)(const char* text), const Screen* return_to)
{
    memset(&E, 0, sizeof(E));
    E.title = title;
    E.len = max_len < 1 ? 1 : max_len > TEXT_EDIT_MAX ? TEXT_EDIT_MAX : max_len;
    E.slash_only = slash_only;
    E.done = done;
    E.ret = return_to;
    E.fresh = true;
    snprintf(E.buf, (size_t)E.len + 1u, "%s", text);
    Screen_Switch(&TextEdit_Screen);
}
