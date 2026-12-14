# EA2OY P4 - integration hooks (timesync)

None of the existing files were touched by P4. Everything below must be added by the integration
package. `#include "timesync.h"` (and `"tsig_detect.h"`, `"timesync_wizard.h"` where needed); the
directory `drivers/timesync` is already in the include path and all its `.c` files are built.

Priorities / contexts: `Timesync_IsrFrames` and `Tsig_FeedBlock12k` run in the I2S DMA callback
(IRQ priority 2). Everything else is main loop. `Timesync_NowMs()` may be called from main loop or
from IRQs of **lower or equal** priority than the I2S IRQ; from a higher priority IRQ use
`Timesync_FramesIsr()` instead (the seqlock reader would spin on a preempted writer, bounded to 64
retries).

**Include order:** the firmware has `typedef int bool;` (hardware/uhsdr_types.h) while `<stdbool.h>`
(pulled in by `timesync.h`) defines `bool` as `_Bool`. In every file that adds hooks, put
`#include "timesync.h"` / `"tsig_detect.h"` / `"timesync_wizard.h"` **after** `uhsdr_board.h`
(never before), and keep `bool` out of any struct shared across the boundary (the wizard view uses
`uint8_t`). `timesync_store.[ch]` avoids stdbool entirely for the same reason.

## 1. Initialisation (`src/uhsdr_main.c`, after `ConfigStorage_Init();` at ~line 373)

```c
    ConfigStorage_Init();
    /* EA2OY P4 */
    Timesync_Init();
    if (SerialEEPROM_eepromTypeDescs[ts.ser_eeprom_type].supported) { Tsstore_SetType(ts.ser_eeprom_type); }
    (void)Timesync_LoadEstimate();      /* source = TSRC_EEPROM_EST, NOT synced */
```
`ts.ser_eeprom_type` is set inside `ConfigStorage_Init()` (`misc/config_storage.c:190`). It must be
before the codec/I2S DMA is started (`AudioDriver_Init()` ~line 401 / codec start) so that the frame
counter is zero-based and `Timesync_IsrFrames` never runs before `Timesync_Init`.
Add `#include "timesync_store.h"` (declares `Tsstore_SetType`). The shim does not include
`uhsdr_board.h` on purpose (LTO then warns `type of 'ts' does not match`).

## 2. I2S block callback (`drivers/audio/codec/uhsdr_hw_i2s.c`, `MchfHw_Codec_HandleBlock`)

Directly after `ts.audio_int_counter++;` (line ~86) and before `AudioDriver_I2SCallback(...)`:

```c
    Timesync_IsrFrames(IQ_BLOCK_SIZE);   /* 32 frames @ 48 kHz; runs in RX and TX */
```
(`IQ_BLOCK_SIZE` is 32 on this build; use the literal `32` if the macro differs.) The order matters:
the detector assumes the counter already contains the current block.

## 3. 12 kHz audio feed (`drivers/audio/audio_driver.c`, RX processor)

Inside `if (sampleRateDecim == 12000) { ... }` (~line 2538), next to the RTTY/PSK hooks:

```c
        if (Tsig_Status()->state == TSIG_SEARCHING) {      /* cheap test; or keep a static volatile flag */
            Tsig_FeedBlock12k(a_buffer[0], blockSizeDecim); /* 8 floats, after AGC + biquad */
        }
```
`Tsig_FeedBlock12k` latches the start frame itself on the first block after `Tsig_Start()`
(it needs to be called while armed even if the state test above is replaced by an unconditional
call: it returns immediately when idle). Notes for the user guide: use USB (or AM) with a **wide**
filter (>= 2.4 kHz, not a CW filter) - the noise reference bins sit 400 Hz either side of the tone;
AGC fast or off; the BFO offset must equal the `tone_hz` given to `Tsig_Start` (RWM default 1000 Hz;
WWV/WWVH carrier tuned 1 kHz low in USB gives 1000 Hz tick/tone; for WWVH use 1200).

## 4. Main loop (`drivers/ui/ui_driver.c`, `UiDriver_TaskHandler_MainTasks`, ~line 7359)

At the top, together with `CatDriver_HandleProtocol();`:

```c
    Wizard_Tick();                 /* drives Tsig_Step() while the wizard is searching (WIZ_RADIO) */
```
If the detector is started by something other than the wizard, call `Tsig_Step();` here instead.
Both are O(48 bins) at most per call and return immediately when idle.

