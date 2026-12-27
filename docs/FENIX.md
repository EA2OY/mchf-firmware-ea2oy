# FÉNIX: funciones y decisiones

Firmware **FÉNIX** (EA2OY) para la M0NKA mcHF v0.6, basado en UHSDR 2.12.2 y con licencia GPLv3. Este documento reúne, en un solo sitio:
- §1, todo lo que se ha añadido;
- §2, por qué se hizo así;
- §3, lo que se sabe que no funciona o que no se ha comprobado.

El historial completo de commits está en `PLAN_FIRMWARE_EA2OY.md` §10 y en `git log` (rama `ea2oy` de `UHSDR/`).

**Versiones:**

| Versión | Commit | Estado |
|---|---|---|
| Beta 1 | `15cc9a6e` | Flasheada y probada sin antena |
| Beta 2 | `a1802422` | Compilada |
| Beta 2.1 | `e678fcf7` | Compilada |
| Beta 2.2 | `9e284d97` | Compilada |
| Beta 2.3 | `f0a4b0bf` | Compilada |
| Beta 2.4 | `56ba4b94` | Compilada |
| Beta 2.5 | `8e2d3ab3` | Compilada |
| Beta 2.6 | `f6e4c595` | Compilada |
| Beta 2.6.1 | `a7996bbb` | Compilada |
| Beta 2.7 | `7ee322a5` | Compilada (modo debug USB). Auditoría: la sesión cuelga la radio |
| Beta 2.7.1 | `0ff3c577` | Compilada (diagnóstico del cuelgue, reinicios con 0x55) |
| Beta 2.7.2 | `2e5e1bfd` | Compilada (corregido el cuelgue USB del HAL) |
| Beta 2.7.3 | `13d90e1b` | Compilada (protocolo Elecraft T1 según el manual y menú Elecraft T1) |
| Beta 2.7.4 | `dda39fe0` | Compilada (correcciones de la auditoría 2.7.2: decimales en el modo debug, `dsp gen`, `band`, CRC32, variable 411, cuelgues por watchdog en la caja negra) |
| Beta 2.7.5 | `b7b2bbe1` | Compilada (T1: "Enviar banda" con pulsación de 0,6 s y diagnóstico de la línea DATA/TUNE) |
| Beta 2.7.6 | `aeafeb6f` | Compilada (T1: resistencias de DATA/TUNE configurables, registro de flancos, comandos debug `t1`; prueba `AUDITORIA-T1.md`) |
| Beta 2.7.7 | `137b4a7f` | Compilada (T1: opción "TUNE por transistor" para el adaptador con MOSFET, `ADAPTADOR-T1.md`) |
| Beta 2.7.8 | `1f66ff36` | Compilada (SSTV TX, arreglos de campo G1–G4, banda CB 27 MHz + TX warn-only) |
| Beta 2.7.9 | `8d30a7f1` | Compilada (auditoría del código compartido vs UHSDR 2.12.2: 6 arreglos — BAND± orden de frecuencia + límite HF+CB, SSTV TX, clamp CB/split, potencia PA v2, HardFault r5, ancho waterfall) |
| Beta 2.7.10 | `ea13acf2` | Compilada (fix REAL del ciclo de bandas BAND±: lista fija HF 160-80-60-40-30-20-17-15-12 + CB en orden de frecuencia; la causa real se encontró en la 2.7.11, ver D37) |
| Beta 2.7.11 | `987b7a14` | Compilada (revisión general: `bool` de 4/1 bytes, turnos FT4/FT2, VIS de SSTV, baliza, WSPR, frecuencias y más; `AUDIT-FENIX-2.7.11.md`) |
| Beta 2.7.12 | `08c83bff` | Compilada (indicativo y locator vacíos de fábrica; sin indicativo no se transmite en FT8/FT4/FT2, WSPR ni baliza) |
| Beta 2.8 | `bc7ecfa5` | Compilada (JTTY, concurso, CQ de voz grabado en la radio y con repetición, teclado USB y hub, 40 memorias con escaneo, informe de señal de FT8/FT4/FT2 calibrado, FT2 más sensible al desfase, estaciones ya trabajadas) |
| Beta 2.9 | `3ec0dc0a` | Publicada el 2026-12-26 (mejoras traídas de LINCE 7300: lectura FT8 fina, países nuevos, vigilar, CQ dirigido, frecuencia libre, Hound; WSPR RX, balizas NCDXF, DSC, 7 modos más de SSTV con indicativo, TEXTOS, largo del hilo). MD5 `de46433114036edc0ddc9f17dc2f1e63` |
| Beta 2.9.1 | `828669d1` | No se publicó: va dentro de la 3.0 (FT8: F1 corto = menú rápido, F1 largo = CQ, PARAR inmediato) |
| Beta 3.0 | `c6b94b60` | Publicada el 2026-12-27, sin probar en la radio (ROE inventada corregida, tres paneles, entrenador de Morse, fax con emisoras y horarios, avisos NAVTEX, WSPR por banda, táctil de todas las pantallas). MD5 `7ad2320689f11962b8798f960824de9a` |

De la Beta 2 en adelante solo se ha comprobado en el PC (simulador y pruebas), no en la radio.

---

## 1. Funciones

**Leyenda de la columna "Desde":**
- **B1–B2.3:** versión en la que entró la función.
- **Pn:** paquete de trabajo del plan (§6).
- **"Probado PC":** pruebas en el ordenador.
- **"Probado radio":** comprobado en la mcHF real.

