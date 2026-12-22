# GAP ANALYSIS — UHSDR upstream (df8oe) vs FÉNIX (EA2OY)

**Fecha:** 2026-12-22 · **Alcance:** análisis estático (código + docs), sin cambios de firmware.
**Comparación:** `upstream/active-devel` = `dcbebe5f` ("releasing new daily build of firmware version 2.12.2")
vs rama `ea2oy` (HEAD `db953496`). El punto de bifurcación **es** el HEAD upstream: FÉNIX parte de
2.12.2 actual y upstream no ha avanzado desde entonces → no hay cambios upstream pendientes de portar.

---

## 1. Método y alcance

- **Diff completo** fork-point→ea2oy: 75 commits, 386 ficheros, **+51.494/−203 líneas**.
  **Cero ficheros borrados.** FreeDV no se borró: se desactiva en compilación
  (`NO_FREEDV` en `hardware/uhsdr_board_config.h:128-129`; el fuente queda en `drivers/freedv/`).
- **Menús:** el inventario completo de upstream (`drivers/ui/menu/ui_menu_structure.c`, ~250 ítems en
  10 grupos) está **íntegro**; el fork solo **añade** (grupo EA2OY Settings, grupo Elecraft T1, 7 ítems
  de instrumentación en System Info). D1 se cumple.
- **Lógica nativa:** botones/encoders/DSP/CAT/audio siguen el código nativo (D10). La UI v2 solo dibuja
  e intercepta **F1–F5 y el táctil en la pantalla principal** (`UiV2_OnKey`, `ui_v2_app.c:3017`); todo lo
  demás cae en los handlers nativos (`keyactions_normal`, `ui_driver.c:7122`).
- **Diffs de comportamiento:** todos aditivos/endurecimientos (debug USB, caja negra, 96 kHz, digimodos,
  T1, timesync, log). Se encontró y corrigió **un bug de upstream**: `EEPROM_CW_DECODER_BLOCKSIZE`
  declarada `ConfigEntry_Int32_16` sobre un `uint8_t` (pisaba bytes adyacentes) → ahora `ConfigEntry_UInt8`
  (`ui_configuration.c`, comentario FENIX).
- **Contraste cruzado** con el manual de operación del wiki UHSDR (mapa de teclas y de toques) y con la
  documentación interna del fork: `FENIX.md` (§1 funciones, §2 decisiones D1-D35, §3 limitaciones),
  `drivers/ui/v2/KEYMAP_BETA2.md` (auditoría tecla-a-tecla v2 vs nativo).

**Clasificación de huecos:** (a) falta real y relevante en campo · (b) eliminado a propósito y aceptable ·
(c) presente pero reubicado/renombrado en UI v2 · (d) regresión/riesgo.

---

## 2. Tabla de áreas comparadas

