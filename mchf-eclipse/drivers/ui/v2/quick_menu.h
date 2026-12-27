/* EA2OY fork - UI v2 mode-sensitive Quick Menu (long-press overlay/screen, 8 options). GPLv3. */
#ifndef QUICK_MENU_H
#define QUICK_MENU_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"
#include "menu_v2.h"

#ifdef __cplusplus
extern "C" {
#endif

#define QUICKMENU_MAX_ITEMS 8

typedef enum {
    QM_MODE_SSB = 0,
    QM_MODE_CW,
    QM_MODE_FTX,
    QM_MODE_SSTV,
    QM_MODE_DIGI,
    QM_MODE_FTX2,       /* second page of FT8 */
    QM_MODE_COUNT
} QuickMenuMode_t;

typedef enum {
    QM_OPT_NR = 1,
    QM_OPT_NB,
    QM_OPT_AGC,
    QM_OPT_FILTER,
    QM_OPT_POWER,
    QM_OPT_ATT_PRE,
    QM_OPT_THEME,
    QM_OPT_TIME_SYNC,
    QM_OPT_CW_WPM,
    QM_OPT_CW_DECODER,
    QM_OPT_CW_SIDETONE,
    QM_OPT_CW_BEACON,
    QM_OPT_FTX_PROTO,
    QM_OPT_FTX_AUTO,
    QM_OPT_FTX_PARITY,
    QM_OPT_SSTV_MODE,
    QM_OPT_SSTV_SAVE,
    QM_OPT_DIGI_MODE,
    QM_OPT_DIGI_AFC,
    QM_OPT_FTX_FINE,
    QM_OPT_FTX_CQ_TO,
    QM_OPT_FTX_SPOT,
    QM_OPT_FTX_ANSWER,
    QM_OPT_FTX_WATCH,
    QM_OPT_FTX_HOUND,
    QM_OPT_FTX_PAGE
} QuickMenuOptionId_t;

typedef struct QuickMenuItemDef {
    uint16_t    id;         /* QuickMenuOptionId_t */
    const char* label;
    const char* help;
} QuickMenuItemDef;

typedef struct QuickMenuBackend {
    void*           ctx;
    QuickMenuMode_t (*get_mode)(void* ctx);
    void            (*get_value)(void* ctx, QuickMenuMode_t mode, uint16_t opt_id,
                                 char* val_out, int val_cap, MenuV2Color_t* clr_out);
    /* delta == 0: toggle / trigger action; delta > 0 / < 0: step up / down */
    void            (*adjust)(void* ctx, QuickMenuMode_t mode, uint16_t opt_id, int delta);
    void            (*on_open_menu)(void* ctx);
    void            (*on_close)(void* ctx);
} QuickMenuBackend;

/* Lifecycle & rendering */
void QuickMenu_Init(const QuickMenuBackend* backend);
void QuickMenu_SetMode(QuickMenuMode_t mode);
QuickMenuMode_t QuickMenu_GetMode(void);
void QuickMenu_DrawFull(void);
void QuickMenu_Update(void);
void QuickMenu_Invalidate(void);
bool QuickMenu_IsActive(void);

/* Input handlers */
bool QuickMenu_OnKey(uint8_t key, bool hold);
void QuickMenu_OnEncoder(uint8_t enc, int delta);
bool QuickMenu_OnTouch(int x, int y, bool hold);

/* Profile & state inspection (for tests & integration) */
int  QuickMenu_GetProfileItems(QuickMenuMode_t mode, const QuickMenuItemDef** out_items);
int  QuickMenu_SelectedIndex(void);
/* Pre-selects the tile of option opt_id (QuickMenuOptionId_t) in the current profile; no-op if absent. */
void QuickMenu_FocusOption(uint16_t opt_id);
void QuickMenu_FocusFirst(void);
bool QuickMenu_GetTileCached(int index, char* label_out, int label_cap,
                             char* val_out, int val_cap, uint8_t* clr_out);

extern const Screen QuickMenu_Screen;

#ifdef __cplusplus
}
#endif

#endif /* QUICK_MENU_H */