### 1.1 Interfaz (UI v2, estilo Icom, 320×240)
| Función | Desde | Código | Comprobado |
|---|---|---|---|
| Capa gráfica nueva: fuentes DejaVu antialias, temas Oscuro, Alto contraste y Noct. Rojo, widgets | B1 (P1) | `drivers/ui/v2/gfx*.c`, `widgets.c` (todas las rutas cuelgan de `UHSDR/mchf-eclipse/`) | Probado PC y radio |
| Pantalla principal estilo Icom: barra de estado con píldoras, VFO grande, medidor S/Po/SWR/ALC, espectro, cascada y teclas F | B1 (P2) | `screen_main.c` | Probado radio |
| Plan de bandas IARU R1 sobre el espectro y aviso de TX fuera de banda | B1 (P2) | `bandplan_iaru_r1.c` | Probado PC |
| Menú técnico completo redibujado (mismo modelo `MenuDescriptor`) y menú rápido contextual 2×4 | B1 (P3) | `menu_v2.c`, `quick_menu.c` | Probado radio |
| Lanzador APPS 3×4 (3×3 hasta la 2.7.12) | B1 (P12) | `ui_v2_app.c` | Probado radio |
| Barra de encoders fiel a M1–M3, con todas sus funciones (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN) | B2 | `screen_main.c`, `ui_v2_radio.c` | Probado PC |
| Potencia siempre visible (píldora) | B2 | idem | Probado PC |
| Avisos emergentes estilo Icom al cambiar un valor | B2 | `osd.c` | Probado PC |
| Subrayado del paso de sintonía, candado de bloqueo, banda en la cabecera | B2 | `screen_main.c` | Probado PC |
| Mensajes nativos como avisos breves (toast) | B2 | idem | Probado PC |
| Franja de texto de los decodificadores RTTY/PSK/CW | B2 | idem | Probado PC |
| Temperatura y TCXO, selector de banda táctil | B2 | `band_sel.c` | Probado PC |
| Atajos: pulsación larga en el reloj = guardar configuración; F4 largo = TX deshabilitada | B2 | `ui_v2_app.c` | Probado PC |
| Mapa de teclas y zonas táctiles | B2 | `drivers/ui/v2/KEYMAP_BETA2.md` | — |
| Splash de arranque FÉNIX animado: progreso, panel de problemas, aviso de firmware nuevo; tocar = saltar | B2 | `splash.c`, `docs/brand/` | Probado PC |
| **Banda CB 27 MHz**: celda en el selector de bandas + parada en BAND±; píldora "CB CHnn EU/US" que sigue al VFO; selector de región EU/US tocando la píldora CB (tabla real FCC 47 CFR 95.963 / CEPT ECC(11)03, 40 canales) | B2.7.8 | `cb_band.{c,h}`, `band_sel.c`, `bandplan_iaru_r1.c`, `screen_main.c` | Sin probar |
| **TX "warn-only"**: los segmentos restringidos (beacon, guard, fuera de banda) mantienen el banner rojo pero **no bloquean** el TX; FT8/FT4/FT2/WSPR (TX automática) y SSTV (Send) avisan y continúan | B2.7.8 | `bandplan_iaru_r1.c`, `ui_v2_app.c`, `sstv_tx_screen.c`, `radio_management.c` | Sin probar |
| G1: modo memoria accesible (pulsación larga en la zona de metros + píldora "MEM") | B2.7.8 | `ui_v2_radio.c`, `screen_main.c`, `ui_v2_app.c` | Sin probar (solo revisado) |
| G2: macros del keyer usables en la pantalla principal (F1–F5 pasan al keyer nativo cuando está activo; etiquetas del keyer en las softkeys) | B2.7.8 | `ui_v2_app.c` | Sin probar (solo revisado) |
| G3: snap-carrier accesible (F2 largo); corregido el marcador fantasma de coords legacy sobre el espectro v2 (regresión) | B2.7.8 | `ui_v2_radio.c`, `ui_spectrum.c` | Sin probar (solo revisado) |
| G4: dígitos del VFO coloreados según el estado del LO (blanco/ámbar/naranja/rojo) | B2.7.8 | `ui_v2_radio.c`, `screen_main.c` | Sin probar (solo revisado) |
| **Ciclo de bandas BAND±**: recorre las bandas reales del mcHF — HF 160-80-60-40-30-20-17-15-12 + CB — en orden de frecuencia, con lista fija (independiente de `band_enabled[]`; causa real del fallo en D37); corrige que la 2.7.9 ciclase 160-80-20-CB-10-430 | B2.7.10 | `ui_v2_app.c` (`UiV2_BandStep`), `ui_driver.c` (`UiDriver_InitBandSet`) | Verificado PC (desensamblado); radio pendiente |
| **Tres paneles** para la pantalla principal: clásico, medidor de aguja con los dos VFO y espectro en relieve 3D. Menú «Panel principal» o app PANEL | B3.0 | `screen_main.c` (`k_lay`) | Probado PC (`tests/p16`) |
| **Táctil revisado punto por punto**: cabeceras, filas, flechas y frecuencias de cada pantalla hacen algo. Textos en español | B3.0 | `ui/v2/`, `contest/`, `digimodes/` | Probado PC (`tests/p16`: mapa de toques y de teclas) |

