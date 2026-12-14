# timesync - software UTC clock for the EA2OY fork

The mcHF has no RTC crystal, so UTC is derived from the codec sample clock (48 kHz I2S, accurate to
the crystal tolerance) plus an offset that is set by one of several sources:

| source (`tsrc_t`) | how | uncertainty |
|---|---|---|
| `TSRC_EEPROM_EST` | last time saved at power-down (EEPROM 0x1800), **unconfirmed** | unknown |
| `TSRC_MANUAL` | wizard "SYNC" (snap to :00/:15/:30/:45) or hand-edited time | 300 ms |
| `TSRC_CAT` | PC sets clock via CAT (unix seconds) | 500 ms |
| `TSRC_FT8` | median DT of decoded FT8/FT4 stations | 40..200 ms |
| `TSRC_RWM`, `TSRC_WWV` | minute marker of a time-signal station | 40..80 ms |

`Timesync_NeedsConfirmation()` is true for `NONE` and `EEPROM_EST`: the QSO log must refuse or flag
records. `Timesync_IsSynced()` is true for every source above `EEPROM_EST`.

## Files

| file | content |
|---|---|
| `timesync.[ch]` | frame counter (seqlock, two 32 bit words), UTC read/set/nudge, quarter-minute align, CAT set, save/load estimate |
| `timesync_util.[ch]` | pure calendar (2000..2099), formatting, FT8/FT4 slot helpers |
| `timesync_dt.c` | FT8/FT4 DT corrector |
| `timesync_store.[ch]` | EEPROM shim (target: `SerialEEPROM_24Cxx_*Bulk`; host: RAM mock) |
| `timesync_wizard.[ch]` | "HORA UTC" assistant state machine (no drawing) |
| `tsig_detect.[ch]` | RWM / WWV / WWVH minute marker detector |
| `INTEGRATION.md` | the exact hook code for the existing files |

## Design notes

* Frame counter: ISR does `seq++; lo+=n (carry to hi); seq++`. The reader loops until the sequence is
  even and unchanged (max 64 tries). No IRQ masking. `Timesync_Set/Nudge` and everything else
  that changes the offset must run in the main loop (single writer).
* Time = `frames/48` ms + signed offset. Drift is the codec crystal tolerance (typically 10..30 ppm =
  1..3 s/day); the DT corrector and the time signals remove it whenever they are used.
* Nudge sign: `utc += delta`. The DT corrector nudges by `-median(DT)` (WSJT-X DT > 0 = our clock early).
* DT corrector: needs >= 3 DTs, median, rejects slots whose MAD > 400 ms, dead band 80 ms (start) /
  40 ms (stop), a correction sequence starts only after two agreeing slots, gain 0.7 (0.5 for n<5),
  step <= 500 ms, uncertainty shrinks x0.75 per consistent slot down to 40 ms. On an unconfirmed
  estimate the phase is refined but the source is **not** promoted (hour/day are not verified by DT).
* Detector: ISR runs 3 Goertzels (tone, tone +-400 Hz) over 10 ms bins and stores log2-quantised
  powers (512 B ring, 1.28 s of slack). Main loop: noise from the reference bins, 2-bin start rule,
  hysteresis (6.0x / 2.5x), 30 ms dropout tolerance, sub-bin onset by a CUSUM step fit plus the
  partial-bin amplitude. RWM locks on a ~500 ms pulse with >= 5 aligned ~100 ms pulses (1 s +-30 ms
  spacing, distinct seconds); WWV/WWVH locks on two 800 ms tones 60 s +-40 ms apart. Timeouts via
  `Tsig_Start(..., timeout_s)`. The detector only gives seconds: hour/minute come from the current
  estimate, the clock is moved to the nearest minute (so the estimate must be right to < 30 s;
  the wizard shows the time so the user can verify it).

## Host test results (tests/p4/run_tests.sh, MSVC)

143 checks pass. Detector (12 trials per cell, random minute phase, initial clock error +7.3 s, white
noise, SNR quoted in 2.5 kHz at nominal tone level, QSB = slow fading with ~ -16 dB nadir):

| mode | SNR | QSB | detect | mean/max error |
|---|---|---|---|---|
| RWM | +10 / 0 / -5 dB | no | 12 / 12 / 11 of 12 | 0.2/0.4, 0.6/1.4, 2.4/5.4 ms |
| RWM | +10 / 0 / -5 dB | yes | 12 / 12 / 4 | 0.7/2.2, 1.7/5.2, 4.2/6.3 ms |
| WWV | +10 / 0 / -5 dB | no | 12 / 12 / 12 | 0.4/1.3, 1.3/2.4, 5.3/16.7 ms |
| WWV | +10 / 0 / -5 dB | yes | 12 / 5 / 0 | 1.0/2.8, 3.7/11.9 ms |
| WWVH | +10 / 0 / -5 dB | no | 12 / 12 / 12 | 0.5/1.0, 2.2/4.3, 4.3/12.8 ms |
| WWVH | +10 / 0 / -5 dB | yes | 12 / 8 / 2 | 1.3/3.3, 3.3/13.8, 4.3/5.2 ms |

No false lock in 3 x 600 s of noise only, none on 60 s of Morse-like keyed junk. Synthetic edges
are 3 ms shaped, the test sets propagation and path delay to 0: real values must be calibrated.

## Open issues / to calibrate in the field

* RWM and WWV schedules (minutes with carrier only / Morse ID, 500 ms vs 800 ms pulse lengths) were
  implemented from the task description and are **not verified** against the stations.
* `TSIG_PATH_DELAY_MS`, `FTX_DT_REF_10MS`, propagation delays: defaults are 0 / 0 / 10 / 30 ms.
* Deep QSB (> 30 ms dropouts inside the 800 ms WWV tone) splits the pulse and defeats the lock; the
  search just continues until the timeout.
* Source `RWM/WWV` is set even if the hour/day came from an unconfirmed estimate; the wizard shows
  date/time so the user can check. The UI may want to ask for confirmation in that case.
