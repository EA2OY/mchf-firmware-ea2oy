/* EA2OY fork - Digital text screen view (CW, NAVTEX, PSK, RTTY) on top of UI v2 gfx.h/screen.h. GPLv3.
 *
 * Features:
 *   - 8 visible scrolling lines out of a 32-line history buffer (no malloc, no CCM)
 *   - Mode, WPM / baud speed, SNR, lock status, and [HOLD] indicator
 *   - Tuning bar (-60..+60 Hz offset or CW tone offset) + optional CW envelope strip
 *   - HOLD (freeze text + decoder AFC/tone), CLR (clear text + DigiText ring), scrollback, EXIT
 */
#ifndef DIGITEXT_VIEW_H
#define DIGITEXT_VIEW_H

#include <stdint.h>
#include <stdbool.h>
#include "../../ui/v2/gfx.h"
#include "../../ui/v2/screen.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DTV_VIS_LINES   8
#define DTV_HIST_LINES  32
#define DTV_LINE_COLS   38
#define DTV_LINE_CAP    44

typedef enum {
    DTV_MODE_CW = 0,
    DTV_MODE_NAVTEX,
    DTV_MODE_PSK31,
    DTV_MODE_PSK63,
    DTV_MODE_PSK125,
    DTV_MODE_RTTY,
    DTV_MODE_DSC,
    DTV_MODE_COUNT
} dtv_mode_t;

/* what the application must do when something of the screen is touched */
typedef enum {
    DTV_ACT_MODE = 0,       /* PSK <-> RTTY */
    DTV_ACT_SPEED,          /* PSK / RTTY: next speed */
    DTV_ACT_SHIFT,          /* RTTY: next shift */
    DTV_ACT_CENTER,         /* tune the radio so that the signal is centred; value = its offset, Hz */
    DTV_ACT_KINDS           /* NAVTEX: the kinds not to show changed; value = mask */
} dtv_action_t;

extern const Screen DigiTextView_Screen;

void DigiTextView_Init(dtv_mode_t mode);
void DigiTextView_SetMode(dtv_mode_t mode);
dtv_mode_t DigiTextView_Mode(void);

void DigiTextView_SetFonts(const GfxFont* font_sm, const GfxFont* font_md);
void DigiTextView_SetExitCallback(void (*on_exit)(void));
void DigiTextView_SetActionCallback(void (*on_action)(dtv_action_t a, int value));
void DigiTextView_SetCwTarget(uint16_t hz);                     /* tone of a centred signal */
void DigiTextView_SetNavtex(uint8_t band, uint32_t now_min);    /* to know the repeated warnings */
void DigiTextView_SetHiddenKinds(uint16_t mask);
void DigiTextView_SetRtty(float baud, uint32_t shift_hz);

/* Update displayed metrics explicitly, or pull automatically from Cw2/Navtex/PskAfc via SyncFromDecoders(). */
void DigiTextView_SetMetrics(float speed, int tuning_hz, float snr_db, bool locked);
void DigiTextView_SyncFromDecoders(void);

void DigiTextView_SetHold(bool hold);
bool DigiTextView_IsHold(void);
void DigiTextView_Clear(void);
void DigiTextView_Scroll(int delta_lines);

/* Pull pending chars from DigiText_Get() into the line buffer (also called by Screen update()). */
void DigiTextView_PollText(void);

/* Copy currently visible lines (0..DTV_VIS_LINES-1) for testing/inspection. Returns line count. */
int  DigiTextView_GetVisibleLines(char out[DTV_VIS_LINES][DTV_LINE_CAP]);

#ifdef __cplusplus
}
#endif
#endif