### 1.2 Espectro y cascada
| Función | Desde | Código | Comprobado |
|---|---|---|---|
| Geometría real: centro en el LO, traslación de FI de ±6 kHz y zoom | B2 | `ui_v2_radio.c` (snapshot) | Probado PC |
| Tocar para sintonizar (lógica nativa: paso según zoom, 5 kHz en AM, respeta el bloqueo); pulsación larga = zoom | B2, corregido en B2.2 y B2.4 | `UiV2Radio_TouchTune` | Probado PC |
| Cambio de paso tocando la etiqueta del paso junto a la frecuencia (corto = mayor, largo = menor); STEP-/STEP+ siguen igual | B2.6 | `screen_main.c`, `ui_v2_app.c` | Sin probar |
| Cascada a altura completa (56 líneas) | B2.6 | `ui_spectrum.c` | Sin probar |
| Cascada y traza del espectro que siguen al VFO al sintonizar (cada línea guarda su frecuencia central y se desplaza) | B2.5 | `screen_main.c`, `ui_v2_radio.c` | Probado PC |
| Banda del filtro de RX bien visible, también en la cascada; marcador de TX en split | B2.2 | `screen_main.c` | Probado PC |
| Frecuencia sintonizada en el centro (en x1: ancho total − 2 × traslación de FI; con 12 kHz: 24k/72k). Opción "Espectro centrado" Sí/No (No = ancho completo) | B2.2, opción en B2.4 | `ui_v2_radio.c` (recorte) | Probado PC |
| Supresión del pico central: Off / **Auto** / Calibrado, con perfil medido sin antena guardado en EEPROM (0x1900) | B2.1 | `scope_clean.c` | Probado PC |
| **Espectro de 96 kHz (experimental)**: menú "Ancho espectro", aplicado al arrancar, vuelta automática a 48 kHz si no arranca bien | B2.3 | `drivers/audio/iq96.c`, `uhsdr_hw_i2s.c` | Probado PC (filtro) |

### 1.3 Modos digitales y decodificadores
| Función | Desde | Código | Comprobado |
|---|---|---|---|
| FT8/FT4 RX/TX a pantalla completa (ft8_lib, MIT), secuenciador manual, semiautomático y automático, prefijos DXCC (cty.dat), distancia y rumbo | B1 (P5, P6) | `drivers/digimodes/ftx/` | Probado PC (590/1289 en 60 WAV) |
| FT2 (FT4 a doble velocidad de símbolo, slot de 3,75 s): RX + TX; la píldora de protocolo cicla FT8 → FT4 → FT2 (también en el menú rápido) | B2.7.8 | `drivers/digimodes/ftx/`, `ui_v2_app.c` | Probado PC (RX decodificada; TX→RX loopback) |
| **Informe de señal calibrado** en FT8/FT4/FT2 (±1 dB de −15 a +20 dB; antes comprimido y desplazado) y FT2 con el doble de resolución de tiempo | B2.8 | `ftx.c` (`estimate_snr`) | Probado PC (`eval_snr.py`) |
| **Ya trabajadas**: al abrir FT8 o JTTY se leen del log las estaciones de cada banda y modo, y se marcan (antes solo las de la sesión) | B2.8 | `ui_v2_app.c`, `ftx_qso.c` | Probado PC (la lista; la lectura del log en la radio, no) |
| **JTTY** (WSJT-X 3.2, sucesor de RTTY para concursos): RX de toda la banda de audio y TX, sin turnos ni reloj; pantalla con lista, espectro, RUN/S&P y log | B2.8 | `drivers/digimodes/jtty/` | Probado PC: 4042 mensajes y señales de WSJT-X; 100/100 a −12 dB, ~83 % a −14 dB. CPU en la radio sin medir |
| SSTV RX (VIS, 8 modos Robot/Martin/Scottie/PD) y WEFAX RX, guardando BMP en pendrive | B1 (P8) | `drivers/digimodes/sstv/`, `wefax/` | Probado PC |
| SSTV TX: APPS tile 1 con pulsación larga → pantalla propia; explorador del pendrive (BMP 320 px de ancho, 24 bits, sin comprimir, cabecera validada); 6 modos (Martin M1/M2, Scottie S1/S2, PD 90/120); envío explícito (F3 ENVIAR/PARAR), nunca auto-key; BMP en streaming fila a fila desde FatFs | B2.7.8 | `drivers/digimodes/sstv/sstv_tx*.{c,h}`, `sstv_tx_screen.c`, `sstv_tx_feed.c`, `ui_v2_app.c` | Probado PC (loopback de stream PASSED; RX bit-idéntico) |
| NAVTEX / SITOR-B, decodificador CW mejorado (CW2), PSK con AFC, vista de texto | B1 (P9) | `drivers/digimodes/navtex/`, `cw2/`, `common/` | Probado PC |
| Baliza WSPR-2 con salto de bandas, baliza CW/QRSS | B1 (P10) | `drivers/digimodes/wspr/` | Probado PC |
| Al entrar en un modo digital: USB + filtro ancho + NR y notch apagados, Banda± salta a las frecuencias estándar; al salir se restaura | B1 (P12) | `ui_v2_app.c` | Probado radio (sin antena) |
| **Lectura FT8 fina** (menú «Lectura FT8», de fábrica Normal): búsqueda 2×1 y ayuda con el indicativo propio y el contacto en curso | B2.9 | `ftx.c`, `ft8lib/` | Probado PC: corpus 758 de 1289 en Fina y 584 en Normal (590 en la 2.8: ahora acaba antes para contestar en su turno); 0 falsos en 200 turnos de ruido. **Tiempo en la radio sin medir** |
| **FT8: ayudas al operador**: país nuevo o nuevo en la banda, estaciones vigiladas, filtro de CQ nuevos, CQ dirigido, frecuencia de TX libre, responder a un CQ, Hound | B2.9 | `ftx_ops.c`, `ftx_qso.c`, `screen_ftx.c`, `ui_v2_app.c` | Probado PC |
| **WSPR RX** en 9 bandas, con salto | B2.9 | `drivers/ui/v2/listen_apps.c`, `digimodes/wspr/wspr_rx*` | Probado PC: 8 de 8 a −26 dB, 6 de 8 a −28 dB, 0 falsos |
| **Balizas NCDXF** (18 balizas en 5 bandas, dB, distancia y rumbo) | B2.9 | `listen_apps.c` | Probado PC: 18 de 18 a −12 dB, 9 de 18 a −15 dB |
| **DSC** marítimo (6 canales), con el texto de la llamada | B2.9 | `digimodes/dsc/`, `common/digitext_view.c` | Probado PC: 10 de 10 a −3 dB, 7 de 10 a −6 dB, 0 falsas en 200 s |
| **SSTV**: PD50, PD160, PD180, PD240, PD290, Scottie DX y SC2-180 (RX y TX, además Martin, Scottie, PD90 y PD120), e **indicativo tras la imagen** (FSKID) en los dos sentidos | B2.9 | `sstv_modes.c`, `fskid.c` | Probado PC: FSKID 40 de 40 hasta −6 dB |
| WEFAX: fase con pulso blanco; NAVTEX: vigila todas las fases de bit | B2.9 | `wefax.c`, `navtex/` | Probado PC |
| **FAX**: 18 emisoras con frecuencias y horario (712 mapas), ayuda para sintonizar y paso automático al mapa siguiente | B3.0 | `ui/v2/fax_app.c`, `digimodes/wefax/fax_data.h` | Probado PC |
| **NAVTEX por avisos**: cada uno con su tipo y su color, sin repetir los ya recibidos; se eligen los tipos que se ven | B3.0 | `digimodes/navtex/`, `common/digitext_view.c` | Probado PC |
| **WSPR RX, resumen por banda** (F3) | B3.0 | `listen_apps.c` | Probado PC (sin datos reales) |

