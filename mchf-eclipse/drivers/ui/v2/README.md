# UI v2 graphics layer (EA2OY fork)

Flat-panel UI on top of the `UiLcdHy28_*` driver. There is no framebuffer: every
anti-aliased element is blended against a known solid background colour that the
caller passes in.

## Files

| File | Purpose |
|------|---------|
| `gfx.h/.c` | Primitives: `Gfx_Fill`, `Gfx_HLine/VLine`, `Gfx_RRect` (no AA), `Gfx_RRectAA`, `Gfx_Text`, `Gfx_TextWidth`, `Gfx_TextFixedField`, `Gfx_Icon`, `Gfx_Blit`, `Gfx_Blend16` |
| `gfx_font.h` | `GfxFont` / `GfxGlyph` format |
| `gfx_icon.h` | `GfxIcon` format |
| `gfx_fonts_gen.c/.h` | Generated fonts (`Gfx_Font10/12/16`, `Gfx_FontVfo32`) |
| `gfx_theme.h/.c` | Semantic colours, themes DARK / HIGH_CONTRAST / NIGHT_RED, `Gfx_SetTheme()` |
| `widgets.h/.c` | Pill, BarMeter, SoftKeys, ListView, StatusBar, ValueBar |
| `gfx_lcd.h` | Includes the hy28 driver on target, local prototypes with `-DGFX_SIM` |

## API notes

* All coordinates are screen pixels (320x240); everything is clipped to the screen.
* `Gfx_Text(x, y, s, font, fg, bg, align)`: `y` is the top of the cell. For `GFX_ALIGN_LEFT` `x`
  is the left edge, for `CENTER` the centre, for `RIGHT` the right edge. One LCD window per call
  (text run), composed row by row in a 640-byte static line buffer. Returns the text width.
* `Gfx_TextFixedField(x, y, w, ...)` clears a `w` x font-height field and draws inside it in a single
  window (no flicker when a value changes). Text wider than the field is clipped.
* `Gfx_RRectAA(x, y, w, h, r, c, bg)`: `r <= 8`, corners are 4x4 supersampled and blended with `bg`.
* Blending uses a 16-entry table per call; no malloc, no floating point.
* Widgets draw only inside their own rectangle. `WBarMeter` keeps its own redraw state
  (`drawn_val = -1` forces a full redraw) so only changed segments are repainted.
* Layout constants of the main screen: status bar y=0 h=18, soft keys y=220 h=20, 5 x 62 px keys with 2 px gaps.

## Font format

```
GfxFont { height, baseline, first, last, glyphs[], data }
GfxGlyph { off(u16), w(u8), adv(u8), xoff(i8) }
```
Each glyph bitmap is `w` x `height`, 4 bpp alpha (0 = background, 15 = full foreground),
rows padded to a whole byte, high nibble = left pixel. Drawn at `pen + xoff`, then `pen += adv`.
`w == 0` draws nothing (space); characters outside `first..last` are skipped.
Size: ~19.5 KB flash for the four interim fonts.

## Regenerating fonts

Interim fonts (standard library only) from the UHSDR bitmap fonts:

    python -I tools/fontconv.py --from-uhsdr

Final fonts once Pillow and TTF files are available (Pillow is imported lazily; a clear error is
printed when it is missing):

    python -I tools/fontconv.py --from-ttf --ttf DejaVuSans.ttf --vfo-ttf DejaVuSansMono-Bold.ttf --sizes 10,12,16 --vfo-size 32

Both write `gfx_fonts_gen.c/.h` next to this file. Keep total font flash <= 40 KB.

## PC simulator

`sh sim/build_sim.sh` builds `sim/` with MSVC (`tools/hostcc.bat`), renders the demo screens
and writes 2x scaled PNGs to `sim/out/`. `sim/lcd_sim.c` implements the `UiLcdHy28_*` subset
into a 320x240 RGB565 buffer and reports writes outside the window.

## Beta 2 additions

| File | Purpose |
|------|---------|
| `osd.h/.c` | Icom-style value popup / message box over the top of the scope (`Osd_Show`, `Osd_ShowMsg`, timing + redraw events, no radio access) |
| `band_sel.h/.c` | Touch band selector grid (replaces the native band virtual keypad under v2) |
| `KEYMAP_BETA2.md` | Audit of every native main-screen key / touch action and what v2 shows |

`sh sim/build_b2.sh before|after` renders the real `screen_main.c` (mock state) into `sim/out/b2_*.png`.