| # | Área | Upstream UHSDR 2.12.2 tiene | FÉNIX tiene | ¿Hueco? | ¿Campo? | Recomendación |
|---|------|------------------------------|-------------|---------|---------|---------------|
| 1 | **Sintonía/frecuencia** | Encoders nativos (AF/paso/RIT…), touch-tune, salto ±48 kHz (BAND± largo), lock (STEP±+), paso temporal, redondeo a kHz, keypad selección banda (táctil dígitos), colores de dígito según estado del LO (blanco/amarillo/naranja/rojo) | Todo nativo intacto + v2: touch-tune, zoom largo, selector de banda táctil, DYN/LOCK tags, paso por toque | **(a) parcial: colores LO faltan** (G4) · resto (c) reubicado | Sí (diagnóstico LO) | Añadir estado `lo_result` al snapshot y teñir dígitos (G4) |
| 2 | **Memoria/canales** | Modo memoria (F3 largo = `ToggleVfoMem`), VFO A/B, split, etiqueta M%02d | VFO A/B + copia (F3 v2), split (F2 v2), etiqueta M%02d visible si activa | **(a): modo memoria inalcanzable** (G1) | Sí (media-alta) | Exponer el toggle nativo (ítem quick-menu o combo); la lógica ya existe |
| 3 | **Modos** | G1 ciclo + modo alternativo, desactivar CW/AM/Digi/SAM/FM del ciclo, SAM PLL, FM tones | Nativo intacto + píldora modo v2 + popups | Ninguno | — | — |
| 4 | **Filtros/DSP** | 4 filtros por modo (menú Filter Selection), G4 + G4-largo (selección por ENC3), NR/NB/notch/peak/bass/treble, AGC (STD+WDSP, hang) | Nativo intacto; v2: píldora filtro + popup FILTER, celdas encoder | **(a) menor: sin indicador de `filter_path_change`** (G6) | Baja | Toast al entrar en modo selección-filtro |
| 5 | **RIT/IF-shift** | ENC3 RIT (20 Hz/paso) + display secundario con la freq RX real con RIT aplicado | ENC3 RIT nativo + celda v2 "RIT ±Hz" | **(c): el display secundario RIT no existe en v2** | Baja-media | Mostrar freq RX efectiva cuando RIT≠0 (o documentarlo) |
| 6 | **Medición/S-meter** | S-meter + escala, dBm display + cal, attack/decay, medidor inferior cíclico (AUD/SWR/ALC), snap (F2), Po numérico mW, picos | v2: barra S + pico + texto S-units/dBm, Po/SWR/ALC(/AUD) + Po numérico en W, temp/TCXO | **(a) menor: F2 "snap carrier"** (ver G3); escala legacy en TX quitada a propósito (f6e4c595) | Sí (snap, media) | Ver G3 |
| 7 | **Preamp/atenuador/RF gain** | RF codec gain (ENC2, menú), sin preamp/ATT hardware en mcHF | Nativo + v2 "Att/Pre" = conmute `rf_codec_gain` AUTO/4 (quick-menu/píldora) | Ninguno (c) | — | — |
| 8 | **Notch/AGC/NR/NB** | ENC2 (RF/NB/AGC/NR/notch/peak/bass/treb), M2-largo NB, DSP ring (G2) | Nativo intacto + píldoras/celdas v2 + quick-menu | Ninguno | — | — |
| 9 | **Calibración** | Freq calibrate, IQ balance/phase por banda, power adjust 5W/full por banda, coupling, voltmeter, dBm cal, TCXO off/on/stop, twin-peaks | Menú técnico íntegro (D1) | Ninguno | — | — |
| 10 | **CAT/control** | FT817 (freq, modo, PTT, split, VFO…), USB audio, clone TX/RX, sandbox, PTT-via-RTS | Íntegro + extensiones: `SET_UTC`, `LOG_DUMP`, modo debug en el mismo puerto (D27), CDC ≤60 B (D32) | Ninguno (aditivo); throughput CAT menor por D32 (aceptable, documentado) | — | — |
| 11 | **Audio** | Mic/line/USB/DIQ, gains mic/line, compresión, ALC release/post-filtre, EQ, sidetone, codec USB, 48 kHz | Nativo intacto + 96 kHz experimental (D16-D21, malloc bajo demanda D20) + TX-src v2 | Ninguno | — | — |
| 12 | **Espectro/display** | Scope+cascada con colores/velocidad/contraste/brillo configurables, tamaño spectrum, magnify, **marcadores de modo** (sidetone CW, mark/space RTTY/PSK), toggle scope/cascada (BAND±± largo, barra táctil), big-size | v2: geometría propia (centrado D15, pico central D14/scope_clean, banda paso visible, cascada 56 líneas D25/D26, sigue al VFO, 96 kHz x1) | **(a) menores: marcadores de modo y toggle scope/cascada no visibles** (G5, G8); ajustes display nativos ignorados por el tema v2 (c) | Baja-media | Ver G5/G8 |
| 13 | **Almacenamiento/backup** | Config EEPROM + Backup/Restore, pendrive FatFs (USB host), bootloader DFU | Íntegro + log QSO EEPROM + export ADIF + copia config a USB + volcado por CAT + caja negra | Ninguno (aditivo); bug EEPROM blocksize **corregido** | — | — |
| 14 | **Utilidades/helpers** | Keyer iambic/ultimate + macros F1-F3, TCXO soft, datos banda, Hall of Fame, SysInfo, debug info, codec restart, F1+F3+F5 reset config, test teclas, cal táctil, backlight 6 niveles, LCD auto-blank/stealth | Nativo intacto (boot combos y test de teclas runs en el arranque nativo, antes de v2) + instrumentación SysInfo + temas | **(a): macros inalcanzables en v2** (G2, ver fila 15) | — | — |
| 15 | **Keyer CW/macros** | M1-largo activa modo keyer → F1/F2/F3 reproducen macros (EEPROM 0x1000), F5 TX, F5-largo buffered TX | M1-largo sigue conmutando `keyer_mode` (nativo), **pero v2 intercepta F1–F5 → macros no reproducibles** y el modo queda invisible (KEYMAP_BETA2.md lo documenta) | **(a): hueco real** (G2) | **Sí (alta para CW)** | Passthrough: si `ts.keyer_mode.active`, dejar que F1–F5 caigan al key-set nativo |
| 16 | **Modos digitales** | FreeDV 700D/E/1600, RTTY, PSK (BPSK), decodificador CW + tune helper (snap) | FreeDV fuera (D2), RTTY/PSK/CW nativos + **FT8/FT4/FT2, SSTV RX+TX, WEFAX, NAVTEX, WSPR/baliza, CW2, PSK-AFC** | FreeDV (b) intencional · **(a) menor: snap/tune-helper inalcanzable** (G3) | Sí (snap, media) | Ver G3 |