### 1.4 Hora, log y herramientas
| Función | Desde | Código | Comprobado |
|---|---|---|---|
| Reloj UTC por software: asistente SYNC, corrección por DT de FT8, marcador de minuto de RWM/WWV, hora por CAT | B1 (P4) | `drivers/timesync/` | Probado PC (143/143) |
| Log de QSO en la EEPROM (~3.800 QSO, anillo en 0x2000+), exportación ADIF, copia y restauración de la configuración en pendrive USB, volcado por CAT | B1 (P7, P12) | `drivers/log/` | Probado PC |
| **Concurso**: número de serie o texto fijo, cifras cortas en CW, mensajes hechos de CW/RTTY/PSK; `#` y `#+` en las macros del keyer; ADIF con STX y SRX/SRX_STRING en los QSO de JTTY | B2.8 | `drivers/contest/`, `adif.c` | Probado PC |
| **CQ de voz**: VOZ1.WAV a VOZ3.WAV del pendrive en lugar del micro (USB, LSB, AM, FM), máximo 90 s; mantener la tecla lo repite (pausa 1–15 s, 10 min como mucho); nivel 10–200 % | B2.8 | `drivers/contest/voice_tx.c`, `voice_wav.c` | Probado PC (radio simulada, `tests/p13`) |
| **Grabar los CQ de voz en la radio**, en RX y sin PTT: medidor, ganancia de micro, escuchar y borrar | B2.8 | `drivers/contest/voice_rec.c`, `screen_voice.c`, `Codec_MicInRx` | Probado PC; el nivel real del micro, no |
| **Teclado USB, pendrive o hub con los dos**: teclas de la radio, frecuencia, editores, JTTY y texto en CW/RTTY/PSK con Enter; distribución española o US | B2.8 | `drivers/usb/host/fenix/`, `ui_v2_kbd.c` | Probado PC (bus simulado, `tests/p14`) |
| **40 memorias con nombre y escaneo** con umbral en dBm | B2.8 | `drivers/memories/` | Probado PC |
| **TEXTOS**: 6 textos hechos y 3 propios (las macros del keyer) para CW, RTTY y PSK, con `@` `!` `&` `#` | B2.9 | `contest/msgs.c`, `screen_texts.c` | Probado PC |
| **Largo del hilo** en el analizador: cuánto alargar o acortar para la frecuencia del cursor | B2.9 | `tools_screens.c` | Probado PC |
| **Entrenador de Morse**: letras (Koch), grupos, palabras, indicativos y pile-up; suena por el altavoz y bloquea la emisión mientras está abierto | B3.0 | `ui/v2/morse_app.c` | Probado PC: el sonido se descifra y se contesta, 48 de 48 |
| **Analizador y ROE sin valores inventados**: sin potencia medida o con todo reflejado ya no sale 1.0; vuelve a la frecuencia del operador; mediana de 3; ancho de banda con ROE < 2 | B3.0 | `tools_screens.c`, medida de ROE | Probado PC |
| Analizador de ROE, escáner de propagación FT8, salida y puesta de sol, alarma de batería | B1 (P10) | `drivers/digimodes/wspr/tools_screens.c` | Probado PC |
| **Elecraft T1** por el jack KEY (punta = DATA = PE1, anillo = TUNE = PE0) **con adaptador de MOSFET en TUNE** (`ADAPTADOR-T1.md`), limitación en lazo cerrado a 1 W (0,5–2 W); F4 = TUNE (portadora tras el pulso, hasta ROE estable 2 s o 10 s). Menú **Elecraft T1**: modo del jack, potencia, TUNE por transistor, seguir banda (No/Toque/Pulsado), enviar banda, bypass, respuestas, línea DATA/TUNE, último pulso, resistencias de DATA y TUNE. Comando debug `t1` | B1 (P10), B2.7.3 → B2.7.7 | `digimodes/wspr/elecraft_t1.c`, `ui_v2_radio.c`, `ui_menu*.c` | Conexión directa probada en radio: **el T1 se bloquea**. Adaptador sin probar |
| Instrumentación en *System Info*: heap, pila máxima, margen heap/pila, carga de CPU, bucle principal | B1 (P11) | `drivers/instr/` | Probado radio |
| **Modo debug por USB**: unos 70 comandos de consulta, control, captura, autodiagnóstico, TX de pruebas y emergencia; caja negra que sobrevive al reinicio (también reinicios por watchdog); programa `tools/fenix_dbg.py`. Ver [FENIX-DEBUG.md](FENIX-DEBUG.md) | B2.7 → B2.7.6 | `drivers/debug/`, `tools/fenix_dbg.py` | Probado radio (auditoría 2.7.2) |
| Menú **EA2OY Settings**: indicativo, locator, jack KEY, tema, alarma de batería, log/USB, pico central, calibrar fondo, ancho de espectro, espectro centrado (la potencia del T1 pasó al menú Elecraft T1 en la 2.7.3) | B1 → B2.7.3 | `ui_menu*.c` | Probado radio (B1) |

