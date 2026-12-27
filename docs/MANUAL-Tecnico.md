# MANUAL TÉCNICO — FÉNIX (EA2OY)

> Firmware **FÉNIX** (EA2OY fork de UHSDR 2.12.2) para la **M0NKA mcHF v0.6** (STM32F407).
> Manual técnico: arquitectura, build, flasheo, configuración, decisiones, límites de
> recursos y pruebas. Documento vivo del repositorio `EA2OY/mchf-firmware-ea2oy`.
>
> **Referencia autoritativa:** [`FENIX.md`](FENIX.md) (funciones §1, decisiones D1–D55 §2,
> limitaciones §3, mapa EEPROM §4). Este manual **resume y enlaza**, no duplica.
> Manual del operador: [`MANUAL-USUARIO.md`](MANUAL-USUARIO.md).

**Estado:** **Beta 3.0** (rama `ea2oy`, `c6b94b60`): ROE sin valores inventados, paneles, Morse, fax y táctil (D52–D55; pruebas de toda la interfaz en `tests/p16`). Incluye la 2.9.1 (F1 en FT8, D51). Anterior: **Beta 2.9** (`3ec0dc0a`): mejoras traídas de LINCE 7300 (D46–D50). Anterior: **Beta 2.8** (rama `ea2oy`, `bc7ecfa5`): JTTY, concurso, mensajes de voz grabados en la radio, memorias con escaneo, teclado USB y hub (D39–D45). Antes, la 2.7.12 (`08c83bff`, D38). Revisión general de la 2.7.11:
[`AUDIT-FENIX-2.7.11.md`](AUDIT-FENIX-2.7.11.md). Todo verificado en PC; prueba en radio pendiente para lo posterior a la
Beta 2 (`FENIX.md` §3). El fork parte del HEAD exacto de upstream (`dcbebe5f`, 2.12.2):
**no hay cambios upstream pendientes de portar** (`GAP-ANALYSIS-UHSDR.md` §1).

---

## 1. Hardware objetivo

| Componente | Detalle |
|---|---|
| MCU | STM32F407VGT6: 1 MB flash, **128 kB SRAM + 64 kB CCM = 192 kB RAM** |
| EEPROM | 24LC1025 (128 kB, I²C) — **compartida con el códec** (escribir bloquea TX/RX) |
| Pantalla | HY28A/B (ILI9325) paralela 320×240 **táctil** (confirmada en unidad real) |
| Códec | WM8731 (I²C + I²S), 48 kHz nominal |
| Oscilador | Si5351/Si570 (I²C) |
| Arquitectura | Receptor de **conversión directa** con traslación de FI de ±6 kHz |
| Medido en la real | Carga CPU **37 %** en SSB con NR; sin RTC físico |

Datos medidos/confirmados en la unidad real y presupuesto de RAM: neurona
`cerebro_mchf_fenix/neuronas/04_entorno_recursos.md` y §6 abajo.

---

## 2. Arquitectura del firmware

### 2.1 Repos y capas

- **Repo raíz** `mchf-firmware-ea2oy/` (rama `main`): solo conocimiento (md + cerebro
  `cerebro_mchf_fenix/`). **Repo anidado `UHSDR/`** (rama `ea2oy`): el código.
- Base **UHSDR 2.12.2** íntegra: los ~250 ítems de menú, toda la lógica nativa de
  teclas/encoders/DSP/CAT/audio y el almacenamiento **no se ha borrado** (D1); el fork
  solo **añade**. Diff fork-point→ea2oy: 75 commits, 386 ficheros, +51.494/−203 líneas,
  **cero ficheros borrados** (`GAP-ANALYSIS-UHSDR.md` §1).
- **D4:** código nuevo en directorios nuevos; los ficheros UHSDR grandes solo se tocan de
  forma **quirúrgica**.
- **D10:** la UI v2 **solo dibuja** (`if (UiV2_IsActive()) return;` apaga el dibujo
  antiguo); botones/encoders/cajas de diálogo usan el código nativo; v2 intercepta en la
  pantalla principal **solo F1–F5 y el táctil** (`UiV2_OnKey`, `ui_v2_app.c`), y muestra el
  resultado difando un *snapshot* nativo (`UiV2Radio_GetSnapshot`, D11).

### 2.2 Mapa de directorios (código en `UHSDR/mchf-eclipse/`)

