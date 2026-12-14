# P2 Integration Notes (for P12)

## Files added / modified by P2
- `drivers/ui/v2/screen.h` (modified: added `Screen_Update`, `Screen_OnKey`, `Screen_OnEnc`, `Screen_SetTouchHandler`, `Screen_OnTouch` while keeping `struct Screen` unchanged for zero-warning compatibility with `digitext_view.c`)
- `drivers/ui/v2/screen.c` (new: screen manager)
- `drivers/ui/v2/bandplan_iaru_r1.h/.c` (new: IARU Region 1 HF 160m..10m bandplan from `third_party/iaru/hf_r1_bandplan.pdf`, effective 16 Oct 2020)
- `drivers/ui/v2/screen_main.h/.c` (new: Icom-style 320x240 main screen with differential updates, S/Po/SWR/ALC meter, IARU R1 bandplan bar, out-of-band TX warning banner, and touch hit-testing)

## Build integration (`files.mak` / `f4-files.mak`)
Add to `SRC`:
- `drivers/ui/v2/gfx.c`
- `drivers/ui/v2/gfx_theme.c`
- `drivers/ui/v2/widgets.c`
- `drivers/ui/v2/gfx_fonts_gen.c`
- `drivers/ui/v2/screen.c`
- `drivers/ui/v2/bandplan_iaru_r1.c`
- `drivers/ui/v2/screen_main.c`

## Runtime hooks in `ui_driver.c` / `MainTasks`
1. **Init**:
   - `MainScreen_InitDefaults(MainScreen_State());`
   - Register `MainScreenCallbacks` via `MainScreen_SetCallbacks(&cb);`
   - `Screen_Switch(&MainScreen);`
2. **Main loop (`UiDriver_MainTasks` / `UiDriver_TaskHandler`)**:
   - Fill `MainScreen_State()` from radio state (`df.tune_new`, `ts.dmod_mode`, `ts.txrx_mode`, `sm`, `swrm`, `sd`, `Timesync_NowMs()`).
   - Call `Screen_Update();` (only dirty regions are redrawn; UTC clock tick updates only the 60x13 clock box).
   - Note: `sd.waterfall` rows are 256 px wide (`wfall_w = 256, wfall_stride = 256`); `screen_main.c` scales them automatically to 316 px.
3. **Keypad & Encoders**:
   - Forward button presses/holds to `Screen_OnKey(key, hold)`.
   - Forward encoder deltas (`ENC1..ENC3`, `ENCFREQ`) to `Screen_OnEnc(enc, delta)`.
4. **Touchscreen (`UiLcdHy28_TouchscreenHasProcessableCoordinates`)**:
   - Map raw touch coordinates via existing calibration to `(x, y)` in `0..319 x 0..239` and call `Screen_OnTouch(x, y, hold)`.
5. **Out-of-band TX check**:
   - `BandPlan_IsTxAllowed(freq_hz)` returns `false` outside IARU R1 HF allocations (`160m..10m`) and inside exclusive IBP beacon / guard segments (`14099-14101`, `18109-18111`, `21149-21151`, `24929-24931`, `28190-28300`, `29510-29520 kHz`).