---

## 2. Registro de decisiones

| # | Decisión | Por qué | Alternativas descartadas |
|---|---|---|---|
| D1 | Partir de UHSDR 2.12.2 y conservar su modelo de menús y su configuración | Toda la configurabilidad y calibración del usuario sigue valiendo | Reescribir los menús desde cero |
| D2 | Eliminar FreeDV (`NO_FREEDV`) | Libera la RAM y la flash necesarias para FT8/SSTV | Mantenerlo (no cabe junto a FT8) |
| D3 | Una entrega grande (Beta 1) validada antes en el PC: simulador PNG, pruebas con WAV y 0 avisos ARM | Flashear para probar cada cambio es lento | Ciclo de "una función, flashear y probar" |
| D4 | Código nuevo en directorios nuevos; los ficheros UHSDR grandes solo se tocan de forma quirúrgica | Facilita revisar y volver atrás | Modificar `ui_driver.c` a fondo |
| D5 | La memoria de FT8/SSTV reutiliza los arrays del espectro (overlay) en vez de usar `malloc` | La RAM está casi llena (CCM al 97 %) | Montículo dinámico para los decodificadores |
| D6 | Sin RTC de hardware: reloj por software con SYNC manual y corrección por DT; hora dudosa marcada en el log | El usuario no quiere modificar el hardware | Añadir un módulo RTC |
| D7 | El log solo se escribe en RX y por páginas | El I²C de la EEPROM se comparte con el códec, y escribir bloquea el cambio TX/RX | Escribir en cualquier momento |
| D8 | Elecraft T1 con limitación a 1 W en lazo cerrado | La ganancia del PA del mcHF varía por banda | Potencia fija en abierto |
| D9 | Regla de teclas fija: F1 corto = menú rápido, F1 largo = menú técnico, F5 = SALIR en pantallas secundarias | Coherencia estilo Icom | — |
| D10 | El dibujo antiguo se apaga (`if (UiV2_IsActive()) return;`), pero los botones y encoders siguen usando el código nativo; la UI v2 solo dibuja | Comportamiento idéntico al original sin duplicar la lógica | Reimplementar las acciones en la v2 |
| D11 | Avisos emergentes generados comparando el estado anterior con el actual (snapshot) | Un único mecanismo cubre botones, encoders y CAT | Un aviso programado en cada acción |
| D12 | El tacto solo distingue toque y pulsación larga; no hay arrastre | Lo limita el modelo táctil actual del controlador | Arrastrar para sintonizar (pendiente) |
| D13 | Tocar para sintonizar reutiliza `UiAction_ChangeFrequencyByTouch` nativo, recalculando antes la geometría (`UiSpectrum_RefreshPixelParameters`) | La v2 apaga el dibujo que la calculaba; antes el salto salía 0 (fallo de la Beta 2) | Lógica propia en la v2 |
| D14 | El **pico central es normal** (fuga del LO y offset de continua del códec en un receptor de conversión directa). Se quita **solo en pantalla**, nunca en el audio | El audio está desplazado 6 kHz por la traslación de FI, así que el pico no afecta a la escucha | Restarlo en el audio o en el S-metro |
| D15 | Frecuencia centrada recortando la ventana x1 a la parte simétrica alrededor del portador; opción de menú para el ancho completo | Con la traslación de FI (6 o 12 kHz) el portador no cae en el centro; con 12 kHz el recorte cuesta mucho ancho, así que el usuario elige | Solo una de las dos vistas |
| D16 | **96 kHz** solo en el hardware (códec + I2S + DMA de 64 tramas, interrupción a 1500 Hz). Filtro halfband x2 en la entrada y en la salida; toda la cadena DSP sigue a 48 kHz | Cambiar toda la cadena supone unas 60 dependencias y filtros calculados para 48 kHz; así el coste es solo el filtro | Cadena completa a 96 kHz |
| D17 | Filtro halfband Kaiser de 59 coeficientes, polifásico, con más de 85 dB medidos en la banda eliminada y aplicado también a la TX | Una emisora a +42 kHz se plegaría a −6 kHz (justo la banda útil); en TX deja una imagen a unos 42 kHz | Filtros CMSIS genéricos (más CPU) o más cortos (menos rechazo) |
| D18 | En modo 96 kHz los zooms siguen sobre la señal de 48 kHz (x2 = 24 kHz) | Cambio mínimo y seguro para un prototipo | Correr todos los zooms un nivel (pendiente) |
| D19 | Recuperación de 96 kHz con un **marcador en la EEPROM** (0x18F0): se pone antes de arrancar y se borra tras 10 s funcionando bien. Si no se borró, el siguiente arranque vuelve a 48 kHz | BAND- al encender es la tecla del bootloader, y cualquier tecla pulsada abre la prueba de teclas | Combinación de teclas al encender |
| D20 | Los buffers de 96 kHz se reservan con `malloc` solo si se elige ese modo | A 48 kHz no se pierden los 3,5 KB de RAM | Buffers estáticos |
| D21 | `ts.samp_rate` sigue a 48 kHz incluso en el modo 96 kHz | RTTY, PSK, CW y los tonos DDS lo usan como frecuencia de la cadena DSP | — |
| D23 | Las superposiciones del espectro (etiqueta del ancho, globo de baliza o fuera de banda) no se repintan con las columnas y solo se redibujan al cambiar | La HY28 es lenta: repintar y redibujar en cada cuadro se ve como parpadeo | Doble búfer (no hay RAM) |
| D24 | 20 huecos de manejadores táctiles (antes 8) | Hay 14 pantallas con manejador; con 8 la principal se quedaba sin hueco y el toque solo pitaba (fallo de la Beta 1 a la 2.3) | Lista dinámica |
| D25 | La cascada se desplaza con la sintonía guardando la frecuencia central de cada línea (1 KB) en vez de mover los datos | No hay que tocar el búfer nativo de la cascada ni su rutina, y el desplazamiento es exacto al píxel | Dejarla fija como el UHSDR original |
| D26 | Con la UI v2 el núcleo guarda 56 líneas de cascada, independientemente de su diseño nativo oculto | La v2 dibuja 56 y el diseño nativo de 320×240 solo daba ~37 (franja vacía); el búfer ya tiene sitio para 80 | Escalar las líneas |
| D27 | Modo debug en el mismo puerto USB del CAT, de texto y con tablas de comandos y variables | Sin drivers ni cables nuevos; un comando o una variable nueva es una línea; vale para una persona o para un script | Puerto USB aparte o protocolo binario |
| D28 | Caja negra en una sección `.noinit` de la RAM (la CCM la borra el arranque) | Sobrevive a un reinicio por software o por fallo sin escribir la EEPROM; solo se copia a EEPROM tras un fallo real | Escribir siempre en EEPROM |
| D29 | Un fallo grave (HardFault) reinicia la radio. A partir del 3.º seguido arranca en modo seguro y en el 5.º se para | Antes se quedaba colgada sin dar información. La parada final evita reinicios sin fin | Reiniciar siempre |
| D30 | Sin código en pantalla para el nivel danger | Decisión del usuario: la radio está siempre en su mesa | Código de 4 cifras |
| D31 | Todo reinicio provocado por el firmware escribe antes `0x55` (BOOT_REBOOT) en `SRAM2_BASE` | Sin la marca, el bootloader espera segundos con la retención de alimentación suelta y la radio se apaga (visto en la auditoría con `!!reset`) | `NVIC_SystemReset` a secas |
| D32 | Parche local al HAL USB de ST (`PCD_WriteEmptyTxFifo`: `>=` y desactivar la interrupción al terminar) y paquetes CDC de 60 bytes como máximo | Un paquete que llenaba la FIFO de 16 palabras dejaba la CPU atrapada en la interrupción USB; las respuestas CAT nunca llegaban a ese tamaño | Agrandar la FIFO: no cabe con la de audio USB |
| D33 | Protocolo del T1 rehecho según el manual rev B: TUNE de 600 ms, DATA en reposo bajo con petición alta de 50 ms contestada desde la interrupción (tren de bits con interrupciones enmascaradas, unos 22 ms), portadora después del pulso | El código anterior usaba un pulso de 250 ms (es un "toque": modo potencia) y esperaba la petición invertida, así que nunca contestaba | Contestar desde el bucle principal: su latencia no cumple el ±15 % |
| D34 | Un reinicio por watchdog crea un registro de cuelgue en la caja negra | Si una interrupción de más prioridad que el audio deja sin CPU al detector de cuelgues (como la tormenta USB de la 2.7.1), no quedaba ningún registro | Detector en otra interrupción: no hay ninguna que se libre de una tormenta de prioridad 1 |
| D35 | El T1 se conecta con un adaptador: MOSFET N en drenador abierto en TUNE; DATA directa | La entrada TUNE del T1 está referida a su pila de 9 V: cualquier carga, aunque sea la mcHF apagada, cuenta como botón pulsado y lo bloquea | Conexión directa (el T1 se bloquea); diodo (no queda abierto del todo) |
| D36 | BAND± recorre una **lista fija** de bandas del mcHF en `UiV2_BandStep`, no `band_enabled[]` | El conjunto de bandas lo fija el hardware. *La explicación anterior (`rf_board` OVI40 y la configuración reescribiendo el array) era errónea: ver D37* | `band_enabled[]` |
| D37 | Las cabeceras del núcleo UHSDR se incluyen **antes** que cualquiera que traiga `<stdbool.h>`, y `UHSDR_ASSERT_BOOL_LAYOUT` lo comprueba al compilar | `uhsdr_types.h` define `bool` como `int` (4 bytes) y `<stdbool.h>` como 1 byte: con el orden cambiado, las estructuras compartidas se leen mal. Fue la causa del ciclo 160-80-20-CB-10-430 | Cambiar el tipo `bool` del núcleo (movería la configuración y todas las estructuras) |
| D38 | Indicativo y locator **vacíos de fábrica**; FT8/FT4/FT2, WSPR y baliza no transmiten sin indicativo (WSPR pide también locator) y abren el editor | Con EA2OY/IN83lh por defecto, quien no los cambiara salía al aire con el indicativo del autor. Lo ya guardado en 0x1880 se respeta, también si es «EA2OY»: no se puede saber si es el dueño o un valor sin cambiar | Avisar sin bloquear |
| D39 | JTTY escrito desde cero contra la especificación y contrastado con mensajes y señales de WSJT-X (`tests/p12`); comparte dueño de memoria (`OVL_FTX`) con FT8 | Las implementaciones existentes necesitan varios MB. Con el mismo dueño, los decodificadores de texto ya respetan la zona | Portar el código de WSJT-X |
| D40 | El CQ de voz se guarda como WAV en el pendrive y solo suena al pulsar; el PTT manda sobre la grabación | No hay RAM ni flash para audio, y nada debe repetir una transmisión solo | Grabar en la radio; repetición automática |
| D41 | Los QSO de concurso usan el registro de 32 B de siempre con la marca `QSOF_CONTEST`: `grid` = intercambio recibido (4 caracteres) y los dos RST = número enviado | No cambia el formato del log ni pierde lo guardado | Registro más grande |
| D42 | El anillo de audio de SSTV TX pasa a la zona compartida de 40 kB | Las funciones de la 2.8 dejaban 4,8 kB de montículo y el modo de 96 kHz reserva hasta 3,5 kB; así quedan 9,5 kB, más que en la 2.7.12 | Dejarlo estático |
| D43 | Sustituye en parte a D40. Los mensajes de voz **se graban en la radio** y **mantener la tecla los repite** | Pedido por el usuario y comparado con Icom: se tomó mantener = repetir, la pausa, el límite de 10 min y el medidor sin PTT; se añadió el PTT bloqueado al grabar y conservar el mensaje viejo hasta tener el nuevo. Repetir exige una pulsación larga, y lo para cualquier acción del operador o cualquier error | Auto Monitor en TX (el único códec lleva I/Q en TX: se escucha en RX); 8 memorias |
| D44 | Hub y teclado llevan un controlador propio (`usb_hub.c`, con sus canales de control); la librería de ST sigue atendiendo el pendrive, con su dirección prestada por el hub | La librería maneja un solo aparato. Así FatFs y la clase MSC no cambian, y no se usa memoria dinámica | Reescribir la librería; varias instancias de `USBH_HandleTypeDef` (comparten el puerto) |
| D45 | Con teclado, escribir **no transmite**: el texto sale con Enter. F1–F5 equivalen a las teclas de la radio. Esc para la TX, salvo en las pantallas que transmiten por su cuenta, que reciben su tecla SALIR | Antes, F1 del teclado ponía la radio en TX. Cada pantalla sabe cerrar su transmisión en orden | Enviar letra a letra |
| D46 | La lectura fina 2×1 usa una cascada de **4 bits** en los mismos 72 kB, y viene **apagada** | A 8 bits necesitaba 72,8 kB seguidos y no los hay. Apagada porque el tiempo en el F407 no está medido: el menú rápido lo enseña y dice «CORTA» si no acaba | Sacar memoria de otras funciones (`FT8-PLUS-DISENO.md`) |
| D47 | FT8 desatendido: 20 transmisiones como mucho. Responder a un CQ solo si se enciende, solo en AUTO; cualquier parada lo apaga y no se guarda | Igual que LINCE: nada transmite sin que el operador lo haya pedido | Dejarlo guardado |
| D48 | WSPR RX, balizas y DSC usan un modo digital nuevo **solo de recepción** (`DigitalMode_LISTEN` = 12): el PTT da silencio | Una sola toma de audio para los tres y sin RAM estática nueva | Un modo por aplicación |
| D49 | El historial de SSTV (32 kB) va al bloque de 40 kB | Las líneas de hasta 1,05 s no caben con el resto en el overlay | Dejar fuera los modos largos |
| D50 | Los textos propios son las tres macros del keyer, sin EEPROM nueva. Un texto con un dato que falta **no se envía** | No sale nada a medias al aire | Zona nueva en la EEPROM |
| D51 | En FT8/FT4/FT2, F1 corto = menú rápido, F1 largo = CQ y, si hay algo en marcha, cualquier pulsación = PARAR y corta el mensaje en el aire. El menú se abre con «More Options» elegida | Igual que en la pantalla principal (D9): el toque por costumbre no transmite, y F1 dos veces solo pasa de página | F1 corto = CQ; un menú con la última opción elegida (podía ser «Answer CQs») |
| D52 | La ROE que no se puede medir se enseña como «--», nunca como 1.0 | Hasta la 2.9 una antena suelta podía dar 1.0: peligroso para el PA | Dejar la última lectura |
| D53 | Los tres paneles son una tabla de posiciones (`k_lay`) sobre el mismo código; solo cambian las posiciones verticales, y las zonas táctiles salen de la misma tabla | Un solo sitio que mantener y los mismos botones en todos | Una pantalla aparte por panel |
| D54 | El relieve 3D se calcula fila a fila desde abajo con la memoria de la cascada, sin copia de la imagen; la aguja solo repinta los puntos que deja y ocupa | No hay RAM para un segundo búfer (D23) | Búfer de la zona |
| D55 | El entrenador de Morse pone un bloqueo propio de emisión (`TX_DISABLE_APP`), aparte del que pone el usuario | En CW, tocar el manipulador practicando habría transmitido. Con el bloqueo, en CW se oye el tono propio pero no sale RF | Avisar solo en el manual |
| D22 | Repositorio en GitHub (`EA2OY/mchf-firmware-ea2oy`, `origin`; `upstream` = df8oe/UHSDR). Los push y el flasheo los hace el usuario | Petición del usuario | — |

