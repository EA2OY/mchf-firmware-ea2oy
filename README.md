# FÉNIX — Firmware EA2OY para la M0NKA mcHF

> **ES/EN** — Firmware personalizado **FÉNIX** (EA2OY) para el transceptor **M0NKA mcHF v0.6** (STM32F407), basado en [UHSDR 2.12.2](https://github.com/df8oe/UHSDR), licencia **GPLv3**. Rama de trabajo: `ea2oy`.
>
> **EN** — Custom **FÉNIX** firmware (EA2OY) for the **M0NKA mcHF v0.6** transceiver (STM32F407), based on [UHSDR 2.12.2](https://github.com/df8oe/UHSDR), **GPLv3** licensed. Working branch: `ea2oy`.

---

## 🇪🇸 Español

### Qué es

Firmware FÉNIX para la mcHF: interfaz nueva estilo Icom (UI v2), modos digitales integrados, reloj y log por software, y soporte nativo del afinador Elecraft T1. Conserva íntegro el modelo de menús, la configuración y la calibración de UHSDR.

### Descargas

Binario compilado Beta 2.7.5: [Releases → FÉNIX Beta 2.7.5](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.5) (`fw-mchf.bin`, MD5 `ddbbcfdeba2b9784cafff174c399b50c`). Flasheo manual. Incluye el protocolo Elecraft T1 según el manual (B2.7.3), las correcciones de la auditoría USB de la 2.7.2 (B2.7.4) y el diagnóstico de la línea del T1 con hold completo en «Enviar banda» (B2.7.5).

### Funciones añadidas

**Interfaz (UI v2, estilo Icom, 320×240)**
- Capa gráfica nueva: fuentes DejaVu antialias, temas Oscuro, Alto contraste y Nocturno Rojo.
- Pantalla principal estilo Icom: barra de estado con píldoras, VFO grande, medidor S/Po/SWR/ALC, espectro, cascada y teclas F.
- Menú técnico completo redibujado + menú rápido contextual 2×4 + lanzador APPS 3×3.
- Barra de encoders fiel a M1–M3 (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN).
- Potencia siempre visible, avisos emergentes estilo Icom (OSD), toasts, mensaje de filtro RX, temperatura/TCXO, selector de banda táctil.
- Splash de arranque FÉNIX animado con progreso y panel de diagnóstico.
- Táctil: tocar para sintonizar (paso según zoom), pulsación larga = zoom; teclas: F1 corto = menú rápido, F1 largo = menú técnico, F5 = SALIR en pantallas secundarias.

**Espectro y cascada**
- Geometría real: centro en el LO, traslación de FI de ±6 kHz y zoom.
- Tocar para sintonizar (corregido en B2.2 y B2.4); pulsación larga = zoom.
- **Cascada y traza del espectro siguen al VFO al sintonizar** (B2.5).
- **Cascada a altura completa (56 líneas)** (B2.6); sin la escala del S-meter viejo en TX (B2.6).
- Cambio de paso tocando la etiqueta del paso junto a la frecuencia (corto = mayor, largo = menor); STEP-/STEP+ siguen igual (B2.6).
- Banda del filtro de RX bien visible (también en la cascada) y marcador de TX en split.
- Frecuencia sintonizada centrada (ancho total − 2 × traslación de FI); opción «Espectro centrado» Sí/No en el menú (No = ancho completo) (B2.4).
- Supresión del pico central: Off / Auto / Calibrado, con perfil guardado en EEPROM.
- **Espectro de 96 kHz (experimental)** con vuelta automática a 48 kHz si el arranque falla.

**Modos digitales y decodificadores**
- **FT8/FT4** RX/TX a pantalla completa: secuenciador manual, semiautomático y automático, prefijos DXCC (cty.dat), distancia y rumbo.
- **SSTV** RX (VIS + 8 modos Robot/Martin/Scottie/PD) y **WEFAX** RX, con guardado BMP en pendrive.
- **NAVTEX / SITOR-B**, decodificador **CW mejorado (CW2)**, **PSK con AFC** y vista de texto.
- Balizas **WSPR-2** (con salto de bandas) y **CW/QRSS**.
- Al entrar en un modo digital: USB + filtro ancho + NR/notch apagados, Banda± salta a las frecuencias estándar; al salir se restaura todo.

**Hora, log y herramientas**
- Reloj UTC por software: asistente SYNC, corrección por DT de FT8, marcador de minuto de RWM/WWV, hora por CAT.
- Log de QSO en EEPROM (~3.800 registros), exportación ADIF, copia y restauración de configuración en pendrive USB, volcado por CAT.
- Analizador de ROE, escáner de propagación FT8, salida/puesta de sol, alarma de batería.
- **Elecraft T1** por el jack KEY, con limitación en lazo cerrado a 1 W (0,5–2 W); F4 = TUNE. Desde B2.7.3: protocolo según el manual rev B (TUNE 600 ms, DATA contestado desde la interrupción) y menú propio «Elecraft T1» (seguir banda, enviar banda, bypass, respuestas). B2.7.5: diagnóstico de la línea del T1 en el menú y hold completo en «Enviar banda». Prueba: [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md).
- Instrumentación en *System Info*: heap, pila máxima, márgenes, carga de CPU.
- Menú **EA2OY Settings**: indicativo, locator, jack KEY, potencia T1, tema, alarma de batería, log/USB, pico central, calibrar fondo, ancho de espectro, espectro centrado.
- **Modo debug por USB** (B2.7; B2.7.2 corrige el bloqueo USB con mensajes >60 B; B2.7.4 aplica las correcciones de la auditoría): ~70 comandos de consulta, control, captura, autodiagnóstico, TX de pruebas y emergencia; caja negra que sobrevive al reinicio y reinicio automático tras fallo grave con protección contra bucles. Se entra escribiendo `hello` en el puerto COM del CAT; programa PC `tools/fenix_dbg.py`. Uso y diseño: [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md).

### Documentación

- [`docs/FENIX.md`](docs/FENIX.md) — referencia completa: funciones, registro de decisiones, limitaciones conocidas y mapa de EEPROM.
- [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md) — modo debug por USB: protocolo, comandos, capturas y caja negra (Beta 2.7+).
- [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md) — prueba del afinador Elecraft T1 con la Beta 2.7.4: cable TRS, orden de conexión, menú y verificaciones.

### Créditos y licencia

Basado en **UHSDR** (Andreas DF8OE y comunidad) y **mcHF** (Chris M0NKA, Clint KA7OEI). Componentes de terceros: ft8_lib (MIT), fuentes DejaVu (OFL), cty.dat (AD1C), plan de bandas IARU R1. Todo el firmware se distribuye bajo **GPLv3**.

---

## 🇬🇧 English

### What it is

FÉNIX firmware for the mcHF: a new Icom-style interface (UI v2), integrated digital modes, software clock and QSO log, plus native Elecraft T1 tuner support. UHSDR's menu model, configuration and calibration are kept intact.

### Downloads

Beta 2.7.5 compiled binary: [Releases → FÉNIX Beta 2.7.5](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.5) (`fw-mchf.bin`, MD5 `ddbbcfdeba2b9784cafff174c399b50c`). Manual flashing. Includes the Elecraft T1 protocol per the manual (B2.7.3), the fixes from the 2.7.2 USB audit (B2.7.4) and T1 line diagnostics with full hold on «Send band» (B2.7.5).

### Added features

**Interface (UI v2, Icom style, 320×240)**
- New graphics layer: antialiased DejaVu fonts, Dark, High-contrast and Red-Night themes.
- Icom-style main screen: status bar with pills, large VFO, S/Po/SWR/ALC meter, spectrum, waterfall and F-keys.
- Full technical menu redrawn + contextual 2×4 quick menu + 3×3 APPS launcher.
- Encoder bar faithful to M1–M3 (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN).
- Always-visible power, Icom-style OSD pop-up warnings, toasts, RX filter message, temperature/TCXO, touch band selector.
- Animated FÉNIX boot splash with progress and diagnostics panel.
- Touch: tap to tune (step follows zoom), long press = zoom; keys: F1 short = quick menu, F1 long = technical menu, F5 = EXIT on secondary screens.

**Spectrum and waterfall**
- True geometry: centre at the LO, ±6 kHz IF shift and zoom.
- Tap to tune (fixed in B2.2 and B2.4); long press = zoom.
- **Waterfall and spectrum trace follow the VFO while tuning** (B2.5).
- **Full-height waterfall (56 rows)** (B2.6); no legacy S-meter scale on TX (B2.6).
- Tap the step label next to the frequency to change the step (short = up, long = down); STEP-/STEP+ unchanged (B2.6).
- RX filter passband clearly visible (also on the waterfall) and TX marker in split.
- Tuned frequency centred (full width − 2 × IF shift); «Espectro centrado» menu option Yes/No (No = full width) (B2.4).
- Centre-spike suppression: Off / Auto / Calibrated, with profile stored in EEPROM.
- **Experimental 96 kHz spectrum** with automatic fallback to 48 kHz if boot fails.

**Digital modes and decoders**
- **FT8/FT4** RX/TX full screen: manual, semi-automatic and automatic sequencer, DXCC prefixes (cty.dat), distance and bearing.
- **SSTV** RX (VIS + 8 Robot/Martin/Scottie/PD modes) and **WEFAX** RX, saving BMP to USB stick.
- **NAVTEX / SITOR-B**, improved **CW decoder (CW2)**, **PSK with AFC** and text view.
- **WSPR-2** beacons (with band hopping) and **CW/QRSS** beacons.
- Entering a digital mode: USB + wide filter + NR/notch off, Band± jumps to standard frequencies; everything is restored on exit.

**Clock, log and tools**
- Software UTC clock: SYNC assistant, FT8 DT correction, RWM/WWV minute mark, CAT time.
- QSO log in EEPROM (~3,800 records), ADIF export, configuration backup/restore to USB stick, CAT dump.
- SWR analyser, FT8 propagation scanner, sunrise/sunset, battery alarm.
- **Elecraft T1** via the KEY jack, closed-loop limited to 1 W (0.5–2 W); F4 = TUNE. Since B2.7.3: protocol per manual rev B (600 ms TUNE, DATA answered from the interrupt) and its own «Elecraft T1» menu (follow band, send band, bypass, responses). B2.7.5: T1 line diagnostics in the menu and full hold on «Send band». Test: [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md). *(Spanish)*
- Instrumentation in *System Info*: heap, max stack, margins, CPU load.
- **EA2OY Settings** menu: callsign, locator, KEY jack, T1 power, theme, battery alarm, log/USB, centre spike, background calibration, spectrum width, centred spectrum.
- **USB debug mode** (B2.7; B2.7.2 fixes the USB freeze on messages >60 B; B2.7.4 applies the audit fixes): ~70 commands for query, control, capture, self-diagnosis, test TX and emergency; black box surviving reboots and automatic restart after a serious fault with loop protection. Enter by typing `hello` on the CAT COM port; PC program `tools/fenix_dbg.py`. Usage and design: [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md).

### Documentation

- [`docs/FENIX.md`](docs/FENIX.md) — full reference: features, decision log, known limitations and EEPROM map. *(Spanish)*
- [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md) — USB debug mode: protocol, commands, captures and black box (Beta 2.7+). *(Spanish)*
- [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md) — Elecraft T1 tuner test with Beta 2.7.4: TRS cable, connection order, menu and checks. *(Spanish)*

### Credits and license

Based on **UHSDR** (Andreas DF8OE and community) and **mcHF** (Chris M0NKA, Clint KA7OEI). Third-party components: ft8_lib (MIT), DejaVu fonts (OFL), cty.dat (AD1C), IARU Region 1 band plan. The firmware is distributed under **GPLv3**.

---

## 🖼️ Galería / Gallery

Capturas del simulador PC (`UHSDR/sim`), 320×240. Las pantallas de FT8/SSTV y el espectro de 96 kHz requieren la radio real; se añadirán cuando se comprueben en ella.
*Screenshots from the PC simulator (`UHSDR/sim`), 320×240. FT8/SSTV screens and the 96 kHz spectrum need the real radio; they will be added once verified on hardware.*

| Tema oscuro / Dark | Nocturno rojo / Red night |
|---|---|
| ![Pantalla principal, tema oscuro / Main screen, dark theme](docs/img/b_main_dark.png) | ![Tema nocturno rojo / Red night theme](docs/img/c_main_night_red.png) |

| Alto contraste / High contrast | Menú técnico / Technical menu |
|---|---|
| ![Tema alto contraste / High contrast theme](docs/img/f_main_high_contrast.png) | ![Menú técnico / Technical menu](docs/img/d_menu_dark.png) |

| UI original (antes) / Original UI (before) | UI v2 estilo Icom / Icom-style UI v2 |
|---|---|
| ![UI original, comparación / Original UI, comparison](docs/img/b2_before_rx.png) | ![UI v2 estilo Icom / Icom-style UI v2](docs/img/b2_after_rx.png) |

| Selector de banda táctil / Touch band selector | Franja de decodificadores RTTY/PSK/CW / RTTY/PSK/CW decoder strip |
|---|---|
| ![Selector de banda táctil / Touch band selector](docs/img/b2_after_band_selector.png) | ![Franja de decodificadores / Decoder strip](docs/img/b2_after_decoder_strip.png) |

| Aviso emergente estilo Icom / Icom-style OSD | Mensaje toast / Toast message |
|---|---|
| ![Aviso emergente estilo Icom / Icom-style OSD](docs/img/b2_after_popup_af.png) | ![Mensaje toast / Toast message](docs/img/b2_after_toast_message.png) |

| Split TX, bloqueo y CAT / Split TX, lock and CAT | Encoder NR activo / NR encoder active |
|---|---|
| ![Split TX, bloqueo y CAT / Split TX, lock and CAT](docs/img/b2_after_split_tx_lock_cat.png) | ![Encoder NR activo / NR encoder active](docs/img/b2_after_enc_nr_active.png) |

| Medidor ALC en TX / ALC meter in TX | Paso de sintonía y temperatura/TCXO / Tuning step and temperature/TCXO |
|---|---|
| ![Medidor ALC en TX / ALC meter in TX](docs/img/b2_after_tx_alc_meter.png) | ![Paso de sintonía y temperatura/TCXO / Tuning step and temperature/TCXO](docs/img/b2_after_step_10hz_temp.png) |

| Splash FÉNIX (frames de la animación) / FÉNIX splash (animation frames) | Splash (estado final) / Splash (final state) |
|---|---|
| ![Splash FÉNIX, frames de la animación / FÉNIX splash, animation frames](docs/img/splash_anim_sheet.png) | ![Splash estado final / Splash final state](docs/img/splash_begin_done.png) |