| Ruta | Contenido |
|---|---|
| `drivers/ui/v2/` | UI v2: `gfx*.c`/`widgets.c` (capa gráfica), `screen_main.c` (pantalla principal), `menu_v2.c`/`quick_menu.c`, `ui_v2_app.c` (APPS 3×4 + entrada/salida digital), `ui_v2_radio.c` (snapshot, touch-tune, geometría, `SelectCbBand`, `ToggleVfoMem`, `SnapCarrier`, `LoStatus`), `osd.c`, `splash.c`, `band_sel.c` (18 celdas = 17 bandas + CB), `bandplan_iaru_r1.c` (+ segmento CB), `cb_band.{c,h}` (tabla 40 canales FCC/CEPT + regiones EU/US), `scope_clean.c` (pico central D14), `overlay.c` (reutilización de arrays del espectro, D5) |
| `drivers/digimodes/ftx/` | FT8/FT4/FT2: núcleo `ftx.c` (`Ftx_StartEx`, `Ftx_Step`, `Ftx_MemNeeded`), `ftx_tx.c`, `ftx_msg.c`, `ftx_qso.c` (secuenciador), `ftx_cty.c` (DXCC), `ftx_geo.c`, `ft8lib/` (port de ft8_lib MIT), `screen_ftx.c` |
| `drivers/digimodes/sstv/` | SSTV RX (VIS, 8 modos) + **TX** (`sstv_tx.{c,h}` modulador streaming, `sstv_tx_screen.c` UI, `sstv_tx_feed.c` streamer FatFs) |
| `drivers/digimodes/jtty/` | JTTY: `jtty_codec.c` (mensajes, LDPC), `jtty.c` (receptor continuo y transmisor), `screen_jtty.c` |
| `drivers/contest/` | `contest.c` (número e intercambio), `voice_wav.c` (WAV → 12 kHz), `voice_tx.c` (reproducción en TX), `screen_contest.c` |
| `drivers/memories/` | `memories.c` (40 registros en EEPROM + lógica del escaneo), `screen_memories.c` |
| `drivers/digimodes/wefax/`, `navtex/`, `cw2/`, `common/` | WEFAX RX; NAVTEX/SITOR-B; decodificador CW2; utilidades comunes (PSK-AFC, `DigiTextView`) |
| `drivers/digimodes/wspr/` | WSPR-2 (4-FSK 48 kHz + scheduler de salto de bandas), baliza CW/QRSS/FSKCW (`beacon.c`), `tools_screens.c` (ROE, prop FT8, sol/batería), `elecraft_t1.c` (T1) |
| `drivers/debug/` | Modo debug USB: `dbg.c` (sesión, `!!` emergencia), `dbg_cmds.c` (tablas `k_cmds[]`/`k_vars[]`), `blackbox.c` (caja negra `.noinit`) |
| `drivers/audio/` | Cadena de audio; `iq96.c` + `uhsdr_hw_i2s.c` (modo 96 kHz experimental) |
| `drivers/log/` | Log QSO EEPROM (`qso_log.c`), ADIF (`adif.c`), USB (`log_usb.c`, `log_fs.c`), volcado CAT (`log_cat.c`) |
| `drivers/timesync/` | Reloj UTC por software: `timesync.c`, `timesync_dt.c` (corrección FT8), `timesync_wizard.c`, `tsig_detect.c` (marcador RWM/WWV), `timesync_store.c` |
| `drivers/instr/` | Instrumentación (heap, pila máx, carga CPU) en System Info |
| `drivers/cat/`, `drivers/usb/` | CAT FT817 + extensiones; USB device/host |
| `drivers/freedv/` | **Existe pero compilado fuera** (`NO_FREEDV`, `hardware/uhsdr_board_config.h:128`; D2). No tratarlo como activo |
| `basesw/mcHF/Src/` | HAL/bSP: `adc/dac/dma/i2c/i2s/spi/tim/gpio/main.c`, `stm32f4xx_it.c` (interrupciones, HardFault), `usbd_*/usbh_*/usb_host.c`, `fatfs.c`/`user_diskio.c` (pendrive USB host), `fsmc.c` (LCD), `rtc.c` |
| `tests/p1..p13`, `tests/fenix_iq96`, `sim/` | Suites de pruebas PC + simulador PNG 320×240 |
| `third_party/` | `ft8_lib` (MIT), fuentes DejaVu (OFL), `cty.dat` (AD1C), bandplan IARU R1 |

### 2.3 UI v2 (neurona 11)

- Fuentes DejaVu antialias; temas **Oscuro / Alto contraste / Noct. Rojo**; splash animado
  (`splash.c`, assets en `docs/brand/`); menú técnico redibujado con el mismo modelo
  `MenuDescriptor`; quick-menu 2×4 contextual; APPS 3×4 (`ui_v2_app.c`, 12 tiles).
- Invariantes: **D23** sin doble búfer (HY28 lenta, no hay RAM); **D24** 20 huecos de
  manejadores táctiles (antes 8 → fallo Beta 1–2.3); **D25** la cascada se desplaza
  guardando la frecuencia central de cada línea (1 KB) sin tocar el búfer nativo;
  **D26** 56 líneas de cascada (el búfer admite 80).
- Espectro: geometría propia (centro en LO, traslación FI ±6 kHz, zoom), opción
  **Espectro centrado** (D15), supresión de pico central Off/Auto/Calibrado con perfil en
  EEPROM 0x1900 (D14, `scope_clean.c`), banda del filtro visible, marcador TX en split,
  cascada y traza que siguen al VFO.
- Plan de bandas **IARU R1** sobre el espectro + aviso de TX fuera de banda
  (`bandplan_iaru_r1.c`); segmento **CB** añadido (no es IARU; `cb_band.c`).
- Mapa de teclas/zonas táctiles: **[`KEYMAP_BETA2.md`](UHSDR/mchf-eclipse/drivers/ui/v2/KEYMAP_BETA2.md)**
  (auditoría tecla-a-tecla v2 vs nativo). Revisión de la Beta 2: `REVISION_UI_BETA2.md`.

### 2.4 Cadena de audio y modo 96 kHz (neurona 13)

- Cadena DSP a **48 kHz**; la traslación de FI (±6 kHz) desplaza el audio → el **pico
  central es normal** (fuga LO + offset de continua del códec) y se quita **solo en
  pantalla**, nunca en audio (D14).
- **96 kHz experimental (D16–D21):** solo hardware (códec + I2S + DMA de 64 tramas, IRQ a
  1500 Hz); filtro **halfband Kaiser 59 coeficientes polifásico, >85 dB** medidos en la
  banda eliminada, aplicado también a TX (D17); toda la cadena DSP sigue a 48 kHz;
  `ts.samp_rate` sigue a 48 kHz (D21); buffers con `malloc` **solo si se elige** el modo
  (D20, no se pierden 3,5 kB en 48 kHz); recuperación con **marcador EEPROM 0x18F0**
  (D19: se pone antes de arrancar y se borra tras 10 s funcionando; si no, el arranque
  siguiente vuelve a 48 kHz — no se puede usar combinación de teclas porque BAND− al
  encender es la tecla del bootloader). Zooms siguen sobre la señal de 48 kHz (D18).
- `audio/raw/*.bwav` = audio original: **no borrar** (pedido explícito del usuario).