---

## 3. Limitaciones conocidas y pendientes

- **Sin probar en la radio, 3.0:** toda. Lo primero: ROE con carga de 50 Ω y sin forzar nada; parpadeo y fluidez de los paneles de aguja y de relieve; táctil; nivel del sonido del Morse. Flash libre ≈ 190 kB.
- **Sin probar en la radio, 2.9:** toda. Lo primero, en RX: FT8 fina con la banda llena, mirando el tiempo en el menú rápido («CORTA» = no le da tiempo). Montículo libre ≈ 8 kB.
- **Límites de la 2.9:** el aviso de país nuevo depende del log de la radio. El largo del hilo es una aproximación para dipolo de media onda o vertical de cuarto de onda. Hound no sigue solo la frecuencia de la DXpedición: hay que poner su dial.
- **Sin probar en la radio:** toda la 2.8 (en JTTY, mirar con el comando de debug `jtty` que `dropped` no crezca), la 2.7.12 (indicativo vacío y editor), toda la Beta 2.7.11 (`AUDIT-FENIX-2.7.11.md`) y todo desde la Beta 2 (geometría, tocar para sintonizar, banda del filtro, centrado, pico central, splash, 96 kHz; en la 2.7.8: SSTV TX, FT2, banda CB, G1–G4 y warn-only; en la 2.7.9/2.7.10: los 6 arreglos de la auditoría + el ciclo de bandas BAND± con lista fija). En 96 kHz hay que comprobar:
  - carga de CPU y margen heap/pila;
  - lectura de dBm sin antena (a 96 kHz sale de bins de 375 Hz);
  - si los bordes del espectro caen por la parte analógica;
  - TX en dummy load, buscando imágenes a 36–48 kHz.
