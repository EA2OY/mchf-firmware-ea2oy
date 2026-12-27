/* EA2OY fork - UI v2 widgets: pure drawing helpers on top of gfx.h. GPLv3.
 * Every widget redraws only inside its own rectangle and takes colours from Gfx_Theme(). */
#ifndef WIDGETS_H
#define WIDGETS_H
#include <stdint.h>
#include <stdbool.h>
#include "gfx.h"
#include "gfx_font.h"
#include "gfx_theme.h"

/* ---- layout constants of the main screen ---- */
#define WIDGET_STATUSBAR_Y   0
#define WIDGET_STATUSBAR_H   18
#define WIDGET_CLOCK_W       54
#define WIDGET_VOLT_W        34
#define WIDGET_SOFTKEY_Y     220
#define WIDGET_SOFTKEY_H     20
#define WIDGET_SOFTKEY_W     62
#define WIDGET_SOFTKEY_GAP   2
#define WIDGET_SOFTKEY_COUNT 5

/* ---- Pill: rounded label ---- */
enum { WPILL_OFF = 0, WPILL_ON, WPILL_OK, WPILL_WARN, WPILL_ALERT, WPILL_ACCENT };
int  Widget_PillWidth(const char* s, const GfxFont* f);                 /* text + 2*padding */
/* Explicit colours. surround = colour behind the pill (for anti-aliased corners). Returns width. */
int  Widget_Pill(int x, int y, int h, const char* s, const GfxFont* f,
                 uint16_t fg, uint16_t bg, uint16_t surround);
/* Themed state (WPILL_*). Returns width. */
int  Widget_PillState(int x, int y, int h, const char* s, const GfxFont* f,
                      uint8_t state, uint16_t surround);

/* ---- BarMeter: segmented S-meter style bar with peak-hold marker ---- */
typedef struct WScaleMark { int16_t pos; const char* label; } WScaleMark;  /* pos in 0..max */
typedef struct WBarMeter {
    int16_t x, y, w, h;          /* whole widget rect (bar + scale labels when marks != NULL) */
    int16_t max;                 /* full-scale value */
    uint8_t nseg;                /* number of segments (<= 64) */
    uint8_t warn_seg;            /* segments >= warn_seg are amber (0 = none) */
    uint8_t alert_seg;           /* segments >= alert_seg are red (0 = none) */
    const WScaleMark* marks;     /* optional scale labels below the bar */
    uint8_t nmarks;
    const GfxFont* font;         /* scale font (default Gfx_Font10 when NULL is NOT assumed: set it) */
    /* caller-owned redraw state; set drawn_val = -1 to force a full redraw */
    int16_t drawn_val, drawn_peak;
} WBarMeter;
/* Redraws the frame (when drawn_val < 0) and only the segments that changed. */
void Widget_BarMeter(WBarMeter* m, int value, int peak);

/* ---- SoftKeyBar: F1..F5 at y=220, 5 x 62 px with 2 px gaps ---- */
enum { WKEY_NORMAL = 0, WKEY_ACTIVE, WKEY_DISABLED };
void Widget_SoftKey(int index, const char* label, uint8_t state, const GfxFont* f);
void Widget_SoftKeys(const char* const labels[WIDGET_SOFTKEY_COUNT], uint8_t active_mask,
                     const GfxFont* f);

/* ---- ListView: rows of text with a selected-row highlight and a scroll thumb ---- */
typedef struct WListView {
    int16_t x, y, w;
    uint8_t row_h;               /* e.g. 16 */
    uint8_t rows;                /* visible rows */
    int16_t value_w;             /* width of the right-aligned value column (0 = none) */
    const GfxFont* font;
} WListView;
/* items/values arrays hold `count` entries (values may be NULL). first = index of the top row. */
void Widget_ListView(const WListView* lv, const char* const* items, const char* const* values,
                     int count, int first, int selected);
/* Redraws one visible row only (vrow = 0..rows-1), e.g. after the selection moved. */
void Widget_ListViewRow(const WListView* lv, const char* const* items, const char* const* values,
                        int count, int first, int selected, int vrow);
/* Returns the new `first` that keeps `selected` visible. */
int  Widget_ListViewScrollTo(const WListView* lv, int count, int first, int selected);

/* ---- StatusBar: top y=0 h=18 ---- */
typedef struct WPill { const char* text; uint8_t state; } WPill;   /* state: WPILL_* */
void Widget_StatusBar(const WPill* pills, int npills, const char* clock,
                      const char* volts, uint8_t volts_state);
void Widget_StatusBarClock(const char* clock);   /* update only the clock field */

/* ---- ValueBar: n cells "LABEL value" (encoder assignments), cell `active` is highlighted ---- */
void Widget_ValueBar(int x, int y, int w, int h, int n, const char* const* labels,
                     const char* const* values, int active, const GfxFont* f);

#endif
