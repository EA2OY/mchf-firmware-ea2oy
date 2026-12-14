/* EA2OY fork - UI v2 full-screen Menu renderer & navigator over UHSDR MenuDescriptor model. GPLv3. */
#ifndef MENU_V2_H
#define MENU_V2_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Layout geometry on 320x240 LCD */
#define MENUV2_HEADER_Y       0
#define MENUV2_HEADER_H       20
#define MENUV2_LIST_Y         20
#define MENUV2_ROW_H          20
#define MENUV2_VISIBLE_ROWS   9
#define MENUV2_FOOTER_Y       200
#define MENUV2_FOOTER_H       20
#define MENUV2_SOFTKEY_Y      220
#define MENUV2_SOFTKEY_H      20

#define MENUV2_MAX_DEPTH      8
#define MENUV2_MAX_GROUP_ENTRIES 128

/* Portable encoder IDs matching drivers/ui/encoder/ui_rotary.h (enum EncoderId) */
#ifndef UIV2_ENC_IDS_DEFINED
#define UIV2_ENC_IDS_DEFINED
enum {
    UIV2_ENC1    = 0,
    UIV2_ENC2    = 1,
    UIV2_ENC3    = 2,
    UIV2_ENCFREQ = 3
};
#endif

/* Portable button IDs matching hardware/uhsdr_keypad.h */
#ifndef UIV2_KEY_IDS_DEFINED
#define UIV2_KEY_IDS_DEFINED
enum {
    UIV2_KEY_F3 = 9,
    UIV2_KEY_F1 = 10,
    UIV2_KEY_F2 = 11,
    UIV2_KEY_F4 = 12,
    UIV2_KEY_F5 = 14
};
#endif

/* Entry kinds matching mchf-eclipse/drivers/ui/menu/ui_menu_internal.h (enum MENU_KIND) */
typedef enum {
    MENUV2_KIND_STOP = 0,
    MENUV2_KIND_ITEM,
    MENUV2_KIND_GROUP,
    MENUV2_KIND_INFO,
    MENUV2_KIND_SEP,
    MENUV2_KIND_BLANK,
    MENUV2_KIND_TEXT
} MenuV2Kind_t;

/* Processing modes matching mchf-eclipse/drivers/ui/menu/ui_menu.h (MenuProcessingMode_t) */
typedef enum {
    MENUV2_MODE_RENDER = 0,     /* MENU_RENDER_ONLY */
    MENUV2_MODE_CHANGE,         /* MENU_PROCESS_VALUE_CHANGE */
    MENUV2_MODE_SETDEFAULT      /* MENU_PROCESS_VALUE_SETDEFAULT */
} MenuV2Mode_t;

/* Semantic value/status colour tags mapped onto Gfx_Theme() */
typedef enum {
    MENUV2_CLR_NORMAL = 0,
    MENUV2_CLR_ACCENT,
    MENUV2_CLR_OK,
    MENUV2_CLR_WARN,
    MENUV2_CLR_ALERT,
    MENUV2_CLR_DIM
} MenuV2Color_t;

/* View of a single MenuDescriptor entry returned by the backend adapter */
typedef struct MenuV2Entry {
    uint16_t    menuId;
    uint16_t    kind;       /* MENUV2_KIND_* */
    uint16_t    number;     /* item id, group id, or info id */
    const char* label;
    const char* help;       /* optional short description for footer (NULL if none) */
    bool        enabled;
} MenuV2Entry;

/* Adapter connecting MenuV2 to UHSDR's MenuDescriptor / UiMenu_UpdateItem model (or PC mocks) */
typedef struct MenuV2Backend {
    void*       ctx;
    const char* root_title; /* e.g. "Menu"; NULL defaults to "Menu" */
    /* Populate *out for raw entry `raw_index` inside `group_id`. Return false at MENU_STOP. */
    bool        (*get_entry)(void* ctx, uint16_t group_id, int raw_index, MenuV2Entry* out);
    /* Evaluate/update a MENU_ITEM (maps directly to UiMenu_UpdateItem). */
    void        (*eval_item)(void* ctx, uint16_t select, MenuV2Mode_t mode, int vrow, int var,
                             char* options, int options_cap,
                             const char** txt_ptr_out, uint32_t* clr_out);
    /* Evaluate a MENU_INFO entry (maps directly to UiMenu_GetSystemInfo). */
    const char* (*eval_info)(void* ctx, uint16_t info_item, uint32_t* clr_out);
    /* Called when user exits MenuV2 (F5 EXIT or F1 BACK from root). Optional (may be NULL). */
    void        (*on_exit)(void* ctx);
} MenuV2Backend;

/* Lifecycle & rendering */
void MenuV2_Init(const MenuV2Backend* backend);
void MenuV2_OpenGroup(uint16_t group_id, const char* title);
void MenuV2_DrawFull(void);
void MenuV2_Update(void);
void MenuV2_Invalidate(void);
bool MenuV2_IsActive(void);

/* Input handlers (buttons, encoders, touchscreen) */
bool MenuV2_OnKey(uint8_t key, bool hold);
void MenuV2_OnEncoder(uint8_t enc, int delta);
bool MenuV2_OnTouch(int x, int y, bool hold);

/* Row status-text hook for the 7 direct UiMenu_DisplayValue() calls inside UiMenu_UpdateItem() */
void MenuV2_SetRowStatus(int vrow, const char* value, uint32_t uhsdr_clr);

/* Optional transient footer status text */
void MenuV2_SetFooterStatus(const char* text, MenuV2Color_t clr_tag);

/* Map a UHSDR RGB565 colour constant (White/Green/Red/Orange/Yellow/Blue/Grey) to semantic tag */
MenuV2Color_t MenuV2_MapUhsdrColor(uint32_t uhsdr_clr);

/* Inspection helpers (used by tests & diagnostics) */
int         MenuV2_VisibleCount(void);
int         MenuV2_SelectedIndex(void);
int         MenuV2_FirstIndex(void);
int         MenuV2_Depth(void);
uint16_t    MenuV2_CurrentGroup(void);
const char* MenuV2_Breadcrumb(void);
bool        MenuV2_GetRowCached(int vrow, char* label_out, int label_cap,
                                char* val_out, int val_cap, uint8_t* clr_out);

extern const Screen MenuV2_Screen;

#ifdef __cplusplus
}
#endif

#endif /* MENU_V2_H */
