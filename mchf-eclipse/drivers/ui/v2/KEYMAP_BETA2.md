# EA2OY Beta 2 - main-screen key / touch audit (UI v2 vs native UHSDR)

Rule: native state is the single source of truth. On the main screen v2 only intercepts F1..F5 (they are the
v2 softkeys); every other key and all three encoders still run the **native** handlers, and the v2 screen shows the
result by diffing the native snapshot (`UiV2Radio_GetSnapshot`). Any user-facing change - from keys, touch or CAT -
raises the value popup (A3); S-meter, clock, voltage and values that flip with PTT/TUNE never do.

## Hardware keys (native table `keyactions_normal`, ui_driver.c)

| Key | Short press (native) | Hold (native) | What v2 shows / does now |
|-----|----------------------|---------------|--------------------------|
| F1 | menu toggle | save configuration | v2 softkey MENU: short = Quick Menu, hold = Menu v2. **Save config moved to a long press on the clock/voltage area** (message "Saving settings ..." via popup). |
| F2 | lower meter snapshot (`sc.snap`) | next lower meter (SWR/AUDIO/ALC) | **v2 physical F2 = SPLIT** (short). **Hold = SNAP CARRIER** (`sc.snap`, native F2 + toast "SNAP CARRIER"; tunes to the detected carrier in CW/AM/SAM/BPSK with the tune helper enabled). Meter selection moved to touch on the meter (`UiAction_ChangeLowerMeterUp`): highlighted row + popup "TX METER". |
| F3 | split / memory-mode toggle | VFO<->memory | **v2 physical F3 = VFO A/B** (short toggle, hold copy A->B). Split is on v2 F2. Memory mode (`ToggleVfoMem`): **long press on the meter area** (toast "MEMORY MODE"/"VFO MODE"); a "MEM" pill appears in the VFO header while active. |
| F4 | VFO A/B toggle | copy VFO A->B | **v2 physical F4 = TUNE** (T1 aware); hold = native TX-disable toggle (was native F5-hold): power pill grey + popup "TX DISABLED". VFO A/B / copy live on v2 F3: popup "VFO", copy posts "VFO A -> VFO B" (`UiAction_CopyVfoAB`, was a hidden 3 s HAL_Delay). |
| F5 | tune | TX disable | **v2 physical F5 = MODO+** (next demod mode), hold = APPS launcher. Tune is on v2 F4, TX disable on v2 F4-hold. |
| G1 | next demod mode | alternative mode | native; mode pill + popup "MODE". |
| G2 | next DSP mode | DSP on/off | native; NR pill, popup "DSP" (OFF / NR / A-NTC / NR+NTC / M-NTC / PEAK), ENC2 cell. |
| G3 | next power level | - | native; **power pill in the VFO header** + popup "TX POWER" with bar. |
| G4 | next filter | `filter_path_change` / FM tone burst | native; filter pill + popup "FILTER". The `filter_path_change` flag has no indicator in v2 (it only changes what the next G4 press does). FM tone burst works. |
| M1 | next ENC1 function (AF, RTTY baud, sidetone, compression) | keyer F-key set on/off | native; ENC1 cell + popup. Hold toggles the keyer F-key set: on the v2 main screen F1..F5 then **fall through to the native keyer set** (F1..F3 macros, F5 TX/RX) and the v2 softkeys mirror the native keyer labels (macro captions / "empty" / "REC", F4 "--", F5 "TXRX U/B"). Secondary v2 screens keep their own F1..F5. Touch long-press on cell 1 still ignores it (use the physical M1 hold). |
| M2 | next ENC2 function (RF/SQL, NB or AGC mode, NR, notch f, peak f, bass, treble, RTTY shift) | NB box on/off | native; ENC2 cell + popup. Hold toggles `DSP_NB_ENABLE`: visible as NB vs AGC-mode in the ENC2 cell. |
| M3 | next ENC3 function (RIT, CW speed, input gain, PSK speed) | TX audio source | native; ENC3 cell + popup; source also shown in the TX pill ("TX MIC") and popup "TX INPUT". |
| STEP- / STEP+ | tuning step down / up | temporary step (press-and-hold); both held = frequency lock | native; step underline under the edited digit (warn colour = temporary step), compact step label, popup "TUNING STEP"; lock: "LOCK" pill, dimmed digits, popup "FREQ LOCK". |
| BAND- / BAND+ | band down / up | -/+ 48 kHz/zoom jump; both = scope/waterfall toggle | native (standard-frequency digital modes keep the v2 stepping); band pill + popup "BAND", scope follows frequency. Scope/waterfall toggle: **not shown** (v2 has a fixed scope+waterfall layout). |
| PWR | backlight level | power off (+BAND-: LCD stealth, +BAND+: off without save) | native; power-off sequence draws its own text (screen is going dark anyway). |

## Encoders

| Encoder | v2 |
|---------|----|
| ENC1 / ENC2 / ENC3 | encoder bar cell = function currently under the knob (`ts.enc_one/two/thr_mode`), native labels and values; the cell used/selected last is highlighted; popup with bar and range. The native UI shows two boxes per encoder (AF + lower box, RIT + lower box); v2 shows the function under the knob large and, for ENC1 and ENC3, the other box of the pair as a short dimmed text at the right of the cell (e.g. `AF 12  CMP08`, `RIT 0  WPM22`). ENC2 shows only the selected function. Press M1/M2/M3 or touch the cell to cycle. |
| Frequency | big digits + step underline (native `df.tuning_step`). |

## Touch (v2 layout)

| Zone | Short | Long |
|------|-------|------|
| Status-bar pills | act on the setting (mode next, filter next, AGC next, NR/NB toggle, ATT toggle, APPS) | Quick Menu with that setting pre-selected (mode pill: plain Quick Menu) |
| Clock / voltage | time-sync wizard | native save configuration |
| VFO header: A/B pill area | VFO A/B toggle | copy A->B |
| VFO header: power pill | native next power level | one level down |
| Frequency MHz / kHz digits | v2 band selector (native virtual keypad cannot receive touches while v2 owns the screen) | same |
| Frequency last 3 digits (100/10/1 Hz) | native `UiAction_ChangeFrequencyToNextKhz` (round down to kHz, ignored when locked) | same |
| Meter | native lower-meter mode up | memory mode toggle (`ToggleVfoMem`): "MEM" pill + toast |
| Scope / waterfall | native touch-tune | zoom step |
| Encoder cell | M1/M2/M3 press (cycles the function) + popup | M2: NB box toggle, M3: TX audio source (M1-hold ignored, see above) |
| F1..F5 softkeys | see F1..F5 above | see above |

## Messages that used to be dropped

`UiDriver_ShowTxErrorMessages` (no TX power / no bias; was a legacy draw + 3 s blocking delay under v2),
`UiAction_CopyVfoAB`, `UiDriver_SaveConfiguration` now call `UiV2_Toast()` (two-line popup over the scope, 3 s).
`UiDriver_DisplayMessageStart/Stop` remain no-ops under v2 (they only cleared/re-inited the legacy scope).

## Decoder text

RTTY, BPSK (PSK) and the CW decoder write through `UiDriver_TextMsgPutChar()` (may be called from the audio/ISR
context: it only buffers). The main loop copies the line with `UiDriver_TextMsgGet()` and draws it in a 14 px strip at
the bottom of the waterfall while one of these decoders is active. `UiDriver_TextMsgClear()` no longer draws under v2.