### 2.5 Modos digitales (neuronas 10_ftx, 14_digimodes)

- **FT8/FT4/FT2** (`drivers/digimodes/ftx/`): port de **ft8_lib** (kgoba, MIT) a la API
  `Ftx_*`, troceado en rebanadas (`Ftx_Step`) para no bloquear el firmware.
  `Ftx_StartEx` acepta **dos regiones** (best-fit); cada elemento de trabajo se recorta de
  UNA región contigua. Memoria reutilizada por **overlay** de los arrays del espectro (D5).
  Params de compilación: `FTX_MAX_CANDIDATES=140`, `FTX_MIN_SCORE=10`,
  `FTX_LDPC_ITERATIONS=25`, `FTX_MAX_DECODES=40`; OSR **en runtime** (`Ftx_SetOsr`).
  **FT2** = FT4 a doble velocidad de símbolo (período 0,024 s, slot 3,75 s, spacing
  41,667 Hz) mapeado al camino FT4 con timing explícito (`monitor_config_t.symbol_period/
  slot_time`, fix aditivo 24f0d72a) + fix de rango de búsqueda (−20..+40 bloques, 9546fcb9).
  TX por `Ftx_QueueTx` (ramas FT8/FT4/FT2). RX FT2 verificado decodizando
  (`gen_ft2.c` → `wav_decode -ft2` exacto); TX FT2 verificada en **loopback PC**
  (`loopback_ft2.c`: 'CQ EA2OY FN31', dec=1).
- **SSTV RX** (VIS; Robot/Martin/Scottie/PD, 8 modos) + **SSTV TX** (commit 83e07b1f +
  UI db953496): modulador streaming 12 kHz float (`sstv_tx.c`, keying `f=1500+3.13725·
  level`, inverso exacto del RX), **6 modos** (Martin M1/M2, Scottie S1/S2, PD 90/120;
  Robot 36/72 pendiente). UI: pantalla `SstvTx_Screen` (APPS tile 1 hold-F1) + explorador USB
  (`f_readdir`, BMP 320-wide 24-bit validado) + selector de modo + **Send explícito**
  (gated `UiV2Radio_IsTxAllowed()` + warn-only de plan de bandas; **nunca auto-key**).
  Feed **streaming** BMP fila-a-fila desde FatFs (~1,9 kB cache; imagen completa 160–310 kB
  no cabe en 192 kB) → modulator → ring → ISR 48k TX. Loopback PC (RX intacto recupera la
  imagen, 0 failures; err medio 0.35–1.27/255) y stream loopback PASSED; RAM ~6,5 kB .bss.
- **2.9:** SSTV pasa a 15 modos en RX y 13 en TX, con FSKID (`fskid.c`); `Sstv_StartSplit` recibe dos memorias (historial en el
  bloque de 40 kB). `DigitalMode_LISTEN` (12) alimenta WSPR RX, balizas y DSC desde `Listen_IsrRx12k` (`listen_apps.c`).
  FT8: `Ftx_SetFine` (2×1 con cascada de 4 bits) y `ftx_ops.c` (países, vigiladas, hueco libre).
- **WEFAX** RX (LPM 60/90/120), **NAVTEX/SITOR-B** (4209,5 kHz, dial 4207,8; cobertura RX sin verificar),
  **CW2** (decodificador CW mejorado), **WSPR-2** (TX 4-FSK + scheduler multibanda) y
  **baliza CW/QRSS/FSKCW** (`beacon.c`), **PSK con AFC** y vista de texto común
  (`common/`). RTTY/PSK/CW nativos intactos + franja de texto 14 px bajo la cascada.
- Al entrar en modo digital: USB + filtro ancho + NR/notch off; Banda± a frecuencias
  estándar (`std_freq_for_band`, tablas `k_ft8/k_ft4/k_ft2/k_sstv/k_wspr/k_navtex_freqs`);
  al salir se restaura (`UiV2Radio_SaveAndEnterDigiMode` / `RestoreSavedMode`).
- SSTV/WEFAX también reutilizan el **overlay** del espectro (D5) — misma RAM compartida
  que FT8.

### 2.6 Modo debug USB (neurona 12; protocolo: `FENIX-DEBUG.md`)

- **D27:** en el **mismo puerto USB del CAT** (CDC), texto por líneas, **tablas** de
  comandos (`k_cmds[]`, ~70 comandos) y variables (`k_vars[]`, ~80): añadir = una línea.
  Entrada: `hello` en el COM del CAT, código CAT 0xDB con firma `F N X`, o menú
  «Puerto USB: CAT/Debug/Auto». Salida: `exit`, cerrar puerto, 10 min.
- Permisos: `read` (defecto) / `control` (`unlock control`) / `danger` (`unlock danger`,
  sin código en pantalla, D30). TX de pruebas: `tx dummyload yes` obligatorio, ≤30 s,
  corte al perder USB (P10).
- **Caja negra (D28/D34):** anillo de eventos en sección `.noinit` de RAM (la CCM la borra
  el arranque); sobrevive a reinicios por software/fallo/watchdog; se copia a EEPROM
  (0x1C00, 8 registros de 128 B) tras fallo real. HardFault guarda registros + CFSR/HFSR/
  MMFAR/BFAR + 64 B de pila y reinicia (D29: 3.º seguido → modo seguro; 5.º → se para).
  Detector de cuelgues: la IRQ de audio vigila el latido del bucle principal (>2 s parado
  → guarda 64 direcciones + contadores); watchdog IWDG como última red; registro `hang`
  con `source=watchdog` (D34).
- **D31:** todo reinicio provocado por firmware escribe `0x55` (BOOT_REBOOT) en
  `SRAM2_BASE` antes (si no, el bootloader espera y la radio se apaga).
