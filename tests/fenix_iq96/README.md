# FENIX 96 kHz resampler tests (host)

- `design_halfband.py` (numpy): designs the Kaiser halfband in `drivers/audio/iq96.c`.
- `iq96_test.c`: passband flatness (0–20 kHz, ±0.05 dB), decimation alias rejection
  (28–47 kHz, ≥70 dB) and TX interpolation image (≥70 dBc). Must pass before flashing.

Build (MSVC wrapper): `tools/hostcc.bat -std:c11 -I mchf-eclipse/drivers/audio iq96_test.c mchf-eclipse/drivers/audio/iq96.c`