- **Funciones sin equivalente en la v2:** VFO/memoria, alternar espectro/cascada, indicador de cambio de filtro.
- **Medidor de audio en TX:** comprobar si va a saltos.
- **FT8:** tasa de decodificación (590/1289) sin comparar con ft8_lib original. NAVTEX: recepción en 4209,5 kHz (dial 4207,8) sin verificar.
- **Elecraft T1:** probar el adaptador con MOSFET; comprobar si el T1 acepta los 3,3 V de DATA como nivel alto (INFO debe decir B1..B11, no B0) y si un toque de 0,3 s basta para que pida la banda ("Seguir banda").
- **Cuelgues con MODO+ y NR** vistos antes de la 2.7.2: no se reprodujeron en la auditoría (20 cambios de modo seguidos). Pudo ser el fallo USB o el de `bool` (D37), que afectaba al NR; ninguno está demostrado.
- **Ideas (Icom IC-7110), pendientes de decidir:**
  - presets de un toque;
  - audio scope;
  - captura de pantalla a BMP;
  - controles del decodificador CW;
  - grabación WAV;
  - espectro fijo y escaneo de una banda;
  - atenuación de la retroiluminación.
- **Teclado y hub USB:** sin probar con aparatos reales. Dudas: teclados de baja velocidad detrás de un hub y consumo en los 5 V (se recomienda un hub alimentado). Un solo nivel de hub, un teclado y un pendrive; solo teclados con modo *boot*. El comando de debug `feature` muestra si se ven hub, teclado y pendrive.
- **CQ de voz:** comprobar en la radio el nivel de lo grabado frente a la voz en directo. Sin nivel automático. El número de serie en fonía lo dice el operador.
- **Lote 2 del plan:** JS8Call RX (no cabe en el F407 por RAM), indicativos sobre la cascada. SSTV TX y FT2 (RX+TX) entraron en la Beta 2.7.8.

