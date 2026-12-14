# P3 Integration Notes (Menu v2 + Quick Menu + Touch)

This document specifies the exact P12 hooks to connect `menu_v2.{h,c}` and `quick_menu.{h,c}` to UHSDR's existing menu model (`ui_menu.c`, `ui_menu_internal.c`, `ui_menu_structure.c`, `ui_driver.c`) without modifying `MenuDescriptor`, `MenuGroupDescriptor`, `UiMenu_UpdateItem`, or `ConfigEntryInfo`.

## 1. `MenuV2Backend` Adapter in `ui_menu_internal.c`

Define four thin adapter callbacks wrapping `groups[]`, `UiMenu_UpdateItem`, and `UiMenu_GetSystemInfo`:

```c
static bool uhsdr_get_entry(void* ctx, uint16_t group_id, int raw_index, MenuV2Entry* out)
{
    (void)ctx;
    const MenuDescriptor* e = &groups[group_id].entries[raw_index];
    if (e->kind == MENU_STOP) { return false; }
    out->menuId  = e->menuId;
    out->kind    = e->kind;
    out->number  = e->number;
    out->label   = e->label;
    out->help    = NULL;
    out->enabled = (e->enabled == NULL) ? true : (*e->enabled != 0);
    return true;
}

static void uhsdr_eval_item(void* ctx, uint16_t select, MenuV2Mode_t mode, int vrow, int var,
                            char* options, int options_cap,
                            const char** txt_ptr_out, uint32_t* clr_out)
{
    (void)ctx;
    (void)options_cap; /* UHSDR uses char options[32+] */
    UiMenu_UpdateItem(select, (MenuProcessingMode_t)mode, vrow, var, options, txt_ptr_out, clr_out);
}

static const char* uhsdr_eval_info(void* ctx, uint16_t info_item, uint32_t* clr_out)
{
    (void)ctx;
    return UiMenu_GetSystemInfo(clr_out, (int)info_item);
}
```

Initialize on entering menu mode (`UiAction_ToggleMenuMode` -> `MenuV2_Init(&uhsdr_backend)` and `Screen_Switch(&MenuV2_Screen)`).

## 2. Hook for the 7 Direct `UiMenu_DisplayValue` Calls

In `ui_menu.c` (`UiMenu_UpdateItem`), 7 direct calls to `UiMenu_DisplayValue(value, clr, pos)` occur mid-operation (lines 2411, 2437, 2451, 2470, 2473, 3558, 3590) for `"    Working"`, `"Restart"`, `" Started"`, `"Finished"`.

In `ui_menu_internal.c:376`, replace `UiMenu_DisplayValue` body when Menu v2 is active:

```c
void UiMenu_DisplayValue(const char* value, uint32_t clr, uint16_t pos)
{
    if (MenuV2_IsActive()) {
        MenuV2_SetRowStatus((int)pos, value, clr);
        return;
    }
    UiLcdHy28_PrintTextRight(ts.Layout->MENU_CURSOR_X - 4, ts.Layout->MENU_IND.y + (pos * 12), value, clr, Black, 0);
}
```

## 3. Navigation & Touch Routing in `ui_driver.c`

- **Encoders:**
  - `ENC2` (`ui_driver.c:3556`): forward `pot_diff` (respecting `FLAGS2_UI_INVERSE_SCROLLING`) to `MenuV2_OnEncoder(UIV2_ENC2, pot_diff)` or `QuickMenu_OnEncoder(UIV2_ENC2, pot_diff)`.
  - `ENC3` (`ui_driver.c:3844`): forward `pot_diff` to `MenuV2_OnEncoder(UIV2_ENC3, pot_diff)` or `QuickMenu_OnEncoder(UIV2_ENC3, pot_diff)`.
- **Softkeys (`F1..F5`):**
  - When `MenuV2_IsActive()`, dispatch `BUTTON_F1_PRESSED..BUTTON_F5_PRESSED` (short & hold) to `MenuV2_OnKey(key, hold)`.
  - When `QuickMenu_IsActive()`, dispatch `BUTTON_F1_PRESSED..BUTTON_F5_PRESSED` to `QuickMenu_OnKey(key, hold)`.
  - Long-press trigger on main screen (e.g. long-press on designated Quick Menu button or touch region) switches to `QuickMenu_Screen`.
- **Touchscreen (`ui_driver.c:6926` `UiDriver_HandleTouchScreen`):**
  - When `MenuV2_IsActive()` or `QuickMenu_IsActive()`, after `UiLcdHy28_TouchscreenHasProcessableCoordinates()` ensures valid `ts.tp->hr_x` / `ts.tp->hr_y` (320x240), forward `(ts.tp->hr_x, ts.tp->hr_y, is_long_press)` to `MenuV2_OnTouch(...)` / `QuickMenu_OnTouch(...)` and mark `ts.tp->state = TP_DATASETS_PROCESSED`.

## 4. Quick Menu Backend Binding

Wire `QuickMenuBackend` to UHSDR radio/DSP state:
- `get_mode`: map `ts.dmod_mode` + `ts.digital_mode` -> `QM_MODE_SSB`, `QM_MODE_CW`, `QM_MODE_FTX`, `QM_MODE_SSTV`, `QM_MODE_DIGI`.
- `adjust` / `get_value`: map `QM_OPT_*` to `ts.dsp.nr_strength`, `ts.nb_agc_time_const`, `ts.agc_wdsp_mode`, `ts.filter_path`, `ts.tx_power_factor`, `ts.rf_gain` / attenuator, `Gfx_SetTheme`, `Timesync_*` wizard, CW keyer WPM, FT8/SSTV controls.
