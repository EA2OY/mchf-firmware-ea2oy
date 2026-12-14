# P10 Integration Notes (for P12)

## Modules Added (`drivers/digimodes/wspr/`)
- `wspr.h` / `wspr.c` — WSPR-2 encoder (Type-1 callsign, 4-char grid, 0..60 dBm snapped to `{0,3,7}`), continuous-phase 4-FSK 48 kHz TX generator (`12000/8192` Hz tone spacing, `32768` samples/symbol), and even-minute UTC band-hopping scheduler.
- `beacon.h` / `beacon.c` — CW (5..40 WPM), QRSS slow-CW, and continuous-carrier FSKCW beacon encoder + keyer timing generator + 48 kHz raised-cosine audio generator.
- `elecraft_t1.h` / `elecraft_t1.c` — Elecraft T1 ATU remote protocol over the mcHF `KEY` jack (`PE1` Tip = DATA 1-wire bidirectional open-drain; `PE0` Ring = TUNE) plus `T1_Limiter` closed-loop 1 W auto-limiter.
- `tools_screens.h` / `tools_screens.c` — UI v2 `Screen` views (`SwrAnalyzerScreen`, `PropScannerScreen`, `SunBatteryScreen`) with touch handlers (`Screen_SetTouchHandler`) and physical F1–F5 / encoder bindings.

> All files compile automatically via `EA2OY_DIRS` in `include.mak` / `files.mak` with `-Wdouble-promotion`. Zero `.ccm` usage, zero `malloc`.

---

## 1. Elecraft T1 Hardware Wiring & HAL (`KEY` Jack)
In `basesw/mcHF/Inc/main.h`:
- `PADDLE_DIT_Pin = GPIO_PIN_1` on `GPIOE` (**`PE1`**, Tip) -> T1 **`DATA`** (bidirectional open-drain with pull-up).
- `PADDLE_DAH_Pin = GPIO_PIN_0` on `GPIOE` (**`PE0`**, Ring) -> T1 **`TUNE`** (active-low output pulse).

When Elecraft T1 ATU mode is enabled in menu/tools:
1. Disable normal CW paddle EXTI handling (`ads.paddles_active = false` in `uhsdr_board.h`) while T1 mode or T1 tune is active so `PE0`/`PE1` pulses do not key CW.
2. Provide `T1_Hal` callbacks:
   - `data_set_dir(output)`: switch `PE1` between `GPIO_MODE_OUTPUT_OD` (with pull-up) and `GPIO_MODE_INPUT` (with pull-up).
   - `data_write(high)`: `HAL_GPIO_WritePin(GPIOE, GPIO_PIN_1, high ? GPIO_PIN_SET : GPIO_PIN_RESET)`.
   - `data_read()`: `HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_1) == GPIO_PIN_SET`.
   - `tune_write(active)`: switch `PE0` to `GPIO_MODE_OUTPUT_OD` and drive LOW when `active == true`, release HIGH/input when `false`.
   - `now_us()`: `DWT->CYCCNT / (SystemCoreClock / 1000000u)` (ensure `CoreDebug->DEMCR` TRCENA and `DWT->CTRL` CYCCNTENA are enabled, as done in P4/P5/P11).
3. Call `T1_Poll(&g_t1)` from a 100–250 us timer tick or tight tune loop, and call `T1_SetBand(&g_t1, T1_BandFromFreqHz(freq_hz), true)` on band changes.

## 2. Closed-Loop 1 W Auto-Limiter & SWR Analyzer Hooks
- Register `ToolsSwrCallbacks` via `Tools_SwrSetCallbacks(&cb)`:
  - `set_freq_hz`: set VFO frequency (`df.tune_new`).
  - `set_tx_drive(tx_on, drive)`: key/unkey TX (using `RadioManagement_IsDigiTxMode()` predicate) and scale TX CW/carrier drive `0.0..1.0` (`ts.tx_power_factor` / `ads.tx_carrier_level`).
  - `read_coupler(&fwd_w, &swr)`: read real-time directional coupler forward power (Watts) and SWR (`swrm.fwd_pwr`, `swrm.vswr_calc`).
  - `on_t1_tune_start(freq_hz, band_id)`: call `T1_SendBandBlocking(&g_t1, band_id)` followed by `T1_TriggerTune(&g_t1, T1_TUNE_PULSE_MS)`.
- Call `Tools_SwrStep(10)` or `Tools_SwrStep(20)` every 10–20 ms from the main loop while `SwrAnalyzerScreen` is active.

## 3. WSPR TX & CW/QRSS Beacon Audio Hooks
- Include WSPR / Beacon / SWR-Sweep / T1-Tune modes in `RadioManagement_IsDigiTxMode()` and `RadioManagement_IsTxAtZeroIF()` (for audio-injected WSPR/FSKCW).
- In the 48 kHz TX audio ISR (`audio_driver.c`):
  - If `Wspr_TxActive()`, feed `Wspr_IsrTxSample48k()`.
  - Else if `Beacon_Active()`, feed `Beacon_IsrTxSample48k()` (or use `Beacon_IsKeyDown()` + `Beacon_TickMs()` for direct CW keyer path).
- In the main loop:
  - Feed `Wspr_SchedTick(&g_wspr_sched, Timesync_NowMs(), &dial_hz, &audio_hz, &dbm)` to hop bands on even-minute UTC boundaries (`WSPR_SCHED_TUNE_BAND` / `WSPR_SCHED_START_TX` / `WSPR_SCHED_STOP_TX`).

## 4. FT8 Propagation Scanner & Sun/Battery Hooks
- **Prop Scanner (`PropScannerScreen`)**:
  - Call `Tools_PropScanStep(Timesync_NowMs())` from the main loop.
  - When `Ftx_Step()` completes a slot while scanning, call `Tools_PropScanFeedDecodes(st->active_band, n_decodes, best_snr, Timesync_NowMs())`.
- **Sun & Battery (`SunBatteryScreen`)**:
  - Update UTC with `Tools_SetUtcMs(Timesync_NowMs())` and battery mV with `Tools_BatteryUpdate((uint16_t)(swrm.v_bat * 1000.0f))`.
  - Check `Tools_BatteryAlarmActive()` to surface low-battery warnings in the main status bar (`MainScreen_State()->volts_state = WPILL_ALERT`).
