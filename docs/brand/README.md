# FENIX brand notes (EA2OY fork of UHSDR for the M0NKA mcHF)

**Name**: FENIX = phoenix. A 2016-era HF SDR gets a second life (FT8/FT4, SSTV, WEFAX, NAVTEX, WSPR, Icom-style UI).

**Mark**: a phoenix seen from the front. Its wings are two fans of seven pointed spectrum bars (the bars are the
"spectrum" of the radio and the feathers/flames of the bird); the body is a flame with a hot, pale-gold head with
two cyan eyes; it rises out of a cyan sine tone (the FT8 tone it is born from). Original artwork, generated
procedurally (`tools/logo/fenix_logo.py`), no third-party images.

**Palette**: ember red `#E01E1E` -> orange `#FF5A14` -> gold `#FFD35C` / pale gold `#FFF4C4`; accent cyan
`#2BE0F2` / `#12B8D0` (ties to the UI theme accent); background near-black `#0A0C10` (splash `#080810`).

**Wordmark**: "FÉNIX", DejaVu Sans Bold (free licence) with own tracking, 20 % italic shear and a hand-built cyan
acute accent; gold-to-orange vertical gradient. The UI fonts are ASCII only, so the wordmark (and its accent) is a
pre-rendered bitmap; all other splash text is plain ASCII.

**Tagline** (used): `segunda vida para tu mcHF`. Alternatives (all ASCII-safe for the UI fonts):
1. `renace tu mcHF`
2. `tu mcHF vuelve a volar`
3. `de las cenizas, al espectro`

**Credit/licence on the splash (must stay)**: "firmware EA2OY", "based on UHSDR x.y.z (DF8OE et al.) | GPLv3".

Files: `fenix_logo.svg` (+`_dark`), `fenix_icon.svg` (4 feathers, thicker tone, for <= 32 px),
`fenix_logo_{512,128,32}.png` (transparent), `fenix_logo_512_dark.png`, `fenix_icon_24.png`, `fenix_wordmark.png`,
`fenix_lockup.png`. Regenerate: `python -I tools/logo/gen_splash_assets.py`.
