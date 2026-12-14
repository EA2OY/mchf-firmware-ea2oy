# P6 Integration Notes (for P12)

## Files added by P6
- `tools/gen_cty.py` — generator script parsing `third_party/cty/cty.dat` (AD1C official country file).
- `mchf-eclipse/drivers/digimodes/ftx/ftx_cty.h/.c` — generated compact DXCC prefix table (340 DXCC entities, 1607 pruned prefixes, 24 prefixless exact overrides; ~16.5 KB flash, 0 RAM).
- `mchf-eclipse/drivers/digimodes/ftx/ftx_geo.h/.c` — Maidenhead 4/6-char locator -> lat/lon, great-circle Haversine distance (km) & bearing (deg), pure `float` math (`-Wdouble-promotion` clean).
- `mchf-eclipse/drivers/digimodes/ftx/ftx_qso.h/.c` — QSO sequencer (`MANUAL` / `SEMI` / `AUTO`), `CQ / REPLY / REPORT / R-RPT / RRR / RR73 / 73` state machine, caller priority selection (unworked + strongest SNR), session duplicate table, and `QsoRec` auto-logging with `TSRC_EEPROM_EST` / `TSRC_NONE` guard.
- `mchf-eclipse/drivers/digimodes/ftx/screen_ftx.h/.c` — Full-screen 320x240 FT8/FT4 UI implementing `Screen` (`screen.h`) + `Screen_SetTouchHandler`, differential redraws, 10-line decode list with country + km + caller highlighting, TX preview & AUTO status bar, F1-F5 softkeys (`CQ / RESPON. / AUTO / SOLO CQ / SALIR`), dial scroll, and ENC3 TX audio Hz control.

All new `.c` files live under `drivers/digimodes/ftx/`, which is compiled automatically by `files.mak` with `-Wdouble-promotion` and linked via `--gc-sections`. Zero `.ccm` usage, zero `malloc`.

---

## Runtime wiring in `ui_driver.c` / `MainTasks` (P12)

### 1. Entering FT8 / FT4 mode
1. Check clock state (`Timesync_NeedsConfirmation()`): if still `TSRC_NONE` or `TSRC_EEPROM_EST`, launch the P4 UTC sync wizard first (user may still skip with `OMITIR`, in which case P6 blocks auto-logging and displays the `HORA!` warning pill until confirmed).
2. Acquire the spectrum overlay and start the FTx modem (`ftx.h`):
   ```c
   uint32_t ovl_bytes = 0;
   void* ovl = Overlay_Acquire(OVL_FTX, &ovl_bytes);
   Ftx_StartEx(proto, ovl, ovl_bytes, ftx_sram_block, sizeof(ftx_sram_block));
   ```
3. Initialize `ScreenFtx`:
   ```c
   static bool hook_queue_tx(const char* msg, uint16_t hz, uint8_t parity, void* ctx) {
       (void)ctx;
       return Ftx_QueueTx(msg, hz, parity);
   }
   static void hook_cancel_tx(void* ctx) { (void)ctx; Ftx_TxCancel(); }
   static bool hook_log_qso(const QsoRec* rec, void* ctx) {
       (void)ctx;
       return Log_AppendEx(rec) == LOGERR_OK;
   }
   static uint64_t hook_now_ms(void* ctx) { (void)ctx; return Timesync_NowMs(); }
   static uint8_t  hook_time_src(void* ctx) { (void)ctx; return (uint8_t)Timesync_Source(); }

   ftx_qso_cfg_t qcfg = {0};
   snprintf(qcfg.my_call, sizeof(qcfg.my_call), "%s", cfg_my_call);
   snprintf(qcfg.my_grid, sizeof(qcfg.my_grid), "%s", cfg_my_grid);
   qcfg.proto        = proto;
   qcfg.dial_freq_hz = df.tune_new;
   qcfg.tx_audio_hz  = 1500;
   qcfg.auto_mode    = FTX_AUTO_SEMI;
   qcfg.dup_check    = true;

   ftx_qso_hooks_t hooks = {
       .queue_tx  = hook_queue_tx,
       .cancel_tx = hook_cancel_tx,
       .log_qso   = hook_log_qso,
       .now_ms    = hook_now_ms,
       .time_src  = hook_time_src,
       .ctx       = NULL
   };
   ScreenFtx_Init(&qcfg, &hooks);
   ScreenFtx_SetCallbacks(&ftx_ui_cb);
   Screen_Switch(&FtxScreen);
   ```

### 2. Main loop (`UiDriver_MainTasks`) while `Screen_Current() == &FtxScreen`
- Drive `Ftx_Step(2500)`: when it returns `true`, pull decodes and feed P6 + P4 DT corrector:
  ```c
  if (Ftx_Step(2500)) {
      ftx_decode_t decs[FTX_MAX_DECODES];
      int n = Ftx_Decodes(decs, FTX_MAX_DECODES);
      ftx_stats_t st;
      Ftx_GetStats(&st);
      ScreenFtx_FeedDecodes(st.slot_utc_s, decs, n);
      /* Also feed DT to Timesync_FeedFtxDt() */
  }
  ```
- Notify TX completion when `Ftx_TxActive()` transitions `true -> false`:
  ```c
  FtxQso_OnTxSent(ScreenFtx_Qso(), current_tx_slot_utc_s);
  ```
- Update `ScreenFtx_State()`:
  - `freq_hz`, `proto`, `s_val`, `s_dbm`, `tx_active`, `tx_queued = Ftx_TxDue()`, `slot_progress = Ftx_Progress()`, `utc_ms = Timesync_NowMs()`, `time_src = (uint8_t)Timesync_Source()`, `time_unc_ms = Timesync_UncertaintyMs()`.
- Call `Screen_Update();` (only dirty boxes are redrawn; 1-second UTC tick updates only the 55 px clock box).

### 3. Exiting FT8 / FT4 (`FtxScreenCallbacks.on_exit`)
1. `Ftx_TxAbort();`
2. `Ftx_Stop();`
3. `Overlay_Release(OVL_FTX);`
4. `Screen_Switch(&MainScreen);`

### 4. Keypad, Encoders & Touchscreen
- Forward `Screen_OnKey(key, hold)` (F1–F5 mapped directly; long-press F1 fires `on_ft_menu(true)`).
- Forward `Screen_OnEnc(enc, delta)` (`ENCFREQ` scrolls decode list; `ENC3` adjusts TX audio Hz in 10 Hz steps within `200..2500`).
- Forward calibrated touch `(x, y, hold)` via `Screen_OnTouch(x, y, hold)`:
  - Tapping a decode row selects it; tapping the already-selected row (or long-press) replies via `FtxQso_ReplyTo`.
  - Tapping F1–F5 triggers the corresponding softkey.
  - Tapping the clock/uncertainty field opens SYNC / FT menu (`on_ft_menu(true)`).
