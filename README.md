# FÉNIX — Firmware EA2OY para la M0NKA mcHF

> **ES/EN** — Firmware personalizado **FÉNIX** (EA2OY) para el transceptor **M0NKA mcHF v0.6** (STM32F407), basado en [UHSDR 2.12.2](https://github.com/df8oe/UHSDR), licencia **GPLv3**. Rama de trabajo: `ea2oy`.
>
> **EN** — Custom **FÉNIX** firmware (EA2OY) for the **M0NKA mcHF v0.6** transceiver (STM32F407), based on [UHSDR 2.12.2](https://github.com/df8oe/UHSDR), **GPLv3** licensed. Working branch: `ea2oy`.

---

## 🇪🇸 Español

### Qué es

Firmware FÉNIX para la mcHF: interfaz nueva estilo Icom (UI v2), modos digitales integrados, reloj y log por software, y soporte nativo del afinador Elecraft T1. Conserva íntegro el modelo de menús, la configuración y la calibración de UHSDR.

### Descargas

Binario compilado Beta 2.7.11: [Releases → FÉNIX Beta 2.7.11](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.11) (`fw-mchf.bin`, MD5 `a67dffb5163555ea7b7f75f77019cca5`). Flasheo manual. **Revisión general del firmware**: se ha comparado cada función documentada con lo que hace el código y se han corregido los fallos, entre ellos turnos de FT4/FT2, código VIS de SSTV, baliza CW/QRSS, WSPR, BAND± durante la TX y frecuencias. Lista completa: [`docs/AUDIT-FENIX-2.7.11.md`](docs/AUDIT-FENIX-2.7.11.md). **Verificado en PC; sin probar en la radio.** No transmitas sin antena o dummy load.

### Historial de betas

- **Beta 2**: UI fiel al original, avisos emergentes y splash FÉNIX.
- **2.1**: supresión del pico central.
- **2.2**: banda del filtro visible y frecuencia centrada.
- **2.3**: espectro de 96 kHz experimental (48 kHz por defecto, con vuelta automática).
- **2.4**: táctil arreglado, sin parpadeos en etiqueta de ancho y globo de baliza, opción «Espectro centrado».
- **2.5**: la cascada y la traza del espectro siguen al VFO al sintonizar.
- **2.6**: cascada a altura completa, sin escala del S-meter viejo en TX, cambio de paso tocando la etiqueta del paso.
- **2.6.1**: corregida la cascada que se recalculaba sin pausa.
- **2.7**: modo debug por USB, caja negra que sobrevive al reinicio, reinicio automático tras fallo grave.
- **2.7.1**: diagnóstico del cuelgue de la sesión debug (marca 0x55, `!!crash` sin sesión, watchdog).
- **2.7.2**: **corregido el bloqueo USB al enviar mensajes de 61–64 bytes o más** (HAL USB de ST). Probada en radio: auditoría completa sin cuelgues ni fugas.
- **2.7.3**: protocolo Elecraft T1 según el manual rev B y menú propio «Elecraft T1».
- **2.7.4**: correcciones de la auditoría (decimales debug, `dsp gen`, `band`, CRC32 en capturas, variable 411, cuelgues por watchdog en la caja negra).
- **2.7.5–2.7.6**: diagnóstico del T1 (niveles DATA/TUNE, último pulso), resistencias configurables, registro de flancos, comandos debug `t1`.
- **2.7.7**: opción **«TUNE por transistor»** para el adaptador con MOSFET (`ADAPTADOR-T1.md`).
- **2.7.8**: SSTV TX (6 modos, explorador USB, envío explícito), FT2 RX+TX, arreglos de campo G1–G4, banda CB 27 MHz (40 canales, región EU/US, canal que sigue al VFO) y TX «warn-only» (los segmentos restringidos avisan pero no bloquean).
- **2.7.9**: release de correcciones — auditoría del código compartido con UHSDR 2.12.2; 6 bugs arreglados (ciclo de bandas BAND± en orden de frecuencia + límite HF+CB, TX de SSTV que se caía a los ~30 ms, clamp de potencia CB en split, factor de potencia PA rancio al cruzar banda en la UI v2, volcado de HardFault, anchura del waterfall).
- **2.7.10**: BAND± recorre una lista fija de bandas (160 a 10 m + CB).
- **2.7.11**: revisión general — tamaño de `bool` distinto entre el núcleo y 11 ficheros, turnos de FT4/FT2, VIS estándar en SSTV, baliza CW/QRSS, salto de bandas WSPR (F1 largo) y comprobación de hora, sin cambio de banda en TX, frecuencias FT2/SSTV/NAVTEX, y FT8 sigue activo tras su menú rápido.

### Funciones añadidas

**Interfaz (UI v2, estilo Icom, 320×240)**
- Capa gráfica nueva: fuentes DejaVu antialias, temas Oscuro, Alto contraste y Nocturno Rojo.
- Pantalla principal estilo Icom: barra de estado con píldoras, VFO grande, medidor S/Po/SWR/ALC, espectro, cascada y teclas F.
- Plan de bandas IARU R1 sobre el espectro y aviso de TX fuera de banda.
- Menú técnico completo redibujado + menú rápido contextual 2×4 + lanzador APPS 3×3.
- Barra de encoders fiel a M1–M3 (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN).
- Potencia siempre visible, avisos emergentes estilo Icom (OSD), toasts, mensaje de filtro RX, temperatura/TCXO, selector de banda táctil.
- Subrayado del paso de sintonía, candado de bloqueo y banda en la cabecera.
- Franja de texto de los decodificadores RTTY/PSK/CW.
- Atajos: pulsación larga en el reloj = guardar configuración; F4 largo = TX deshabilitada.
- Splash de arranque FÉNIX animado: progreso, panel de problemas y aviso de firmware nuevo; tocar = saltar.
- Teclas: F1 corto = menú rápido, F1 largo = menú técnico, F2 = SPLIT, F3 = VFO A/B, F4 = TUNE, F5 corto = MODO+, F5 largo (o toque en APPS) = lanzador 3×3; F5 = SALIR en pantallas secundarias.
- Táctil: tocar para sintonizar (paso según zoom), pulsación larga = zoom.
- **Banda CB 27 MHz** (B2.7.8): celda en el selector de bandas + parada en BAND±; píldora «CB CHnn EU/US» que sigue al VFO; selector de región EU/US tocando la píldora CB (tabla real FCC 47 CFR 95.963 / CEPT ECC(11)03, 40 canales).
- **TX «warn-only»** (B2.7.8): los segmentos restringidos (beacon, guard, fuera de banda) mantienen el banner rojo pero **no bloquean** el TX — la decisión es del operador (afecta a FT8/FT4/FT2/WSPR y al Send de SSTV).
- **Arreglos de campo G1–G4** (B2.7.8, [`docs/GAP-ANALYSIS-UHSDR.md`](docs/GAP-ANALYSIS-UHSDR.md)): modo memoria accesible (pulsación larga en la zona de metros + píldora MEM), macros del keyer usables en la pantalla principal (F1–F5 con passthrough), snap-carrier (F2 largo, con el marcador fantasma corregido) y dígitos del VFO coloreados según el estado del LO.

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
- **FT2** RX+TX (B2.7.8): FT4 a doble velocidad de símbolo (slot de 3,75 s); la píldora de protocolo cicla FT8 → FT4 → FT2.
- **SSTV** RX (VIS + 8 modos Robot/Martin/Scottie/PD) y **WEFAX** RX, con guardado BMP en pendrive.
- **SSTV TX** (B2.7.8): APPS tile 1 con pulsación larga → pantalla propia con explorador del pendrive (BMP 320 px de ancho validados), 6 modos (Martin M1/M2, Scottie S1/S2, PD 90/120) y envío **explícito** (F3 ENVIAR; durante la TX pasa a PARAR): la radio nunca se teclea sola.
- **NAVTEX / SITOR-B**, decodificador **CW mejorado (CW2)**, **PSK con AFC** y vista de texto.
- Balizas **WSPR-2** (F1 largo = salto por 9 bandas; transmite en todas) y **CW/QRSS**.
- Al entrar en un modo digital: USB (SSTV: LSB en 80/40 m) + filtro ancho + NR/notch apagados, Banda± salta a las frecuencias estándar; al salir se restaura todo.

**Hora, log y herramientas**
- Reloj UTC por software: asistente SYNC, corrección por DT de FT8, marcador de minuto de RWM/WWV, hora por CAT.
- Log de QSO en EEPROM (~3.800 registros), exportación ADIF, copia y restauración de configuración en pendrive USB, volcado por CAT.
- Analizador de ROE, escáner de propagación FT8, salida/puesta de sol, alarma de batería.
- **Elecraft T1** por el jack KEY (punta = DATA = PE1, anillo = TUNE = PE0), con limitación en lazo cerrado a 1 W (0,5–2 W). **Requiere adaptador con MOSFET en la línea TUNE** ([`docs/ADAPTADOR-T1.md`](docs/ADAPTADOR-T1.md)): conectado directamente, el T1 se bloquea (su entrada TUNE está referida a su pila de 9 V). F4 = TUNE (portadora tras el pulso, hasta ROE estable 2 s o 10 s). Menú propio **«Elecraft T1»**: modo del jack, potencia, TUNE por transistor (B2.7.7), seguir banda (No/Toque/Pulsado), enviar banda, bypass, respuestas, línea DATA/TUNE, último pulso, resistencias de DATA y TUNE. Comando debug `t1`. Protocolo según manual rev B (B2.7.3): TUNE de 600 ms y petición de banda de 50 ms contestada desde la interrupción. Prueba: [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md), diagnóstico: [`docs/AUDITORIA-T1.md`](docs/AUDITORIA-T1.md).
- Instrumentación en *System Info*: heap, pila máxima, márgenes, carga de CPU, bucle principal.
- **Modo debug por USB** (B2.7→B2.7.6): ~70 comandos de consulta, control, captura, autodiagnóstico, TX de pruebas y emergencia; caja negra que sobrevive al reinicio (**también a reinicios por watchdog**); reinicio automático tras fallo grave con protección contra bucles (modo seguro a partir del 3.º, parada en el 5.º); marca 0x55 del bootloader en cada reinicio provocado; programa PC `tools/fenix_dbg.py`. Se entra escribiendo `hello` en el puerto COM del CAT. Probado en radio (auditoría 2.7.2: sin cuelgues ni fugas). Uso y diseño: [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md).
- Menú **EA2OY Settings**: indicativo, locator, jack KEY, tema, alarma de batería, log/USB, pico central, calibrar fondo, ancho de espectro, espectro centrado (la potencia del T1 pasó al menú «Elecraft T1» en B2.7.3).

### Documentación

- [`docs/FENIX.md`](docs/FENIX.md) — referencia completa: funciones, registro de decisiones, limitaciones conocidas y mapa de EEPROM.
- [`docs/AUDIT-FENIX-2.7.11.md`](docs/AUDIT-FENIX-2.7.11.md) — revisión general de la Beta 2.7.11: fallos corregidos, pruebas y pendientes.
- [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md) — modo debug por USB: protocolo, comandos, capturas y caja negra (Beta 2.7+).
- [`docs/ADAPTADOR-T1.md`](docs/ADAPTADOR-T1.md) — adaptador con MOSFET para la línea TUNE del Elecraft T1.
- [`docs/AUDITORIA-T1.md`](docs/AUDITORIA-T1.md) — diagnóstico y pruebas del T1 (Beta 2.7.6).
- [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md) — prueba del afinador Elecraft T1 con la Beta 2.7.4: cable TRS, orden de conexión, menú y verificaciones.
- [`docs/GAP-ANALYSIS-UHSDR.md`](docs/GAP-ANALYSIS-UHSDR.md) — análisis de huecos frente a UHSDR upstream (df8oe 2.12.2): áreas comparadas y los arreglos de campo G1–G4.
- [`docs/MANUAL-USUARIO.md`](docs/MANUAL-USUARIO.md) — manual de operación completo en español: teclas, píldoras, modos, banda CB y reglas de seguridad.
- [`docs/MANUAL-Tecnico.md`](docs/MANUAL-Tecnico.md) — manual técnico en español: arquitectura, build, flasheo, EEPROM y límites de recursos.

### Créditos y licencia

Basado en **UHSDR** (Andreas DF8OE y comunidad) y **mcHF** (Chris M0NKA, Clint KA7OEI). Componentes de terceros: ft8_lib (MIT), fuentes DejaVu (OFL), cty.dat (AD1C), plan de bandas IARU R1. Todo el firmware se distribuye bajo **GPLv3**.

---

## 🇬🇧 English

### What it is

FÉNIX firmware for the mcHF: a new Icom-style interface (UI v2), integrated digital modes, software clock and QSO log, plus native Elecraft T1 tuner support. UHSDR's menu model, configuration and calibration are kept intact.

### Downloads

Beta 2.7.11 compiled binary: [Releases → FÉNIX Beta 2.7.11](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.11) (`fw-mchf.bin`, MD5 `a67dffb5163555ea7b7f75f77019cca5`). Manual flashing. **General firmware review**: every documented function was compared with what the code does and the faults were fixed, among them FT4/FT2 slot parity, the SSTV VIS code, the CW/QRSS beacon, WSPR, BAND± during TX and dial frequencies. Full list: [`docs/AUDIT-FENIX-2.7.11.md`](docs/AUDIT-FENIX-2.7.11.md) *(Spanish)*. **PC-verified; not yet tested on the radio.** Never transmit without an antenna or dummy load.

### Beta history

- **Beta 2**: UI faithful to the original, pop-up warnings and FÉNIX splash.
- **2.1**: centre-spike suppression.
- **2.2**: visible filter passband and centred frequency.
- **2.3**: experimental 96 kHz spectrum (48 kHz default, automatic fallback).
- **2.4**: touch fixed, no flicker on width label and beacon balloon, «Espectro centrado» option.
- **2.5**: waterfall and spectrum trace follow the VFO while tuning.
- **2.6**: full-height waterfall, no legacy S-meter scale on TX, step change by tapping the step label.
- **2.6.1**: fixed waterfall recalculating without pause.
- **2.7**: USB debug mode, black box surviving reboots, automatic restart after a serious fault.
- **2.7.1**: diagnosis of the debug-session hang (0x55 mark, session-less `!!crash`, watchdog).
- **2.7.2**: **fixed the USB freeze on messages of 61–64 bytes or more** (ST USB HAL). Radio-tested: full audit without hangs or leaks.
- **2.7.3**: Elecraft T1 protocol per manual rev B and its own «Elecraft T1» menu.
- **2.7.4**: audit fixes (debug decimals, `dsp gen`, `band`, CRC32 in captures, variable 411, watchdog hangs in the black box).
- **2.7.5–2.7.6**: T1 diagnostics (DATA/TUNE levels, last pulse), configurable resistors, edge log, `t1` debug commands.
- **2.7.7**: **«TUNE por transistor»** option for the MOSFET adapter (`ADAPTADOR-T1.md`).
- **2.7.8**: SSTV TX (6 modes, USB explorer, explicit send), FT2 RX+TX, G1–G4 field-gap fixes, CB 27 MHz band (40 channels, EU/US region, VFO-following channel display) and warn-only TX (restricted segments warn but don't block).
- **2.7.9**: bug-fix release — audit of the code shared with UHSDR 2.12.2; 6 bugs fixed (BAND± band cycling in frequency order + HF+CB limit, SSTV TX dropping ~30 ms, CB power clamp in split, stale PA power factor on v2 band changes, HardFault dump, waterfall width).
- **2.7.10**: BAND± walks a fixed band list (160 to 10 m + CB).
- **2.7.11**: general review — `bool` size mismatch between the core and 11 files, FT4/FT2 slot parity, standard SSTV VIS, CW/QRSS beacon, WSPR band hopping (F1 long) and time check, no band change during TX, FT2/SSTV/NAVTEX frequencies, FT8 kept behind its quick menu.

### Added features

**Interface (UI v2, Icom style, 320×240)**
- New graphics layer: antialiased DejaVu fonts, Dark, High-contrast and Red-Night themes.
- Icom-style main screen: status bar with pills, large VFO, S/Po/SWR/ALC meter, spectrum, waterfall and F-keys.
- IARU R1 band plan over the spectrum and out-of-band TX warning.
- Full technical menu redrawn + contextual 2×4 quick menu + 3×3 APPS launcher.
- Encoder bar faithful to M1–M3 (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN).
- Always-visible power, Icom-style OSD pop-up warnings, toasts, RX filter message, temperature/TCXO, touch band selector.
- Tuning-step underline, lock indicator and band in the header.
- RTTY/PSK/CW decoder text strip.
- Shortcuts: long press on the clock = save configuration; F4 long = TX disabled.
- Animated FÉNIX boot splash: progress, problems panel and new-firmware notice; tap = skip.
- Keys: F1 short = quick menu, F1 long = technical menu, F2 = SPLIT, F3 = VFO A/B, F4 = TUNE, F5 short = MODO+, F5 long (or APPS tap) = 3×3 launcher; F5 = EXIT on secondary screens.
- Touch: tap to tune (step follows zoom), long press = zoom.
- **CB 27 MHz band** (B2.7.8): cell in the band selector + BAND± stop; «CB CHnn EU/US» pill following the VFO; EU/US region selector by touching the CB pill (real FCC 47 CFR 95.963 / CEPT ECC(11)03 table, 40 channels).
- **Warn-only TX** (B2.7.8): restricted segments (beacon, guard, out of band) keep the red banner but **do not block** TX — the decision is the operator's (affects FT8/FT4/FT2/WSPR and SSTV Send).
- **Field-gap fixes G1–G4** (B2.7.8, [`docs/GAP-ANALYSIS-UHSDR.md`](docs/GAP-ANALYSIS-UHSDR.md)): memory mode reachable (long press in the meter zone + MEM pill), keyer macros usable on the main screen (F1–F5 passthrough), snap-carrier (F2 long, stray-marker regression fixed) and VFO digits coloured by LO status.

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
- **FT2** RX+TX (B2.7.8): FT4 at double symbol rate (3.75 s slot); the protocol pill cycles FT8 → FT4 → FT2.
- **SSTV** RX (VIS + 8 Robot/Martin/Scottie/PD modes) and **WEFAX** RX, saving BMP to USB stick.
- **SSTV TX** (B2.7.8): APPS tile 1 long press → own screen with USB stick explorer (320 px-wide BMPs validated), 6 modes (Martin M1/M2, Scottie S1/S2, PD 90/120) and **explicit** send (F3 SEND; becomes PARAR during TX): the radio is never keyed automatically.
- **NAVTEX / SITOR-B**, improved **CW decoder (CW2)**, **PSK with AFC** and text view.
- **WSPR-2** beacons (F1 long = hop over 9 bands; it transmits on all of them) and **CW/QRSS** beacons.
- Entering a digital mode: USB (SSTV: LSB on 80/40 m) + wide filter + NR/notch off, Band± jumps to standard frequencies; everything is restored on exit.

**Clock, log and tools**
- Software UTC clock: SYNC assistant, FT8 DT correction, RWM/WWV minute mark, CAT time.
- QSO log in EEPROM (~3,800 records), ADIF export, configuration backup/restore to USB stick, CAT dump.
- SWR analyser, FT8 propagation scanner, sunrise/sunset, battery alarm.
- **Elecraft T1** via the KEY jack (tip = DATA = PE1, ring = TUNE = PE0), closed-loop limited to 1 W (0.5–2 W). **Requires a MOSFET adapter on the TUNE line** ([`docs/ADAPTADOR-T1.md`](docs/ADAPTADOR-T1.md)): connected directly, the T1 locks up (its TUNE input is referenced to its internal 9 V battery). F4 = TUNE (carrier after the pulse, until ROE stable for 2 s or 10 s). Own **«Elecraft T1»** menu: jack mode, power, TUNE by transistor (B2.7.7), follow band (No/Touch/Pressed), send band, bypass, responses, DATA/TUNE line, last pulse, DATA and TUNE resistors. Debug command `t1`. Protocol per manual rev B (B2.7.3): 600 ms TUNE and 50 ms band request answered from the interrupt. Test: [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md), diagnostics: [`docs/AUDITORIA-T1.md`](docs/AUDITORIA-T1.md). *(Spanish)*
- Instrumentation in *System Info*: heap, max stack, margins, CPU load, main loop.
- **USB debug mode** (B2.7→B2.7.6): ~70 commands for query, control, capture, self-diagnosis, test TX and emergency; black box surviving reboots (**including watchdog restarts**); automatic restart after a serious fault with loop protection (safe mode from the 3rd, stop at the 5th); 0x55 bootloader mark on every firmware-initiated restart; PC program `tools/fenix_dbg.py`. Enter by typing `hello` on the CAT COM port. Radio-tested (2.7.2 audit: no hangs, no leaks). Usage and design: [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md).
- **EA2OY Settings** menu: callsign, locator, KEY jack, theme, battery alarm, log/USB, centre spike, background calibration, spectrum width, centred spectrum (T1 power moved to the «Elecraft T1» menu in B2.7.3).

### Documentation

- [`docs/FENIX.md`](docs/FENIX.md) — full reference: features, decision log, known limitations and EEPROM map. *(Spanish)*
- [`docs/AUDIT-FENIX-2.7.11.md`](docs/AUDIT-FENIX-2.7.11.md) — Beta 2.7.11 general review: faults fixed, tests and open points. *(Spanish)*
- [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md) — USB debug mode: protocol, commands, captures and black box (Beta 2.7+). *(Spanish)*
- [`docs/ADAPTADOR-T1.md`](docs/ADAPTADOR-T1.md) — MOSFET adapter for the Elecraft T1 TUNE line. *(Spanish)*
- [`docs/AUDITORIA-T1.md`](docs/AUDITORIA-T1.md) — T1 diagnostics and tests (Beta 2.7.6). *(Spanish)*
- [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md) — Elecraft T1 tuner test with Beta 2.7.4: TRS cable, connection order, menu and checks. *(Spanish)*
- [`docs/GAP-ANALYSIS-UHSDR.md`](docs/GAP-ANALYSIS-UHSDR.md) — gap analysis vs UHSDR upstream (df8oe 2.12.2): compared areas and the G1–G4 field fixes. *(Spanish)*
- [`docs/MANUAL-USUARIO.md`](docs/MANUAL-USUARIO.md) — full Spanish operation manual: keys, pills, modes, CB band and safety rules. *(Spanish)*
- [`docs/MANUAL-Tecnico.md`](docs/MANUAL-Tecnico.md) — Spanish technical manual: architecture, build, flashing, EEPROM and resource limits. *(Spanish)*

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