## 4. Mapa de EEPROM propio (24LC1025)
| Zona | Uso |
|---|---|
| Variables de configuración UHSDR (0–457) | 448 panel, 449 tipos de NAVTEX ocultos, 450 emisora y frecuencia de fax, 451–457 Morse (letras y velocidad, tono y pausas, cinco récords); primera libre, 458. Las EA2OY 432–447: jack KEY, potencia T1, tema, alarma de batería, pico central, 96 kHz, espectro centrado, T1 seguir banda, resistencias DATA/TUNE del T1, TUNE por transistor, distribución del teclado USB, lectura FT8, CQ dirigido, frecuencia libre, turno del CQ |
| 0x1000–0x1257 | Macros del keyer (UHSDR); también los textos 1 a 3 de TEXTOS |
| 0x1280–0x177F | 40 memorias con nombre de 32 B (`M`, CRC) |
| 0x1800–0x180F | Estimación de la hora (timesync) |
| 0x1880–0x1899 | Indicativo y locator (`EOY1`) |
| 0x18C0–0x18DF | Concurso: número, texto y opciones (`EOC1`, CRC) |
| 0x18F0 | Marcador de arranque seguro de 96 kHz |
| 0x1900–0x1B1F | Perfil del fondo del espectro (`DCP1`) |
| 0x1B20–0x1BE5 | Estaciones vigiladas en FT8 (`EOW1`, CRC) |
| 0x1BF0–0x1BF7 | Prueba de escritura de `selftest` (se restaura el contenido) |
| 0x1C00–0x1FFF | Historial de la caja negra: 8 fallos o cuelgues de 128 B |
| 0x2000–0x1FFFF | Log de QSO (anillo) |