- **D32 (invariante crítico):** parche local al HAL USB de ST (`PCD_WriteEmptyTxFifo`:
  `>=` y desactivar la interrupción al terminar) + **paquetes CDC ≤60 bytes**. Un paquete
  que llenaba la FIFO de 16 palabras dejaba la CPU atrapada en la IRQ USB (cuelgue de la
  2.7.1, corregido en 2.7.2). **No agrandar la FIFO** (no cabe con la de audio USB).
- Perfilador estadístico: `DMA1_Stream2_IRQHandler` (envoltorio *naked*) muestrea el PC
  interrumpido 1500 veces/s; el PC traduce con `arm-none-eabi-addr2line` + el `.elf`.
- Cliente PC: `tools/fenix_dbg.py` (consola, one-liners, `watch`, capturas IQ/audio/FFT/
  pantalla, `report` en zip). Capturas: bloques `=<n> <base64>` con CRC16 + `=end <bytes>
  <crc32>` (CRC-32 IEEE).
- Estado: implementado Beta 2.7 (fases F1–F6), **probado en radio con la 2.7.2**
  (auditoría completa sin cuelgues ni fugas). Pendientes de la tabla: `menu` (navegar
  menús), `agc trace`, `iq` en vivo, `tests/hw`.

### 2.7 Timesync y log de QSO

- **Reloj UTC por software** (D6, sin RTC): fuentes `TSRC_NONE/EEPROM_EST/MANUAL/FT8/RWM/
  WWV/CAT` (`timesync.h`); corrección por DT de FT8 (`timesync_dt.c`), marcador de minuto
  RWM/WWV (`tsig_detect.c`), hora por CAT (`SET_UTC` 0xA5); estimación en EEPROM
  0x1800–0x180F; hora dudosa marcada en el log. Asistente «HORA UTC»
  (`timesync_wizard.c`: SYNC/EDIT/RADIO/OMIT, armado al segundo :00, timeout radio 120 s).
- **Log QSO** (`drivers/log/qso_log.c`): anillo de registros de **32 B** (`QsoRec`: UTC,
  freq, call, grid, RST sent/rcvd, modo, banda, fuente de hora, flags, CRC16-CCITT) en la
  EEPROM 24LC1025: superblock A en 0x2000 (32 B usados de página de 128 B) y B en 0x2080,
  anillo desde 0x2100 hasta `min(tamaño chip, 0x20000)` (~3.800 QSO). **Toda escritura
  falla con `LOGERR_TX` en TX** (I²C compartido con el códec, D7); escritura por páginas y
  solo en RX. Exportación **ADIF** (`LOG.ADI`, marca hora incierta), volcado por CAT
  (`LOG_DUMP` 0xD1), copia/restauración de configuración en pendrive (`CFGBAK.BIN`).
  El secuenciador FT8 anota QSO con dup-check (128 entradas) y log seguro.
- *Nota:* el rango «0x2000–0x1FFFF» de `FENIX.md` §4 está anotado con el rango invertido;
  el layout real está en `qso_log.h` (ver arriba).

### 2.8 Elecraft T1 (neurona 15)

- `drivers/digimodes/wspr/elecraft_t1.c`: protocolo **rev B** (D33): TUNE de 600 ms,
  DATA en reposo bajo con petición alta de 50 ms contestada **desde la interrupción**
  (tren de bits con IRQ enmascaradas, ~22 ms), portadora después del pulso.
- **D8:** limitación en lazo cerrado a **1 W** (0,5–2 W configurable; la ganancia del PA
  varía por banda). **D35:** conexión con **adaptador MOSFET N en drenador abierto en
  TUNE** (la entrada TUNE del T1 está referida a su pila de 9 V: cualquier carga cuenta
  como botón pulsado → conexión directa = T1 bloqueado); DATA directa.
- Jack KEY: punta = DATA = PE1, anillo = TUNE = PE0 (cable TRS). F4 = TUNE (T1-aware).
  Menú **Elecraft T1** completo (modo jack, TUNE por transistor, potencia, seguir banda,
  enviar banda, bypass, respuestas, línea DATA/TUNE, último pulso, resistencias DATA/TUNE).
  Comando debug `t1` (+ `t1 log/pulse/send/pull`).
- Estado: conexión directa probada en radio → **el T1 se bloquea** (como predice D35);
  **adaptador sin probar** (`FENIX.md` §3). Pendientes: comprobar si el T1 acepta 3,3 V de
  DATA como nivel alto (INFO debe decir B1..B11) y si un toque de 0,3 s basta para
  «Seguir banda».

### 2.9 ATU interno mcHF (mchf.at / UT0UM) — sin acción de firmware

Investigación cerrada 2026-12-22 (`cerebro.md` §3): el ATU interno es **hardware 100 %
autónomo**. Su ATmega328 lleva firmware AES **cifrado y de lectura protegida, nunca
liberado** (K3IT groups.io 1/2025; DG0NF amateurfunk-sulingen 11/2024); **no existe
protocolo UART radio↔ATU**; DF8OE (autor UHSDR) lo confirma: «UHSDR unterstützt
softwareseitig keine ATUs». Cable de 6 wires al conector P1 (placa RF): VF/VR (detectores
SWR, pins 9/10, orden según menú *SWR/PWR Meter FWD/REV Swap* = `CONFIG_FWD_REV_SENSE_SWAP`),
+5V/GND (28/25), botón E3 (21), ánodo verde LD2 (22); RF en serie en el jack ANT. El ATU
lee VF/VR y sintoniza solo durante la portadora de TUNE (LED propio; bypass por E3).
Verificado en clones `m0nka/mcHF` + `df8oe/UHSDR` (cero código ATU) y wiki UHSDR
*Supported-Hardware* (solo hardware). **NO portar/inventar nada**: mcHF/UHSDR/FÉNIX stock
lo soporta sin cambios (el FW no lee los botones de los encoders, solo A/B).

---

## 3. Configuración y EEPROM

### 3.1 Tabla de configuración

