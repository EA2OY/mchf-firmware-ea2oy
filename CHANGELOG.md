# Changelog — FÉNIX (EA2OY / fork de UHSDR)

Registro de cambios del firmware FÉNIX para la radio **M0NKA mcHF v0.6** (STM32F407),
fork de **UHSDR 2.12.2** (df8oe). / Firmware changelog for the **M0NKA mcHF v0.6**
(STM32F407), a fork of **UHSDR 2.12.2** (df8oe).

Basado en [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/). El registro
autoritativo de funciones/decisiones/limitaciones es `FENIX.md` (y `docs/FENIX.md`).
Based on Keep a Changelog. The authoritative feature/decision/limitation log is
`FENIX.md`.

---

## [Beta 3.0] — sin publicar / unreleased · commit `c6b94b60`

Verificado en PC, **sin probar en la radio** / PC-verified, **not tested on the radio**. Incluye la 2.9.1, que no se publicó / includes 2.9.1, never released.

### ⚠️ Seguridad / Safety
- **La ROE podía salir 1.0 sin serlo** (antena suelta, sin potencia o con la lectura del punto anterior). **Las versiones anteriores, incluida la 2.9, tienen este fallo: no te fíes de un 1.0 en ellas.** Ahora sale «--» si no se puede medir / **SWR could read 1.0 when it was not** (open antenna, no power, or the previous point's reading). **Earlier versions, 2.9 included, have this bug: do not trust a 1.0 there.** It now shows "--" when it cannot be measured.
- El analizador vuelve a la frecuencia del operador y no barre fuera de banda / the analyzer returns to the operator's frequency and refuses to sweep out of band.

### Añadido / Added
- **Tres paneles** para la pantalla principal: clásico, medidor de aguja con los dos VFO y espectro en relieve 3D / **three main-screen panels**: classic, needle meter with both VFOs, and 3D relief spectrum.
- **MORSE**: entrenador con letras (Koch), grupos, palabras, indicativos y pile-up. No transmite / **Morse trainer**: letters (Koch), groups, words, callsigns and pile-up. It never transmits.
- **FAX**: 18 emisoras con sus frecuencias y horarios, y ayuda para sintonizar / **weather fax**: 18 stations with frequencies and schedules, and a tuning aid.
- **NAVTEX**: cada aviso con su tipo y su color, sin repetir los ya recibidos, y filtro por tipo / each warning titled and coloured by kind, repeats skipped, and a filter by kind.
- **WSPR RX**: resumen por banda / summary per band.
- Analizador: ancho de banda con ROE menor de 2 y tres medidas por punto / bandwidth below SWR 2 and three readings per point.

### Cambiado / Changed
- **Táctil**: revisado cada punto de cada pantalla; lo que parece un botón hace algo / **touch**: every point of every screen was checked; what looks like a button does something.
- Menú rápido, avisos y ayudas en español / quick menu, notices and help in Spanish.
- FT8/FT4/FT2: **F1 corto abre el menú rápido y F1 largo llama CQ** (en la 2.9, corto = CQ). La puesta en hora se abre tocando el reloj / **short F1 opens the quick menu, long F1 calls CQ** (in 2.9, short = CQ). Tap the clock for the time wizard.

### Corregido / Fixed
- FAX: el segundo mapa seguido no llegaba nunca, y la imagen salía deformada / the second map in a row never came, and the picture was distorted.
- FT8/FT4/FT2: F1 dejaba acabar el mensaje en curso; ahora PARAR lo corta / stopping with F1 let the current message finish; it is now cut.
- El texto de RTTY, PSK y CW bajo la cascada podía perder las últimas letras / the decoded text under the waterfall could lose its last letters.
- El manual de la 2.9 decía que F1 larga abría el menú rápido; abría la puesta en hora / the 2.9 manual said long F1 opened the quick menu; it opened the time wizard.

## [Beta 2.9] — 2026-12-26 · commit `3ec0dc0a`

Verificado en PC, **sin probar en la radio** / PC-verified, **not tested on the radio**.

### Añadido / Added
- **Lectura FT8 fina** (de fábrica apagada): 758 de 1289 mensajes del corpus frente a 584 / optional **fine FT8 decoding** (off by default): 758 of 1289 corpus messages instead of 584.
- La lectura Normal pasa de 590 (2.8) a 584: acaba antes para contestar en su turno / normal decoding goes from 590 (2.8) to 584, because it ends earlier so answers go out in their slot.
- **FT8**: países nuevos, estaciones vigiladas, filtro de CQ nuevos, CQ dirigido, frecuencia de TX libre, responder a un CQ (apagado de fábrica) y Hound / new countries, watch list, new-CQ filter, directed CQ, free TX frequency, CQ answering (off by default) and Hound mode.
- **WSPR RX**, **balizas NCDXF** y **DSC** / **WSPR receive**, **NCDXF beacons** and **DSC**.
- **SSTV**: PD50, PD160, PD180, PD240, PD290, Scottie DX y SC2-180, e indicativo tras la imagen (FSKID) / seven more modes and the callsign after the picture (FSKID).
- **TEXTOS**: textos preparados en CW, RTTY y PSK / prepared texts for CW, RTTY and PSK.
- **Analizador de ROE**: cuánto alargar o acortar el hilo / **SWR analyzer**: how much to lengthen or shorten the wire.

### Corregido / Fixed
- FT8: límite de 20 transmisiones desatendidas, RR73 repetido si hace falta y respuesta en su turno / 20 unattended transmissions at most, RR73 repeated when needed, answers in the right slot.
- SSTV: una imagen gris reiniciaba la recepción, y el modo forzado borraba la imagen acabada / a grey picture restarted reception, and forced mode erased the finished picture.
- WEFAX: fase con pulso blanco. NAVTEX: engancha con cualquier fase de bit / WEFAX white phasing pulse; NAVTEX locks on any bit phase.

## [Beta 2.8] — 2026-12-25 · commit `bc7ecfa5`

Verificado en PC, **sin probar en la radio** / PC-verified, **not tested on the radio**.

### Añadido / Added
- **JTTY** (WSJT-X 3.2, sucesor de RTTY en concursos): recepción de toda la banda de audio y transmisión, sin turnos ni reloj / full receive and transmit, no time slots or clock needed.
- **Concurso**: número de serie o texto fijo, mensajes hechos en CW/RTTY/PSK, `#` y `#+` en las macros, ADIF con STX/SRX en los QSO de JTTY / contest exchange, ready-made messages, ADIF serials for JTTY QSOs.
- **CQ de voz grabado en la radio**: tres mensajes de hasta 90 s, con medidor, escucha y nivel propio; mantener la tecla los repite (pausa de 1 a 15 s, 10 minutos como mucho). También valen WAV hechos en el PC / **voice keyer recorded on the radio**: three messages up to 90 s with meter, playback and TX level; hold a key to repeat. PC-made WAV files also work.
- **Teclado USB y hub**: pendrive y teclado a la vez; frecuencia directa, editores, JTTY y texto en CW/RTTY/PSK que sale con Enter / **USB keyboard and hub**: stick and keyboard together; direct frequency entry, editors, JTTY and CW/RTTY/PSK text sent with Enter.
- **40 memorias con nombre** y escaneo / 40 named memories with scan.
- FT8 y JTTY marcan las estaciones que ya están en el log en esa banda y modo / stations already in the log are marked per band and mode.
- Comando de debug `jtty` / `jtty` debug command.

### Corregido / Fixed
- Pendrive: un fallo de lectura o escritura podía darse por bueno, y quitarlo a media escritura bloqueaba la radio varios segundos / USB stick: failed transfers could be reported as good, and pulling the stick mid-write froze the radio for seconds.
- Informe de señal de FT8/FT4/FT2: comprimido y desplazado; ahora ±1 dB de −15 a +20 dB / signal reports were compressed and offset.
- FT2 perdía señales con ciertos desfases de tiempo / FT2 missed signals at some time offsets.

### Cambiado / Changed
- APPS tiene 12 aplicaciones; 4 kB más de memoria libre al mover el audio de SSTV TX / 12 apps; 4 kB more free memory.

## [Beta 2.7.12] — 2026-12-24 · commit `08c83bff`

Verificado en PC, **sin probar en la radio** / PC-verified, **not tested on the radio**.

### Cambiado / Changed
- Indicativo y locator vacíos de fábrica: sin indicativo no se transmite en FT8/FT4/FT2, WSPR ni baliza, y se abre el editor / callsign and locator are empty by default: no FT8/FT4/FT2, WSPR or beacon TX until the callsign is set; the editor opens instead.
- El editor comprueba el formato y F4 borra / the editor checks the format, and F4 clears the field.

### Corregido / Fixed
- Cambiar el indicativo con FT8 abierto no tenía efecto hasta salir y entrar / changing the callsign with FT8 open had no effect until reopening it.
- Al mover el cursor, el editor añadía una «A» en las casillas vacías / moving the cursor added an "A" to empty boxes.

## [Beta 2.7.11] — 2026-12-23 · commit `987b7a14`

**ES** — Revisión general; detalle en `docs/AUDIT-FENIX-2.7.11.md`. Verificado en PC, **sin probar en la radio**.
**EN** — General review; details in `docs/AUDIT-FENIX-2.7.11.md`. PC-verified, **not tested on the radio**.

### Corregido / Fixed
- `bool` de 4 y 1 bytes según el fichero: estructuras compartidas mal leídas / `bool` size mismatch between files.
- FT4/FT2: turno equivocado la mitad de las veces / wrong TX slot half of the time.
- FT8/FT4/FT2: radio en TX sin señal, menú rápido que dejaba FT8 a medias, PAR/IMPAR sin efecto / keying without signal, quick menu leaving FT8 half open, slot parity option without effect.
- SSTV TX: código VIS estándar, arranque sin huecos, banda lateral por banda / standard VIS code, gap-free start, sideband by band.
- Baliza CW/QRSS parada tras el primer elemento; WSPR en TX con datos no válidos / beacon stopping after one element; WSPR keyed with invalid data.
- BAND± durante la TX en modos digitales / BAND± during TX in digital modes.
- Frecuencias FT2, FT4 80 m, SSTV 80/40 m, NAVTEX y RWM / dial frequencies.
- «Mic boost» pisaba memoria vecina; versión del modo debug / mic boost overwrote memory; debug version string.

### Añadido / Added
- WSPR: F1 largo salta por 9 bandas (**transmite en todas**) / F1 long hops over 9 bands (**transmits on all of them**).
- WSPR y propagación piden sincronizar la hora / WSPR and the propagation scanner ask for time sync.

## [Beta 2.7.10] — 2026-12-23 · commit `ea13acf2`
- BAND± con lista fija de bandas / BAND± walks a fixed band list. *(La causa publicada entonces era errónea; la real está en la 2.7.11 / the cause given then was wrong; see 2.7.11.)*

## [Beta 2.7.9] — 2026-12-23 · commit `8d30a7f1`
- 6 arreglos en el código compartido con UHSDR 2.12.2 / 6 fixes in the code shared with UHSDR 2.12.2 (`docs/AUDIT-UHSDR-2.7.9.md`).

## [Beta 2.7.8] — 2026-12-22 · commit `1f66ff36`

### Añadido / Added

**ES**
- **SSTV TX** — transmite imágenes SSTV desde el pendrive USB: pantalla propia
  (APPS, tile 1 con pulsación larga), explorador de archivos USB (BMP de 320 px de
  ancho validados), 6 modos (Martin M1/M2, Scottie S1/S2, PD 90/120) y envío
  **explícito** (la radio nunca se teclea sola). Feed *streaming* fila a fila desde
  FatFs (una imagen completa no cabe en los 192 kB del F407).
- **FT2 RX+TX** — FT4 a doble velocidad de símbolo (slot de 3,75 s); la píldora de
  protocolo cicla FT8 → FT4 → FT2.
- **Banda CB 27 MHz** — celda en el selector de bandas + parada en BAND±; píldora
  «CB CHnn EU/US» que sigue al VFO; selector de región EU/US tocando la píldora CB
  (tabla real FCC 47 CFR 95.963 / CEPT ECC(11)03, 40 canales).
- **Arreglos de campo G1–G4** (ver `docs/GAP-ANALYSIS-UHSDR.md`): modo memoria
  accesible (pulsación larga en la zona de metros + píldora MEM), macros del keyer
  usables en la pantalla principal (passthrough de F1–F5), snap-carrier (F2 largo,
  con la regresión del marcador fantasma corregida) y dígitos del VFO coloreados
  según el estado del LO.

**EN**
- **SSTV TX** — transmits SSTV images from the USB pendrive: dedicated screen
  (APPS, tile 1 long-press), USB file explorer (validated 320-px-wide BMPs), 6 modes
  (Martin M1/M2, Scottie S1/S2, PD 90/120) and **explicit** Send (the radio never
  keys by itself). Streaming row-by-row feed from FatFs (a full image doesn't fit the
  192 kB F407).
- **FT2 RX+TX** — FT4 at double symbol rate (3.75 s slot); the protocol pill cycles
  FT8 → FT4 → FT2.
- **CB 27 MHz band** — band-selector cell + BAND± stop; «CB CHnn EU/US» pill
  following the VFO; EU/US region selector by touching the CB pill (real FCC 47 CFR
  95.963 / CEPT ECC(11)03 table, 40 channels).
- **Field-gap fixes G1–G4** (see `docs/GAP-ANALYSIS-UHSDR.md`): memory mode reachable
  (long-press in the meter zone + MEM pill), keyer macros usable on the main screen
  (F1–F5 passthrough), snap-carrier (F2 long-press, stray-marker regression fixed) and
  VFO digits coloured by LO status.

### Cambiado / Changed

**ES**
- **TX «warn-only»** — los segmentos restringidos del plan de bandas (beacon, guard,
  fuera de banda) mantienen el banner rojo/aviso pero **ya no bloquean** la
  transmisión; la decisión es del operador (afecta a FT8/FT4/FT2/WSPR y al Send de
  SSTV).
- **ATU interno (mchf.at/UT0UM)** — documentado como *hardware autónomo*: no existe
  (ni hace falta) soporte de firmware; funciona con mcHF/UHSDR stock. Ver el cerebro.

**EN**
- **Warn-only TX** — restricted band-plan segments (beacon, guard, out-of-band) keep
  the red banner/warning but **no longer block** transmit; the decision is the
  operator's (affects FT8/FT4/FT2/WSPR and SSTV Send).
- **Internal ATU (mchf.at/UT0UM)** — documented as *autonomous hardware*: no firmware
  support exists (nor is needed); it works on stock mcHF/UHSDR.

> Estado de verificación / Verification status: todo lo de esta beta está verificado
> en PC (compilación, loopback, tests/p2); la prueba **en radio** queda pendiente. /
> Everything in this beta is PC-verified (build, loopback, tests/p2); **on-air**
> testing is pending.

---

## Versiones anteriores / Previous versions

Resumen (el detalle por versión está en `FENIX.md`): / Summary (per-version detail in
`FENIX.md`):

| Beta | Commit | Resumen / Summary |
|---|---|---|
| 2.7.7 | `137b4a7f` | T1: opción «TUNE por transistor» (adaptador MOSFET) / T1 «TUNE by transistor» option (MOSFET adapter) |
| 2.7.6 | `aeafeb6f` | T1: resistencias DATA/TUNE configurables, registro de flancos, cmds debug `t1` / T1 configurable DATA/TUNE resistors, edge logging, `t1` debug cmds |
| 2.7.5 | `b7b2bbe1` | T1: «Enviar banda» (0,6 s) + diagnóstico de la línea DATA/TUNE / T1 «Send band» (0.6 s) + DATA/TUNE line diagnostics |
| 2.7.4 | `dda39fe0` | Correcciones auditoría USB 2.7.2 (decimales debug, `dsp gen`, `band`, CRC32, var. 411, watchdog caja negra) / USB-audit 2.7.2 fixes |
| 2.7.3 | `13d90e1b` | Protocolo Elecraft T1 + menú Elecraft T1 / Elecraft T1 protocol + T1 menu |
| 2.7.2 | `2e5e1bfd` | Corregido el cuelgue USB del HAL / Fixed the USB HAL hang |
| 2.7.1 | `0ff3c577` | Diagnóstico del cuelgue, reinicios con 0x55 / Hang diagnosis, 0x55 restarts |
| 2.7   | `7ee322a5` | Modo debug USB / USB debug mode |
| ≤2.6.x | — | UI v2 estilo Icom, FT8/FT4, SSTV/WEFAX/NAVTEX/CW2/PSK/WSPR, FreeDV eliminado por RAM / Icom-style UI v2, FT8/FT4, SSTV/WEFAX/NAVTEX/CW2/PSK/WSPR, FreeDV removed for RAM |

[Beta 2.7.8]: https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.8
[Beta 2.7.9]: https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.09
[Beta 2.7.10]: https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.10
[Beta 2.8]: https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.8
[Beta 2.7.12]: https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.12
[Beta 2.7.11]: https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta2.7.11
