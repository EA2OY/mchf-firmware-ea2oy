/* EA2OY fork - UI v2 Icom-style value popup (OSD / toast) over the top of the scope. GPLv3.
 * Pure drawing + timing state, no radio access: the caller feeds values and the time. */
#ifndef UI_V2_OSD_H
#define UI_V2_OSD_H
#include <stdint.h>
#include <stdbool.h>

/* The popup hangs from the top edge of the scope area (y = 79) and covers 212 x 38 px. */
#define POP_X       54
#define POP_Y       Osd_Y()     /* the top of the scope: each panel has its own */
int     Osd_Y(void);
void    Osd_SetY(int y);
#define POP_W       212
#define POP_H       40
#define OSD_SHOW_MS 1500u    /* value popups */
#define OSD_MSG_MS  3000u    /* text messages (UiV2_Toast) */

enum { OSD_EV_NONE = 0, OSD_EV_FULL, OSD_EV_VALUE, OSD_EV_EXPIRED };

void    Osd_Reset(void);
/* Value popup. bar_pct 0..100, or < 0 for no bar. Same label + new value = value/bar refresh only. */
void    Osd_Show(const char* label, const char* value, int bar_pct, uint32_t now_ms);
/* One or two line message (lines separated by '\n'). */
void    Osd_ShowMsg(const char* text, uint32_t now_ms);
/* Expires the popup after its time-out (sets OSD_EV_EXPIRED). */
void    Osd_Tick(uint32_t now_ms);
bool    Osd_Visible(void);
/* Returns and clears the pending redraw event (OSD_EV_*). EXPIRED = caller must repaint the covered scope. */
uint8_t Osd_TakeEvent(void);
/* Draws the popup: full box, or only the value + bar when full == false. */
void    Osd_Draw(bool full);

#endif