- `drivers/ui/ui_configuration.c` → `ConfigEntryInfo[]` (~61 entradas):
  `{ tipo, EEPROM_LOC, &var, default, min, max }`; acceso `UiConfiguration_GetEntry(id)`
  (`ui_configuration.h`); carga `UiConfiguration_LoadEepromValues(...)`.
- Variables de configuración UHSDR: índices **0–447**, incluidas las **EA2OY 432–447**
  (jack KEY, potencia T1, tema, alarma de batería, pico central, 96 kHz, espectro
  centrado, T1 seguir banda, resistencias DATA/TUNE, TUNE por transistor, teclado, lectura FT8, CQ dirigido, frecuencia libre, turno del CQ; `FENIX.md` §4).
- Menús: **EA2OY Settings** (indicativo, locator, jack KEY, tema, pico central, espectro
  centrado, ancho espectro, calibrar fondo, alarma batería, log/USB, ADIF, copia/restaura
  CFG) y **Elecraft T1** (`ui_menu_structure.c`, grupos `MENU_EA2OY` y `t1Group`).
- Bug de upstream corregido por el fork: `EEPROM_CW_DECODER_BLOCKSIZE` declarada
  `ConfigEntry_Int32_16` sobre un `uint8_t` (pisaba bytes adyacentes) → ahora
  `ConfigEntry_UInt8` (`ui_configuration.c`, comentario FENIX; `GAP-ANALYSIS-UHSDR.md` §1).

### 3.2 Mapa EEPROM propio (24LC1025) — resumen de `FENIX.md` §4

| Zona | Uso |
|---|---|
| 0–447 | Variables de configuración UHSDR (incl. EA2OY 432–447) |
| 0x1000–0x1257 | Macros del keyer (UHSDR) |
| 0x1280–0x177F | 40 memorias con nombre (32 B cada una) |
| 0x1800–0x180F | Estimación de la hora (timesync) |
| 0x1880 | Indicativo y locator (`EOY1`); vacíos de fábrica desde la 2.7.12, validados con `station_id.c` (D38) |
| 0x18C0–0x18DF | Concurso: número, texto y opciones (`EOC1`) |
| 0x18F0 | Marcador de arranque seguro de 96 kHz (D19) |
| 0x1900–0x1B1F | Perfil del fondo del espectro (`DCP1`, pico central) |
| 0x1B20–0x1BE5 | Estaciones vigiladas en FT8 (`EOW1`) |
| 0x1BF0–0x1BF7 | Prueba de escritura de `selftest` (se restaura el contenido) |
| 0x1C00–0x1FFF | Caja negra: 8 fallos/cuelgues de 128 B (D28) |
| 0x2000+ | Log de QSO: superblocks A/B + anillo de registros de 32 B (`qso_log.h`) |

---

## 4. Cómo compilar (build)

### 4.1 Toolchain

- **`tools/gcc-arm-8-2019-q3`** (arm-none-eabi-gcc **8.3.1**) + `tools/xpack-windows-build-tools-4.4.1-3`
  (reglas). Golden rule: **compilar siempre con la toolchain del repo**.
- Makefile UHSDR estándar (DL4SAI/DF8OE) en `UHSDR/mchf-eclipse/Makefile`.

### 4.2 Comandos

```sh
# Desde UHSDR/mchf-eclipse (BUILDFOR=F4 es el default):
make firmware BUILDFOR=F4
# → build-f4/fw-mchf.{bin,elf,map} (+ .dfu vía support/hex2dfu/hex2dfu.py)

# O wrapper del fork desde la raíz de UHSDR (configura toolchain/PATH/TEMP y
# imprime tamaños de sección + nº de avisos; baseline: 0 avisos):
sh tools/build-arm.sh [-j N] [clean]
```

- Defaults: `BUILDFOR=F4`, `CONFIGFLAGS=-DUI_BRD_MCHF -DRF_BRD_MCHF`, linker
  `linker/arm-gcc-link_f4_flash1024k.ld`. `DEBUG=1` activa asserts
  (`-DDEBUG -DUSE_FULL_ASSERT -DTRACE`). Out-of-tree: `make -f <ruta>/Makefile ROOTLOC=<ruta> all`.
- **Nota LTO:** el build usa `-flto` (COMPILEFLAGS y LDFLAGS_BASE). En Windows,
  `lto-wrapper` supera el límite de 32 KB de CreateProcess → `tools/build-arm.sh` fuerza
  `TEMP=C:/t TMP=C:/t`. `sh tools/build-arm.sh [clean]` ya lo hace, y enlaza también
  desde Git Bash.
- **`bool`:** en el núcleo UHSDR es `int` (4 bytes). Incluye las cabeceras del núcleo antes que
  nada que traiga `<stdbool.h>`; `UHSDR_ASSERT_BOOL_LAYOUT` detiene la compilación si no (D37).
- RAM real tras cualquier cambio: `arm-none-eabi-size build-f4/fw-mchf.elf` +
  `nm --size-sort -S` sobre el `.elf` (neurona 04; el `.map` de este build no trae
  «Used/Unused» por región → usar símbolos `_eccmram`/`_estack`).
- Verificar **MD5 del binario antes de cada release** (golden rule; MD5 Beta 3.0
  = `7ad2320689f11962b8798f960824de9a`; 2.9 = `de46433114036edc0ddc9f17dc2f1e63`; 2.8 = `aff45a2dd2160146ff6b1a92680c9f61`; 2.7.12 = `f937ff30755140a68a200e7ab4b2911a`).

---

## 5. Flasheo y release

- **El usuario flashea (DFU manual) y pushea; el agente prepara y verifica** (D22).
  Bootloader `bl-mchf`; el Makefile también genera `.dfu` (`hex2dfu.py`) y el modo debug
  permite `reboot dfu` (entrar al bootloader sin pulsar botones).