---

## 3. Huecos confirmados (detalle con evidencia)

### G1 — Modo memoria inalcanzable en UI v2 · (a) · campo: media-alta
Nativo: F3 largo → `UiAction_ToggleVfoMem` → `RadioManagement_ToggleVfoMem` (toggle `ts.vfo_mem_flag`,
`radio_management.h:386`). En v2, F3 = VFO A/B (corto) / copia A→B (largo) y no hay otra entrada
(quick-menu ni menú técnico no lo exponen; KEYMAP_BETA2.md: "Memory mode (ToggleVfoMem): **not reachable
in v2**"). FENIX.md §3 lo lista ("VFO/memoria") y el backlog pide "memorias con nombre".
**Arreglo:** barato — la lógica de canales por banda ya existe; solo falta un disparador (ítem de quick
menu que llame a la acción nativa + refrescar etiqueta M%02d, que v2 ya dibuja). RAM: ~0 (código).

### G2 — Macros del keyer inalcanzables desde la pantalla principal · (a) · campo: ALTA para CW
Nativo: M1-largo conmuta el "F-key set" del keyer; F1/F2/F3 reproducen macros grabadas
(`keyactions_keyer`, `ui_driver.c:7157`). En v2, `UiV2_OnKey` consume F1–F5 **siempre** en la pantalla
principal (`ui_v2_app.c:3044-3050`), así que ni se oyen las macros ni se ve que el modo keyer está activo
(KEYMAP_BETA2.md: "the toggle is invisible"; `ui_v2_app.c:2467` lo confirma). El paddle CW sigue
funcionando (lo que importa para QSO), pero un contestista que dependa de macros (CQ, serial, QRN…) se lo
encuentra. **Arreglo:** ~5 líneas — en `UiV2_OnKey`, si `ts.keyer_mode.active` y estamos en MainScreen,
devolver `false` para que caiga en `key_sets[2]` nativo (y optionally dibujar un tag "KEYER"). RAM: ~0.

### G3 — "Snap carrier" (F2) inalcanzable + dibujo legacy suelto · (a)+(d) · campo: media
Nativo: F2 corto → `sc.snap=1` → tras 6 muestras sintoniza al portadora detectado (CW/AM/SAM/BPSK;
wiki: "F2 · Snap Carrier"). En v2 F2 = SPLIT → el snap es inalcanzable (KEYMAP: "not available in v2").
**Además (regresión visual):** con "Tune helper" activo (`MENU_CW_DECODER_SNAP_ENABLE`) en CW/AM/SAM/PSK,
`UiSpectrum_CalculateSnap`→`UiSpectrum_CwSnapDisplay` (`ui_spectrum.c:1956, 1908, 2065`) se sigue ejecutando
**sin guarda v2** y dibuja el marcador en coordenadas legacy (`SNAP_CARRIER` = 27,122 en 320×240,
`ui_lcd_layouts.c:267`) — dentro del área de espectro de v2 → caja verde/amarilla fantasma sobre la UI v2.
No está documentado en FENIX.md §3. **Arreglo:** 1 línea de guarda (`if (UiV2_IsActive()) return;` en
`CwSnapDisplay` o en la llamada) + opcionalmente exponer snap (p. ej. F2-largo v2 → `sc.snap=1`). RAM: 0.

### G4 — Colores de estado del LO en los dígitos de frecuencia perdidos · (a) · campo: media-alta (diagnóstico)
Nativo colorea los dígitos según `lo_result`: blanco OK, amarillo `OSC_TUNE_LIMITED`, naranja
`OSC_TUNE_IMPOSSIBLE`, rojo error grave I2C/LO (`ui_driver.c:2592-2612`; wiki "Color Codes of the Main
Display"). v2 solo usa color TX / atenuado (lock) / normal (`screen_main.c:365`). Si el Si5351 o el I2C
fallan, el operario sigue girando el knob sin señal **y sin ningún aviso visual**. **Arreglo:** añadir 1
byte al snapshot (`UiV2Radio_Snapshot`) con el estado y ramificar el color en `draw_vfo_freq`. RAM: ~4 B.

### G5 — Toggle espectro/cascada en estado muerto · (a/c) · campo: baja-media
BAND−+BAND+ a la vez (y la barra táctil legacy) conmuta `ts.spectrum_mode` (scope/cascada/dual,
`UiAction_ToggleWaterfallScopeDisplay`); en v2 la acción nativa **se ejecuta** pero la pantalla tiene
layout fijo scope+cascada → el combo queda mudo y el estado interno se desincroniza
(FENIX.md §3 + KEYMAP: "not shown (v2 has a fixed scope+waterfall layout)"). **Arreglo:** decidir:
(a) que v2 respete `spectrum_mode` (ocultar scope o cascada a pantalla completa — útil para DX débil), o
(b) desactivar el combo en v2 para evitar el estado fantasma. (b) es 1 línea; (a) es trabajo de dibujo medio.

### G6 — `filter_path_change` sin indicador · (a) · campo: baja
G4-largo activa "selección de filtro por ENC3" (invierte la caja de filtro nativa, `ui_driver.c:752-766`);
en v2 no hay indicador (KEYMAP). El menú técnico "Touchscreen via Menu" conserva todo. **Arreglo:** toast
al conmutar (v2 ya tiene popup FILTER en G4). RAM: 0.

### G7 — Ítems de menú FreeDV vivos con FreeDV desactivado · (d) cosmético · campo: nula
`MENU_DEBUG_FREEDV_MODE` y `MENU_DEBUG_FREEDV_SQL_THRESHOLD` **no están guardados** por `USE_FREEDV`
(`ui_menu_structure.c:479-480`) → aparecen en el menú Debug de FÉNIX pero no hacen nada. Resto de FreeDV
está correctamente aislado (`#ifdef USE_FREEDV` en radio_management/ui_driver/ui_spectrum). **Arreglo:**
envolver los dos ítems en `#if defined(USE_FREEDV)` (1 minuto). RAM: 0.

### G8 — Marcadores de modo en el espectro (sidetone CW, mark/space RTTY/PSK) · (c/a) · campo: baja
El scope nativo dibuja marcadores de posición (`sd.marker_num`, `ui_spectrum.c:313-345`); v2 dibuja su
propio espectro sin ellos (muestra la banda de paso RX, que cubre parte). Para RTTY/PSK se pierde la
referencia visual del shift. **Arreglo (opcional):** 2-3 líneas de dibujo en `draw_spectrum`. RAM: 0.

### G9 — WPM estimado del decodificador CW · (c) · campo: baja
Nativo muestra el WPM que estima el decodificador (`CwDecoder_WpmDisplayUpdate`); FÉNIX tiene CW2 con su
vista de texto y el backlog "controles del decodificador CW" (FENIX.md §3). No es pérdida vs upstream
estricto (CW2 es mejora), solo anotar.

### G10 — Ajustes de display nativos ignorados bajo v2 · (c) · campo: nula
Colores/velocidad/contraste de cascada, colores de scope, fuente de frecuencia, tamaño spectrum
(`MENU_WFALL_*`, `MENU_SCOPE_*`, `MENU_FREQ_FONT`, `MENU_SPECTRUM_*`) siguen en el menú (D1) pero v2 usa
su propio tema/geometría. Cosmético; los que afectan a señal (S-meter attack/decay, dBm) sí se aplican.

---

## 4. Lista priorizada de huecos Relevantes-en-campo (con viabilidad RAM/flash)

Presupuesto (neurona 04): CCM ~97% usado (~3,4 kB libres), SRAM ~13,8 kB libres fragmentada; **todo lo
anterior es código (flash, sobran) — no añadir .bss estático, y menos en CCM**. El snapshot v2 es
transitorio; algunos bytes allí son gratis.

| Prioridad | Hueco | Esfuerzo | RAM | Nota |
|-----------|-------|----------|-----|------|
| **P1** | G4 colores LO en dígitos | ~1 h (1 byte snapshot + rama de color) | ~4 B | Diagnóstico puro; evita "knob muerto sin aviso" |
| **P2** | G2 macros keyer passthrough | ~1 h (guarda en `UiV2_OnKey` + tag opcional) | ~0 | Mayor valor para CW/contesting |
| **P3** | G3 snap: guarda dibujo + trigger | ~1 h (1 línea guarda; trigger opcional) | 0 | La guarda corrige además el artefacto visual (d) |
| **P4** | G1 entrada modo memoria | ~2 h (ítem quick-menu → acción nativa) | ~0 | Lleva a "memorias con nombre" del backlog |
| **P5** | G5 toggle scope/cascada | decisión: (b) 1 línea ya; (a) medio | 0 | Elegir (b) salvo que se quiera cascada a pantalla completa |
| **P6** | G6+G7+G8 lote cosmético | ~2 h total | 0 | Toast filtro-path, guardas FreeDV menú, marcadores RTTY/PSK |

Ningún ítem requiere RAM nueva significativa; ninguno toca la cadena DSP ni el mapa EEPROM.

---

## 5. Eliminado a propósito y aceptable

- **FreeDV (D2):** eliminado de compilación (`NO_FREEDV`) para dar RAM/flash a FT8/SSTV — la RAM no da
  para ambas cosas (neurona 04: FreeDV se eliminó "justo para dar RAM/flash a FT8/SSTV"). El fuente queda
  en el repo y se reactiva con `EXTRACFLAGS=-DWITH_FREEDV` (solo queda fuera de los binarios FÉNIX).
  Consecuencias ya medidas/aceptadas: modo FreeDV fuera del ciclo G1, sus dos ítems de menú Debug quedan
  huérfanos (G7, cosmético). **Nada más se ha eliminado**: el diff no borra ficheros, los menús solo
  crecen, y todos los digimodos de upstream (RTTY, PSK, CW decoder) siguen presentes y mejorados
  (CW2, PSK-AFC).
- **Escala S-meter legacy en TX** (commit f6e4c595): sustituida por barras Po/SWR/ALC — cambio de diseño
  v2 deliberado, no pérdida de función.
- **Virtual keypads nativas** (BndSel/BndFreqSet/ModSel/DSP): reemplazadas por widgets v2 equivalentes
  (selector de banda 17 bandas, píldoras, celdas encoder). En 320×240 el nativo solo tenía selección de
  banda por táctil → **no se pierde entrada directa de frecuencia** (eso era 480×320).

## 6. Regresiones/riesgos encontrados

1. **G3** — dibujo legacy del tune-helper sobre la UI v2 (artefacto visual, no funcional). Única regresión
   visual detectada en todo el barrido.
2. **G7** — ítems de menú FreeDV inofensivos pero confusos.
3. Sin regresiones funcionales: CAT, audio, DSP, menús, arranque (key-test, cal táctil, combos de reset)
   y bootloader intactos; los cambios de bajo nivel (HAL USB D32, HardFault/black-box, ISR 96 kHz) son
   aditivos y están documentados en FENIX.md.

## 7. Lo que FÉNIX tiene y upstream no (contexto, no es hueco)

FT8/FT4/FT2 RX+TX, SSTV RX+TX (6 modos), WEFAX, NAVTEX/SITOR-B, WSPR-2/baliza CW-QRSS, CW2, PSK-AFC,
reloj UTC + log QSO ADIF, Elecraft T1, debug USB (~70 comandos) + caja negra, instrumentación (heap/pila/
CPU), UI v2 (temas, splash, bandplan IARU R1, avisos TX fuera de banda, 96 kHz experimental, cascada que
sigue al VFO, supresión de pico central). Upstream **no** tiene grabadora de voz, GPS, band-scan ni
"presets" — las ideas estilo IC-7110 de FENIX.md §3 no son carencias vs upstream.

---

## 8. Conclusión

El fork **no ha eliminado ninguna función de upstream** más allá de FreeDV (deliberado, D2): los ~250
ítems de menú, toda la lógica nativa de teclas/encoders/DSP/CAT/audio y el almacenamiento están intactos
(o mejorados). Las carencias reales son **cuatro huecos de alcanzabilidad en UI v2** — macros del keyer
(G2), snap de portadora (G3), modo memoria (G1) y colores de diagnóstico del LO (G4) — más dos detalles
menores (toggle scope/cascada G5, indicador filtro-path G6). Todos se cubren con cambios de código
pequeños, sin RAM nueva significativa; los cuatro primeros merecen su propia sesión de trabajo (P1-P4).
