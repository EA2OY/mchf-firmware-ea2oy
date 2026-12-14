# P1 integration notes

Nothing in existing files needs to change for P1: the module only calls
`UiLcdHy28_DrawFullRect`, `UiLcdHy28_BulkPixel_OpenWrite`, `UiLcdHy28_BulkPixel_PutBuffer`
and `UiLcdHy28_BulkPixel_CloseWrite`, which are already exported by `ui_lcd_hy28.h`.

* `gfx_lcd.h` includes `uhsdr_board.h` before `ui_lcd_hy28.h` (the latter is not self-contained).
* The v2 directory is already in `include.mak` (sources and include path), so the new `.c` files are built
  automatically. With `-flto -Wl,--gc-sections` they add nothing to the image until referenced.
  Expected size once all linked: .text ~24 KB (19.5 KB of it fonts), .bss 641 bytes (640-byte line buffer), .ccm 0.
* Unreferenced `Gfx_FontVfo32`/`Gfx_Font*` are removed by the linker, so unused sizes cost nothing.
* Possible later optimisation (not required): on the parallel LCD `PutBuffer` is a CPU loop in
  `UiLcdHy28_BulkWrite`; a DMA path would speed up text rows. `UiLcdHy28_BulkPixel_PutBuffer` takes a
  non-const buffer, `Gfx_Blit` casts away const for it (the buffer is not modified).
* `Gfx_SetTheme()` keeps its state in a single static byte; persist the theme index in the config store
  in the integration step.