- **D31:** todo reinicio por firmware escribe `0x55` (BOOT_REBOOT) en `SRAM2_BASE` antes
  (si no, el bootloader espera con la retención de alimentación suelta y la radio se apaga).
- **D29:** HardFault reinicia; a partir del 3.º seguido arranca en **modo seguro** (todo
  experimental apagado solo para ese arranque, `reboot safe`); en el 5.º se para.
- Release: repo GitHub `EA2OY/mchf-firmware-ea2oy` rama `ea2oy`; tag `fenix-betaX.Y.Z` +
  assets `fw-mchf.bin` (+docs); **verificar MD5 antes de subir**; no enlazar tags
  inexistentes; token vía git-credential-manager (nunca en el repo). Procedimiento:
  skill `mchf-fenix-release` / neurona 17_build_release. Releases publicados: de la 2.7.4
  a la 2.7.12.

---

## 6. Límites de recursos (por qué la RAM es el muro)

Números medidos (neurona 04; no estimar — verificar con `nm`/`size` + `calc_ram`):

- **RAM total 192 kB** = 128 kB SRAM (0x20000000) + 64 kB CCM (0x10000000).
- **CCM ~97 % usado** → ~3,4 kB libres (`_eccmram=0x1000f23c`). **SRAM ~13,8 kB libres**
  (fragmentada; pila 1 kB arriba, `_estack=0x2001fff8`).
- Firmware usa ~174 kB (data 3,4 + bss 174,6). Mayores bss: `s_ftx_sram_block` 40 kB,
  `sd` 34 kB (espectro), `mmb` 8 kB, `NR` 5,6 kB.
- **Overlay (D5):** capacidad FT8 actual = espectro `sd` 32 kB + bloque FT8 40 kB =
  **72 kB**, sin `malloc` (la CCM está al 97 %). Cabe FT8 1×1 (65,7 kB) y FT2 1×1 (37,6 kB).
- **RAM por OSR (`Ftx_MemNeeded`, calc_ram):** FT8 1×1 = 65,7 kB; 2×1 = 102 kB; 1×2 = 120 kB;
  2×2 = 193 kB. FT2 1×1 = 37,6 kB; 2×1 = 56 kB.
- **Muros:**
  - **2×2 imposible:** 193 kB de trabajo > 192 kB total del chip.
  - **2×1: resuelto en la 2.9** (D46). A 8 bits la cascada pedía 72,8 kB seguidos; con 4 bits por celda cabe en los
    72 kB de siempre, sin quitar nada a otros modos.
  - **JS8Call RX no cabe** en el F407 (> overlay 72 kB, RAM).
  - **FreeDV se eliminó (D2) justo para dar RAM/flash a FT8/SSTV** (`NO_FREEDV`; el fuente
    queda en el repo y se reactiva con `EXTRACFLAGS=-DWITH_FREEDV`, solo queda fuera de los
    binarios FÉNIX). Consecuencia medida/aceptada: modo FreeDV fuera del ciclo G1 y sus dos
    ítems de menú Debug quedan huérfanos (G7, cosmético).
- **Regla práctica:** todo lo que se añada debe ser **código (flash, sobran)**, no `.bss`
  estático, y menos en CCM. El snapshot v2 es transitorio; algunos bytes allí son gratis
  (p. ej. G1–G4 entraron con RAM delta 0; CB sumó +20 B .bss).

### 6.1 Rendimiento FT8 medido (`RESULTADOS-FT8-OSR.md`)

Corpus `third_party/ft8_lib/test/wav` (~46 WAV, 1289 mensajes de referencia WSJT-X):

| Configuración | Recall | RAM |
|---|---|---|
| EA2OY OSR 1×1 (default firmware) | 590/1289 (45,8 %) | 65,7 kB |
| **2.9, lectura Normal** | 584/1289 (45,3 %) | 72 kB |
| **2.9, lectura Fina** (2×1, 4 bits) | 758/1289 (58,8 %) | 72 kB |
| EA2OY OSR 2×1 (8 bits, solo PC) | 780/1289 (60,5 %) | 102 kB |
| EA2OY OSR 2×2 | 910/1289 (70,6 %) | 193 kB |
| ft8_lib original 2×2 (upstream) | 933/1289 (72,4 %) | — |

- A OSR igual, EA2OY queda a **1,8 puntos** del upstream: el port es fiel; el 1×1 por
  defecto cuesta ~25 puntos por RAM. Candidates 140→280 y LDPC 25→50 no aportan;
  `freq_osr`>2 **degrada** (2×4 = 57,6 %); 2×2 es el óptimo práctico.
- CPU: 2×2 ≈ 2,3× la media por slot (25,2→57,2 ms; peor step 1999→5416 µs); en el F407
  sigue cabiendo en el slot de 12 s gracias al troceado de `Ftx_Step` → **el muro es RAM,
  no CPU**. Pendiente (Rob/EA6APG): medir el `Ftx_Step()` máx en el F407 real (debug USB +
  inyección de audio; solo hay números de PC).

---

## 7. Decisiones clave (resumen de `FENIX.md` §2, D1–D50)