## 5. Power-down (`drivers/ui/ui_driver.c`, `UiDriver_PowerDownCleanup`, ~line 4899)

Right after `UiConfiguration_SaveEepromValues();` (inside `if(saveConfiguration)`) - or before it
unconditionally; the clock estimate is independent of the config save flag:

```c
    if (ts.txrx_mode == TRX_MODE_RX) { Timesync_SaveEstimate(); }  /* 16 bytes at EEPROM 0x1800; shares the I2C bus with the codec */
```
(In TX the codec I2C traffic must not be disturbed; if power-down can happen in TX, skip the save.)

## 6. CAT (`drivers/cat/cat_driver.c`, `CatDriver_HandleProtocol` switch, ~line 1300)

New opcode in the `FT817_*` enum (~line 723), e.g. `FT817_SET_UTC = 0xA5` (any free opcode; UHSDR
extended opcodes are handled in the same switch after `FT817_NOOP`). Command layout: 4 bytes P1..P4 =
Unix seconds big-endian, then the opcode. Handler:

```c
        case FT817_SET_UTC: {
            const uint32_t u = ((uint32_t)ft817.req[0] << 24) | ((uint32_t)ft817.req[1] << 16)
                             | ((uint32_t)ft817.req[2] << 8)  |  (uint32_t)ft817.req[3];
            resp[0] = Timesync_CatSetUnix(u) ? 0x00 : 0xF0;
            bc = 1;
            break; }
```
The CAT PC should send the command right after a second tick; the receiver stores `unix*1000+500` ms
with 500 ms uncertainty (the fractional second is unknown). `Timesync_Source()` becomes `TSRC_CAT`.

## 7. FT8/FT4 decoder (digimode FTX package)

After each slot's decode, build `int16_t dt[]` = DT of every decode in **10 ms units** (WSJT-X sign:
positive = our clock early; if the decoder reports seconds as float, `dt = (int16_t)lroundf(dt_s*100)`):

```c
    Timesync_FeedFtxDt(dt, n, proto /* 0 FT8, 1 FT4 */);
```
The decoder must derive slot boundaries from `Timesync_NowMs()` and `Tsu_SlotPhaseMs/Parity`.
`FTX_DT_REF_10MS` (timesync.h, default 0) is the nominal DT of a correctly timed station - calibrate
in the field (the decoder's own DT convention may include a +0.5 s nominal start).

## 8. UI package (wizard, status, logging)

- When entering FT8/FT4: `if (Wizard_NeedsToShow()) Wizard_Open();`. Feed the encoder with
  `Wizard_Encoder(delta)`, the keys with `Wizard_Ok()` / `Wizard_Back()`, render `Wizard_GetView()` at
  ~10 Hz until `view.finished`. `Wizard_Close()` on leaving the screen (stops a running search).
- QSO log: refuse or flag a record while `Timesync_NeedsConfirmation()` is true. Use
  `Timesync_NowMs()` + `Tsu_MsToCivil()`, `Tsu_FormatTime/Date/Iso` for stamps.
- Status line: `Timesync_Source()`, `Timesync_UncertaintyMs()`, `Timesync_IsSynced()`.

## 9. Calibration constants (override with `-D` or edit the headers)

| constant | file | meaning |
|---|---|---|
| `TSIG_PATH_DELAY_MS` | tsig_detect.h | delay of the audio path (DMA half buffer, decimation, AGC/filters) between the antenna edge and the 12 kHz block; measure with a signal generator keyed on a second boundary |
| `TSIG_PROP_DELAY_RWM_MS` / `_WWV_MS` | tsig_detect.h | ground-wave/skywave delay, 10 / 30 ms defaults |
| `FTX_DT_REF_10MS` | timesync.h | nominal FT8 DT of well synchronised stations |
| `TSIG_MIN_CONF`, `TSIG_WWV_REQUIRE_PAIR` | tsig_detect.h | lock threshold; WWV needs two minute tones 60 s apart (default) |

## 10. Memory

Static RAM added: about 850 bytes `.bss` (detector ring 512 B + state), ~1 byte `.data`; no `.ccm`.
CPU in the I2S ISR: 3 multiply-accumulates per 12 kHz sample while searching (36 kMAC/s) plus two
`log2f` per 10 ms; nothing while idle apart from one volatile test.
