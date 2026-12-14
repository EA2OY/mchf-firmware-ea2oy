/* EA2OY fork - "HORA UTC" assistant, UI independent state machine. GPLv3.
 * The UI feeds encoder/keys in and renders Wizard_GetView(); nothing here draws.
 * Texts are plain ASCII (no accents) for the LCD font. */
#ifndef TIMESYNC_WIZARD_H
#define TIMESYNC_WIZARD_H
#include <stdint.h>
#include <stdbool.h>
#include "timesync_util.h"
#include "tsig_detect.h"

typedef enum {
    WIZ_CLOSED = 0,
    WIZ_MENU,          /* choose SYNC / EDIT / RADIO / OMIT */
    WIZ_EDIT,          /* encoder edits the selected field, OK -> next field */
    WIZ_ARMED,         /* edited time is waiting for the OK press at second :00 */
    WIZ_RADIO_SEL,     /* choose station (RWM / WWV / WWVH) */
    WIZ_RADIO,         /* searching for the minute marker */
    WIZ_RADIO_FAIL,    /* timeout; any key returns to the menu */
    WIZ_DONE,          /* clock set, assistant finished */
    WIZ_OMITTED        /* user skipped; clock still unconfirmed */
} wiz_state_t;

typedef enum { WIZ_ACT_SYNC = 0, WIZ_ACT_EDIT, WIZ_ACT_RADIO, WIZ_ACT_OMIT, WIZ_ACT_COUNT } wiz_action_t;
typedef enum { WIZ_F_HOUR = 0, WIZ_F_MIN, WIZ_F_DAY, WIZ_F_MON, WIZ_F_YEAR, WIZ_F_COUNT } wiz_field_t;

#define WIZ_TEXT_LEN        28
#define WIZ_RADIO_TIMEOUT_S 120
#define WIZ_DEFAULT_YEAR    2026

typedef struct {
    wiz_state_t state;
    const char *title;                    /* "HORA UTC" */
    const char *items[WIZ_ACT_COUNT];     /* menu labels (WIZ_MENU) */
    uint8_t     sel;                      /* menu item / edit field / station index */
    char        l1[WIZ_TEXT_LEN];         /* status lines to print */
    char        l2[WIZ_TEXT_LEN];
    char        l3[WIZ_TEXT_LEN];
    uint8_t     progress;                 /* 0..100 radio search */
    uint8_t     finished;                 /* DONE or OMITTED: the UI may close the screen */
    tsu_civil_t edit;                     /* edited date/time (EDIT/ARMED) */
} wiz_view_t;

bool Wizard_NeedsToShow(void);            /* true when entering FT8/FT4 and the clock is unconfirmed */
void Wizard_Open(void);
void Wizard_Close(void);
void Wizard_Encoder(int delta);
void Wizard_Ok(void);
void Wizard_Back(void);
void Wizard_Tick(void);                   /* main loop, only needed while WIZ_RADIO */
wiz_state_t Wizard_State(void);
void Wizard_GetView(wiz_view_t *v);

#endif