Registro autoritativo: **`FENIX.md` §2** (tabla completa #/decisión/por qué/alternativas).
Las más relevantes para entender el firmware actual:

| # | Decisión (resumen) |
|---|---|
| D1 | Partir de UHSDR 2.12.2 y conservar menús/configuración (toda la calibración del usuario sigue valiendo) |
| **D2** | **FreeDV eliminado (`NO_FREEDV`) para dar RAM/flash a FT8/SSTV** — no caben juntos |
| D4 | Código nuevo en dirs nuevos; ficheros UHSDR grandes solo quirúrgicos |
| **D5** | FT8/SSTV reutilizan los arrays del espectro (**overlay**, sin malloc) — CCM al 97 % |
| D6 | Sin RTC: reloj por software con SYNC manual y corrección por DT |
| D7 | El log solo se escribe en RX y por páginas (I²C compartido con el códec) |
| D8 | T1 con limitación a 1 W en lazo cerrado |
| D10 | La UI v2 solo dibuja; botones/encoders = código nativo |
| D11 | Avisos emergentes por diff de snapshot (un mecanismo para teclas/encoders/CAT) |
| D14 | El pico central es normal; se quita solo en pantalla, nunca en audio |
| D16–D21 | 96 kHz solo en hardware; halfband 59 coef >85 dB; DSP a 48 kHz; buffers malloc bajo demanda; marcador EEPROM para arrancar seguro |
| D23–D26 | Sin doble búfer; 20 huecos táctiles; cascada 56 líneas que sigue al VFO guardando freq. central por línea |
| **D27** | Modo debug en el mismo puerto USB del CAT, texto y con tablas |
| D28/D34 | Caja negra en `.noinit`; registro de cuelgue por watchdog |
| D29–D31 | HardFault reinicia (3.º → modo seguro, 5.º → para); sin código en pantalla para danger; marca 0x55 antes de reiniciar |
| **D32** | Parche HAL USB ST + paquetes CDC ≤60 B (corrige el cuelgue de la 2.7.1) |
| D33/D35 | Protocolo T1 rev B (TUNE 600 ms, petición contestada desde IRQ); adaptador MOSFET obligatorio |
| D22 | Repo GitHub; push y flasheo los hace el usuario |

**Adiciones posteriores a D35** (commits de la rama `ea2oy`, no renumeran decisiones):
**FT2** añadido RX+TX (f661d9dc → e3361adf, enums *appended* `DigitalMode_FT2=10` =
`UIV2_DIGI_FT2`, `TSU_PROTO_FT2=2` → EEPROM estable); **SSTV TX** 6 modos + UI (83e07b1f,
db953496); **G1–G4** arregladas (b251bcf7: memoria accesible por toque largo en metros +
píldora MEM, passthrough de macros keyer, snap-carrier F2-larga + fix de regresión del
marcador fantasma con guarda `UiV2_IsActive()`, colores de estado del LO en dígitos);
**CB 27 MHz + TX warn-only** (1f66ff36: tabla 40 canales FCC/CEPT con huecos y swap
ch23/24/25, display `CB CHnn <región>` que sigue al VFO, selector EU/US, clamp 5/50 mW
exento dentro de la ventana CB, y `BandPlan_IsTxAllowed` deja de bloquear —avisa pero
permite— en FT8/FT4/FT2/WSPR/SSTV; el banner rojo se mantiene).

Carencias de campo restantes vs upstream (`GAP-ANALYSIS-UHSDR.md`): G5 toggle
espectro/cascada en estado muerto, G6 indicador de filtro-path, G7 ítems de menú FreeDV
huérfanos (cosmético), G8 marcadores de modo RTTY/PSK, G9 WPM del decodificador CW, G10
ajustes de display nativos ignorados bajo el tema v2 (cosmético). **Ninguna función de
upstream se ha eliminado** más allá de FreeDV.

---

## 8. Pruebas (test harnesses)

### 8.1 PC — decodificadores y UI (`UHSDR/tests/`)

| Harness | Qué hace |
|---|---|
| `tests/p5/run_tests.sh` + `build_test_ftx.sh` | **test_ftx**: unitario + roundtrip TX/RX + rebanadas `Ftx_Step` (regresión ancla: FT8/FT4/FT2 intactos tras cada cambio) |
| `tests/p5/build_wav.sh` → `wav_decode.exe` | Decodifica corpus WAV con la API `Ftx_*` de producción (MSVC vía `tools/hostcc.bat`; rutas `cygpath -w`, logs UTF-16 → `grep -a`) |
| `tests/p5/eval_osr.py`, `eval_ft8lib.py`, `eval_wavs.py`, `eval_runtime.py` | Recall vs refs WSJT-X; referencia upstream; runtime µs vía `-v` |
| `tests/p5/calc_ram.c` | `Ftx_MemNeeded` por OSR (muro de RAM) |
| `tests/p5/gen_ft2.c` + `build_gen.sh` | Genera FT2 spec-valido («CQ EA2OY FN31») → `wav_decode -ft2` lo decodifica exacto |
| `tests/p5/loopback_ft2.c` + `build_loopback.sh` | **Loopback TX→RX real** (QueueTx→SlotStart→TxStart→IsrTxSample48k→WAV 48 kHz; checks estructurales: silencio 0,5 s, ventana 24000..144960, TX acaba en el slot) → `wav_decode -ft2` dec=1 |
| `tests/p5/sstv_tx_loopback.c` + `sstv_tx_stream_loopback.c` | Loopback SSTV TX (RX intacto recupera la imagen, 0 failures; cadena completa con auto-VIS desde FatFs) |
| `tests/p12` | JTTY: códec contra 4042 mensajes de WSJT-X, receptor con señales reales y transmisor en bucle |
| `tests/p13` | Concurso, WAV, memorias, escaneo, ADIF y las pantallas JTTY, CONCURSO y MEMORIAS |
| `tests/p15` | Lo nuevo de la 2.9: FT8 (Hound, países, hueco libre), WSPR RX, balizas, DSC y FSKID. `run.sh <parte>` ejecuta solo esa |
| `tests/p5/eval_corpus.py` | Corpus FT8 entero con las opciones de `wav_decode` (`-fine`) |
| `tests/p5/eval_snr.py` | Informe de señal de FT8/FT4/FT2 frente a la SNR real |
| `tests/p1..p11` | gfx, UI v2 (p2: PASSED tras G1–G4), menús, keyer, timesync (143/143), log, SSTV (p8), CW/digitext (p9), tools (p10), instrumentación (p11) |
| `tests/fenix_iq96/` | Diseño + test del filtro halfband 96 kHz |
| `sim/` | Simulador PNG 320×240 (validación visual en PC, D3) |

Build PC/MSVC bajo git-bash: rutas SIEMPRE `cygpath -w`; `third_party/ft8_lib` no compila
tal cual en MSVC (VLAs/POSIX/`const int`) — parches en `tests/p5` (no firmware).

### 8.2 Radio — modo debug

- Protocolo y comandos: **`FENIX-DEBUG.md`**; cliente `tools/fenix_dbg.py`; procedimiento
  de auditoría: skill `mchf-fenix-audit`. Informes: `RESULTADOS-AUDITORIA-FENIX*.md`,
  `AUDITORIA-AGENTE*.md`.
- Reglas de auditoría: **no TX** en ninguna forma sin antena/permiso; no flashear
  (`!!dfu`); no escribir EEPROM (`cfg save`, `ee write`, `scope cal`) sin permiso;
  teclas cortas permitidas `g1,g2,g4,m1,m2,m3,stepm,stepp,bandm,bandp`; `!!crash` siempre;
  `!!reset`/`!!safe` write-only (re-enumerar serie después); ventanas ≥4 s para comandos
  lentos; la «muerte» final de streams largos suele ser **falla serie del PC** (handle
  viejo), no cuelgue de firmware → reconectar fresco antes de culpar al firmware.

---

## 9. Limitaciones conocidas y qué falta validar (`FENIX.md` §3, honesto)

- **Sin probar en la radio todo lo posterior a la Beta 2:** geometría del espectro,
  touch-tune, banda del filtro, centrado, pico central, splash, 96 kHz, FT2, SSTV TX, CB,
  G1–G4, warn-only y toda la 2.7.11 y la 2.7.12. En 96 kHz comprobar: carga CPU y margen heap/pila; dBm sin antena
  (bins de 375 Hz); bordes del espectro; **TX en dummy load** buscando imágenes a
  36–48 kHz. En FT2: timing del slot 3,75 s en el F407 real; en SSTV TX: tasa en
  tiempo real + RAM (~6,5 kB .bss) al enlazar.
- **Funciones sin equivalente en v2:** toggle espectro/cascada (G5), indicador de cambio
  de filtro (G6), marcadores de modo (G8). *VFO/memoria ya arreglado (G1).*
- **Medidor de audio en TX:** comprobar si va a saltos.
- **FT8:** tasa 590/1289 sin comparar en radio con ft8_lib original (en PC: §6.1).
  **NAVTEX:** cobertura RX sin verificar. **PSK AFC:** sin comprobar en radio.
- **Elecraft T1:** probar el adaptador con MOSFET; niveles DATA 3,3 V; toque 0,3 s para
  «Seguir banda» (`PRUEBA-T1.md`, `AUDITORIA-T1.md`).
- **Cuelgues con MODO+ y NR** vistos antes de la 2.7.2: no se reprodujeron en la auditoría
  (20 cambios de modo seguidos); probablemente era el fallo USB (D32); queda confirmarlo
  con el uso.
- **Backlog (no implementado):** JS8Call RX (**no cabe**, RAM), memorias con nombre,
  indicativos sobre la cascada, Robot 36/72 en SSTV TX, presets/audio scope/captura BMP/controles CW/grabación
  WAV/numeración de concurso/espectro fijo/att de retroiluminación (ideas IC-7110,
  pendientes de decidir).
- **Contratos que no pueden cambiar** (cerebro §5): protocolo debug USB + `fenix_dbg.py`,
  API `Ftx_*` (`ftx.h`), mapa EEPROM (`FENIX.md` §4), protocolo CAT binario; base UHSDR
  2.12.2 + ft8_lib (MIT) + CMSIS DSP no se reescriben.

---

## 10. Documentación cruzada

| Documento | Para qué |
|---|---|
| [`FENIX.md`](FENIX.md) | **Autoritativo:** funciones §1, decisiones D1–D45 §2, limitaciones §3, mapa EEPROM §4 |
| [`MANUAL-USUARIO.md`](MANUAL-USUARIO.md) | Manual del operador (campo) |
| [`FENIX-DEBUG.md`](FENIX-DEBUG.md) | Protocolo y catálogo completo del modo debug USB |
| [`KEYMAP_BETA2.md`](UHSDR/mchf-eclipse/drivers/ui/v2/KEYMAP_BETA2.md) | Mapa de teclas/zonas táctiles v2 vs nativo |
| [`GAP-ANALYSIS-UHSDR.md`](GAP-ANALYSIS-UHSDR.md) | Fork vs upstream 2.12.2: huecos G1–G10, eliminaciones, regresiones |
| [`RESULTADOS-FT8-OSR.md`](RESULTADOS-FT8-OSR.md) | Recall FT8 por OSR, RAM y CPU medidos |
| `FT8-PLUS-DISENO.md` | Por qué FT8+ 2×1 está bloqueado (contigüidad) |
| `ADAPTADOR-T1.md`, `PRUEBA-T1.md`, `AUDITORIA-T1.md` | Adaptador MOSFET del T1, prueba y auditoría |
| `REVISION_UI_BETA2.md` | Diagnóstico y plan de la UI Beta 2 |
| `cerebro_mchf_fenix/` | Capa de memoria del proyecto (índice `cerebro.md` + neuronas 01–18) |
| `PLAN_FIRMWARE_EA2OY.md` §10, `git log` | Historial completo de commits |

---

*Basado en las fuentes reales del proyecto (FENIX.md, cerebro, código en
`UHSDR/mchf-eclipse/`, GAP-ANALYSIS, RESULTADOS-FT8-OSR, FENIX-DEBUG, KEYMAP_BETA2).
Los números de RAM/recall provienen de mediciones (`calc_ram`, corpus WAV, `nm`/`size`),
no de estimaciones. Lo no verificado en radio se declara como tal.*
