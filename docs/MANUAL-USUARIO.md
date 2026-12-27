# MANUAL DE USUARIO — FÉNIX (EA2OY)

> Firmware **FÉNIX** para la radio **M0NKA mcHF v0.6** (STM32F407), basado en UHSDR 2.12.2.
> Manual del operador: cómo se usa la radio y el firmware en el campo.
> Documento vivo del repositorio `EA2OY/mchf-firmware-ea2oy`. Las referencias técnicas
> (arquitectura, build, decisiones) están en [`MANUAL-Tecnico.md`](MANUAL-Tecnico.md);
> la referencia autoritativa de funciones/decisiones/limites es [`FENIX.md`](FENIX.md).

**Estado del firmware:** **Beta 3.0** (rama `ea2oy`): tres paneles (§2.5), entrenador de Morse (§31), fax con emisoras (§9.3), avisos NAVTEX (§10), y ROE corregida (§14). En FT8, F1 abre el menú y mantenida llama CQ (§8). De la **Beta 2.9**: FT8 con lectura fina y ayudas (§8.1), siete modos más de
SSTV (§9), WSPR RX, balizas y DSC (§29), TEXTOS (§30) y largo del hilo (§12). De la **Beta 2.8**: JTTY (§25), concurso y mensajes de voz grabados en la radio (§26),
memorias con escaneo (§27) y teclado USB con hub (§28). Desde la 2.7.12, indicativo y locator vienen vacíos de fábrica (§21). La revisión general anterior, de la 2.7.11, está en [`AUDIT-FENIX-2.7.11.md`](AUDIT-FENIX-2.7.11.md). Todo lo posterior a la Beta 2 se ha verificado en PC (simulador, loopback,
corpus WAV); la prueba **en radio** de esas funciones nuevas queda pendiente (`FENIX.md` §3).

---

## 0. Reglas de seguridad (leer primero)

| # | Regla | Por qué |
|---|-------|---------|
| 1 | **PROHIBIDO TRANSMITIR sin antena** (TX, TUNE, acoplador, F1–F5, CAT PTT). | Regla del usuario; daña el PA. |
| 2 | El TX en segmentos restringidos del plan de bandas (beacon, guard, fuera de banda) **avisa pero NO bloquea**: el banner rojo se mantiene y el TX queda como **responsabilidad del operador** (decisión explícita, commit `1f66ff36`). | El firmware no puede decidir por ti. |
| 3 | El nivel *danger* (TX habilitado) no tiene código en pantalla (D30): la radio está siempre en su mesa. Cuidado con el CAT: un programa puede dar PTT. | Seguridad. |
| 4 | Antes de tocar la configuración: **copia de seguridad** (`LOG/USB → COPIA CFG` → `CFGBAK.BIN` en pendrive). | Restaurar = `REST. CFG` (doble pulsación, solo en RX, reinicia). |
| 5 | Para pruebas de TX por debug: **siempre dummy load** (`tx dummyload yes`), máximo 30 s, y la TX se corta al perder el USB. | `FENIX-DEBUG.md` §4.7. |
| 6 | Con **teclado USB**, F1–F5 hacen lo mismo que las teclas de la radio, y **F4 en la pantalla principal es TUNE**. Un mensaje de voz repetido **vuelve a transmitir solo** tras cada pausa: no dejes la radio desatendida. | Esc para la transmisión (§28). |

---

## 1. Primeros pasos

### 1.1 Encendido y arranque

- **POWER** (tecla física): ciclo de retroiluminación; al apagar, la secuencia dibuja su
  propio texto. Con **PWR+BAND−** = LCD stealth (pantalla apagada, radio encendida);
  con **PWR+BAND+** = apagado sin guardar (`KEYMAP_BETA2.md`).
- El arranque nativo ejecuta **prueba de teclas** y **calibración táctil** antes de la UI v2
  (no se pueden saltar; son del bootloader/UI nativa, `GAP-ANALYSIS-UHSDR.md` fila 14).
- **Splash FÉNIX animado**: progreso, panel de problemas y aviso de firmware nuevo;
  **tocar = saltar** (`FENIX.md` §1.1, `drivers/ui/v2/splash.c`).
- Reset de configuración de fábrica: **F1+F3+F5 al encender** (combinación nativa UHSDR).

### 1.2 Primer sintonía

1. Enciende; espera el splash.
2. Gira el **mando de frecuencia** (encoder grande) para sintonizar; los dígitos grandes son
   la frecuencia del VFO con el **paso de sintonía subrayado** debajo.
3. **G1** cicla el modo de demodulación (USB→LSB→CW→AM→SAM→FM…); la píldora de modo y un
   popup lo muestran.
4. **BAND−/BAND+** cambian de banda; **BAND± mantenido** salta ±48 kHz.
5. Toca el **espectro o la cascada** para sintonizar directamente (toque = sintonía;
   pulsación larga = zoom).
6. Para **guardar** cualquier cambio de configuración: **pulsación larga sobre el reloj /
   tensión** (aparece «Saving settings …»). El F1 largo ya no guarda: es el menú técnico.

### 1.3 concepto rápido de la radio

- Receptor de **conversión directa** con traslación de FI de ±6 kHz: el audio va desplazado
  6 kHz, por eso el **pico central del espectro es normal** (fuga del LO + offset del códec)
  y el firmware lo quita **solo en pantalla**, nunca en el audio (D14).
- Pantalla táctil 320×240; **toda** la interfaz funciona con botones/encoders y además
  admite toque directo (medido en la unidad real).
- Sin RTC físico: la hora UTC la gestiona el firmware por software (§20).

---

## 2. La pantalla principal (UI v2, estilo Icom)

La UI v2 (`drivers/ui/v2/`) **solo dibuja**: botones y encoders siguen usando la lógica
nativa UHSDR (D10), y la v2 muestra el resultado comparando un *snapshot* del estado
(D11). De ahí que todo cambio —por tecla, encoder, toque o CAT— levante un aviso emergente.

### 2.1 Elementos de la pantalla

| Zona | Qué muestra |
|---|---|
| Barra de estado | Reloj UTC + tensión, y **píldoras**: MODO, FILTRO, AGC, NR, NB/ATT, APPS. |
| Cabecera VFO | Píldora A/B, **píldora de potencia siempre visible**, etiqueta de banda (en CB: `CB CHnn EU/US` que sigue al VFO). |
| Frecuencia | Dígitos grandes; subrayado del paso; color según estado del LO (blanco OK / ámbar / naranja / rojo, G4); `MEM` si el modo memoria está activo; `LOCK` atenuado si hay bloqueo. |
| Metros | Barra S + pico + texto en S-units/dBm; **Po/SWR/ALC(/AUD)** + Po numérico en W; temperatura y TCXO. |
| Espectro + cascada | Espectro con banda del filtro visible, marcador TX en split, supresión de pico central (Off/Auto/Calibrado); cascada de **56 líneas** que **sigue al VFO** al sintonizar (D25/D26). |
| Franja de texto | Decodificadores RTTY/PSK/CW escriben aquí (14 px bajo la cascada). |
| F1–F5 | Fila de softkeys (ver §3). |

### 2.2 Píldoras y toques

- **Toque en una píldora** = actúa sobre ese ajuste (modo siguiente, filtro siguiente, AGC
  siguiente, NR/NB conmuta, ATT conmuta, APPS abre el lanzador).
- **Pulsación larga en una píldora** = abre el **menú rápido 2×4** con ese ajuste preseleccionado.
- **Avisos emergentes (OSD)**: popup con barra y rango al cambiar un valor; *toasts* de dos
  líneas para mensajes nativos (`osd.c`). El S-meter, reloj, tensión y lo que cambia con
  PTT/TUNE **nunca** levantan popup.

### 2.3 Zonas táctiles (pantalla principal)

| Zona | Toque corto | Pulsación larga |
|---|---|---|
| Píldoras de estado | Actuar sobre el ajuste | Menú rápido con ese ajuste |
| Reloj / tensión | Asistente de sincronía UTC | **Guardar configuración** |
| Cabecera VFO (A/B) | Conmutar VFO A/B | Copiar A→B |
| Píldora de potencia | Nivel de potencia siguiente | Un nivel abajo |
| Dígitos MHz/kHz | **Selector de banda** (rejilla 6×4) | Ídem |
| Últimos 3 dígitos | Redondear a kHz (ignora bloqueo) | Ídem |
| Etiqueta del paso | Paso mayor | Paso menor |
| RX / TX | En TX, para lo que transmite la radio sola | Bloquea o permite la emisión |
| Banda | Selector de banda (en CB, región) | Ídem |
| Texto de RTTY/PSK/CW | Abre la vista de texto | Ídem |
| Metros | Metrómetro inferior siguiente | **Modo memoria** (píldora `MEM`) |
| Espectro / cascada | **Tocar para sintonizar** | Paso de zoom |
| Celda de encoder | Ciclar función (M1/M2/M3) | M2: NB on/off · M3: fuente de audio TX |
| F1–F5 | Ver §3 | Ver §3 |

El táctil solo distingue **toque y pulsación larga** (sin arrastre, D12).

### 2.4 Temas

**EA2OY Settings → Tema UI v2**: Oscuro, Alto contraste, Noct. Rojo (también en el menú
rápido). El tema no afecta a los ajustes que afectan a señal (S-meter attack/decay, dBm sí se aplican).

### 2.5 Paneles

**EA2OY Settings → Panel principal**, o la app **PANEL**, que pasa al siguiente:

- **Clásico:** el de siempre.
- **Aguja y 2 VFO:** medidor redondo de aguja (señal en RX; potencia, audio o ALC en TX, con la ROE debajo) y el otro VFO en
  su propio recuadro. Tocar el recuadro cambia de VFO; mantenerlo copia. Tocar el medidor cambia lo que mide en TX.
- **Relieve 3D:** el espectro como un paisaje: delante, lo de ahora; hacia el fondo, lo anterior. Se toca igual para sintonizar.

Los botones, las píldoras y las celdas son los mismos en los tres.

---

## 3. Teclas y encoders

Tabla completa de la pantalla principal (fuente: `drivers/ui/v2/KEYMAP_BETA2.md`):

| Tecla | Corto | Pulsación larga |
|---|---|---|
| **F1** | Menú rápido (2×4 contextual) | Menú técnico completo UHSDR (+ EA2OY Settings, + Elecraft T1) |
| **F2** | SPLIT | **SNAP CARRIER** (sintoniza al portador detectado en CW/AM/SAM/BPSK con tune-helper activo; toast «SNAP CARRIER») |
| **F3** | VFO A/B | Copiar A→B |
| **F4** | **TUNE** (dispara el Elecraft T1 si está activo, §15) | **TX deshabilitada** (píldora de potencia gris + «TX DISABLED») |
| **F5** | MODO+ (siguiente modo) | **Lanzador APPS 3×4** |
| **G1** | Siguiente modo de demodulación | Modo alternativo |
| **G2** | Ciclo DSP (NR pill; OFF/NR/A-NTC/NR+NTC/M-NTC/PEAK) | DSP on/off |
| **G3** | Nivel de potencia siguiente | — |
| **G4** | Siguiente filtro (píldora + popup) | `filter_path_change` (sin indicador en v2) / ráfaga de tono FM |
| **M1** | Función del ENC1 | **Modo keyer** (F-key set): con el keyer activo, F1–F5 reproducen las macros nativas (G2 arreglado) y las softkeys muestran sus etiquetas |
| **M2** | Función del ENC2 | NB on/off (`DSP_NB_ENABLE`) |
| **M3** | Función del ENC3 | Fuente de audio TX (MIC/LIN) |
| **STEP−/STEP+** | Paso abajo/arriba | Paso temporal (mantener); **ambas a la vez = bloqueo de frecuencia** |
| **BAND−/BAND+** | Banda abajo/arriba (en CB cicla también la parada CB) | ±48 kHz / zoom; ambas = toggle espectro/cascada (en v2 no se muestra: layout fijo) |
| **PWR** | Retroiluminación | Apagado (ver §1.1) |

**En pantallas secundarias, F5 es siempre SALIR** al VFO principal (D9).

### 3.1 Encoders (celdas de la barra)

Cada celda muestra la función bajo el mando; la última usada se resalta; el popup muestra
barra y rango. Con M1/M2/M3 (o toque en la celda) se cicla la función:

| Encoder | Funciones (nativas, intactas) |
|---|---|
| **ENC1** (M1) | AF (ganancia audio), baudios RTTY, tono de sidetone (STG), compresión (CMP) |
| **ENC2** (M2) | RF gain, shift RTTY, proc. señal (AGC/NB), NR, frecuencia de notch, de peak, bass, treble |
| **ENC3** (M3) | **RIT** (±Hz), velocidad CW (WPM), ganancia de entrada (MIC/LIN), velocidad PSK |

En TX los encoders conmutan solos a sus funciones de TX (STG/CW speed/input) y se restauran.

---

## 4. Sintonía, RIT, split y memorias

- **VFO A/B**: F3 corto conmuta; F3 largo copia A→B (popup «VFO A -> VFO B»).
- **Split**: F2. En split, la cascada muestra el **marcador de TX** (B2.2).
- **RIT**: ENC3 en modo RIT (celda «RIT ±Hz»). *Nota honesta:* este firmware **no tiene un
  control de IF-shift independiente**; lo más parecido es el RIT y el modo «SHIFT» del
  offset de frecuencia CW (menú técnico, `MENU_CW_OFFSET_MODE`).
- **Paso de sintonía**: STEP±; pulsación larga = paso temporal (aviso de color); tocar la
  etiqueta del paso = mayor (corto) / menor (largo); los 3 últimos dígitos tocan = redondeo
  a kHz. STEP−+STEP+ a la vez = **LOCK** (dígitos atenuados, píldora «LOCK»).
- **Touch-tune**: toca espectro/cascada para sintonizar (lógica nativa: paso según zoom,
  5 kHz en AM, respeta el bloqueo); pulsación larga = zoom (D13).
- **Selector de banda**: toca los dígitos MHz/kHz → rejilla táctil **6×4 con 17 bandas +
  la celda CB** (situada en su posición de frecuencia, tras 12m y antes de 10m) + celda de
  cierre (`band_sel.c`, `BANDSEL_MAX_ITEMS 18`).
- **Modo memoria / canales**: **pulsación larga sobre la zona de metros** conmuta el modo
  memoria nativo (F3-largo original) → píldora **`MEM`** + toast «MEMORY MODE»/«VFO MODE»
  (arreglo G1, commit `b251bcf7`). En modo memoria la radio guarda **una frecuencia por
  banda** (memoria nativa UHSDR). *Las «memorias con nombre» son backlog, no existen aún
  (`FENIX.md` §3).*
- **Banda CB**: ver §5.

---

## 5. Banda CB (27 MHz)

Añadida por pedido del usuario (commit `1f66ff36`, `drivers/ui/v2/cb_band.{c,h}`):

- **40 canales, 26.965–27.405 MHz**, con la tabla real FCC (47 CFR 95.963) y CEPT
  (ECC/DEC(11)03): huecos oficiales (26.995/27.045/27.095/27.145/27.195 **no** son canales)
  y el swap **ch23/24/25** (ch23 = 27.255, ch24 = 27.235, ch25 = 27.245). No calcules
  canales como paso fijo de 10 kHz.
- **Entrar en CB**: celda «CB» del selector de banda, o **BAND±** (la parada CB está en su
  posición de frecuencia, tras 12m). La primera vez sintoniza el **canal 19** (27.185 MHz,
  llamada). La frecuencia CB se guarda en la memoria de banda GEN; entrar en CB **no cambia
  el modo de demodulación**.
- **Display de canal**: la etiqueta de banda muestra **`CB CHnn <región>`** y **sigue al
  VFO** al sintonizar (`screen_main.c`).
- **Región EU/US**: **toque en la píldora CB** = región siguiente; **pulsación larga** =
  anterior; un toast muestra la nota regional. Hoy la diferencia EU/US es solo de
  **notas de potencia/modo** (ambos: 4 W AM/FM, 12 W PEP SSB); la tabla de canales es
  idéntica y la estructura admite más regiones (UK 27/81, Alemania 41–80) en el futuro.
- **TX en CB**: el plan de bandas tiene segmento CB permitido; el clamp de 5/50 mW queda
  exento dentro de la ventana CB. Regla general de warn-only (§0.2) aplica igual.

---

## 6. Modos de operación

### 6.1 Modos analógicos

USB, LSB, CW, AM, SAM, FM: ciclo con **G1** (larga = modo alternativo). La píldora de modo
y el popup «MODE» lo muestran. SAM con PLL, tonos FM y desactivación de modos del ciclo
son del UHSDR nativo (íntegros, D1).

### 6.2 Modos digitales

Al **entrar** en un modo digital (FT8/FT4/FT2/SSTV/WEFAX/NAVTEX/WSPR/baliza): se guarda el
estado anterior, se fuerza **USB + filtro ancho + NR/notch apagados** (SSTV: LSB en 80 y 40 m), **BAND± salta a las
frecuencias estándar** del modo, y **al salir se restaura todo** (`FENIX.md` §1.3,
`ui_v2_app.c`). Los decodificadores nativos **RTTY, PSK (BPSK31 con AFC) y CW (CW2 mejorado)**
escriben su texto en la franja bajo la cascada.

---

## 7. Lanzador APPS (dos páginas)

Se abre con **F5 largo** o la píldora **APPS**. Toca **PAG. 1/2 >** arriba a la derecha para ver la segunda página. Navegación: **ANT./SIG.** (anterior/siguiente
tile), **ABRIR** (F1), **MENU** (F4), **SALIR** (F5). Tile 1 con **pulsación larga** abre
directamente **SSTV TX**.

| Tile | App | Qué es |
|---|---|---|
| 0 | **FT8 / FT4** | Decodificador y secuenciador FT8/FT4/**FT2** (§8) |
| 1 | **SSTV RX** | Recibir SSTV (§9); larga = SSTV TX |
| 2 | **CW PSK RTTY** | Texto recibido en CW, PSK y RTTY (§10) |
| 3 | **WSPR / BALIZA** | Baliza WSPR-2 con salto de bandas y baliza CW/QRSS (§11) |
| 4 | **ANALIZ. ROE** | Barrido de ROE a 1 W + control del acoplador T1 |
| 5 | **PROPAG. FT8** | Escáner de propagación FT8 multibanda (10 bandas) |
| 6 | **SOL / BAT.** | Orto/ocaso/grayline + alarma de batería + editor de locator |
| 7 | **HORA UTC** | Asistente de sincronía del reloj (§20) |
| 8 | **LOG / USB** | Log QSO en EEPROM, export ADIF y copia/restauración CFG en USB (§19) |
| 9 | **JTTY** | Teletipo digital para concursos, RX y TX (§25) |
| 10 | **CONCURSO** | Número de serie, mensajes hechos y CQ de voz (§26) |
| 11 | **MEMORIAS** | 40 memorias con nombre y escaneo (§27) |
| 12 | **WSPR RX** | Recibe WSPR (§29.1) |
| 13 | **BALIZAS** | Balizas NCDXF: qué bandas están abiertas y hacia dónde (§29.2) |
| 14 | **DSC** | Llamadas digitales de barcos en onda corta (§29.3) |
| 15 | **TEXTOS** | Textos preparados para CW, RTTY y PSK (§30) |
| 16 | **NAVTEX** | Avisos a los barcos (§10) |
| 17 | **SSTV TX** | Enviar una imagen (§9.2) |
| 18 | **FAX** | Mapas del tiempo de 18 emisoras (§9.3) |
| 19 | **MORSE** | Entrenador, no transmite (§31) |
| 20 | **PANEL** | Cambia el aspecto de la pantalla principal (§2.5) |

---

## 8. FT8 / FT4 / FT2

**Entrar:** APPS tile 0. **Protocolo:** la píldora de protocolo (barra de estado) cicla
**FT8 → FT4 → FT2** (también en el menú rápido, opción FTX_PROTO). FT2 = FT4 a doble
velocidad de símbolo (slot de 3,75 s), con sus propias frecuencias. Si la hora no está
sincronizada, se abre antes el asistente de hora. El menú rápido vuelve a esta pantalla al cerrarlo.
Si la TX se corta a medias, aparece «TX INTERRUMPIDA».

**Pantalla** (`screen_ftx.c`): lista de decodificados (indicativo, informe, locator,
**prefijo DXCC** con `cty.dat`, **distancia y rumbo**), estado del QSO y barra AUTO.

**Softkeys:**

| Tecla | Acción |
|---|---|
| F1 **MENU** | Corta: menú rápido (§8.1). **Mantenida: llama CQ (transmite)** |
| F1 **PARAR** | Sale mientras llamas, contestas o transmites, o con «Answer CQs» encendido. Un toque para todo, también el mensaje que está saliendo |
| F2 | **RESPON.** (envía el siguiente de la cola; o responde al decodificado seleccionado) |
| F3 | **AUTO**: cicla MANUAL → SEMI → AUTO (el secuenciador responde solo) |
| F4 | Filtro de la lista: **todo → solo CQ → CQ NUEVOS** (los que aún no has trabajado) |
| F5 | **SALIR** (aborta y restaura el estado anterior) |

Con un contacto en marcha, el menú rápido se abre tocando «AUTO:…», abajo a la derecha; si pone LISTO, ese toque envía el
mensaje. La puesta en hora se abre tocando el reloj. **En la 2.9 y anteriores, F1 corta llamaba CQ.**

**Frecuencias estándar (BAND± salta entre ellas):**

- **FT8:** 1840 / 3573 / 5357 / 7074 / 10136 / **14074** / 18100 / 21074 / 24915 / 28074 kHz (defecto 14074).
- **FT4:** 3575 / 7047.5 / 10140 / **14080** / 18104 / 21140 / 24919 / 28180 kHz (defecto 14080).
- **FT2:** 1843 / 3578 / 5360 / 7052 / 10144 / **14084** / 18108 / 21144 / 24923 / 28184 kHz (tablas de radioaficionados, no
una norma). En 17 m el audio baja solo a 800 Hz para no pisar las balizas IBP.

Durante la transmisión, BAND± no hace nada.

**QSO y log:** el secuenciador tiene **dup-check** (128 entradas), comprobación de
«worked», y log **seguro** (solo escribe en RX, D7). El QSO se anota con la hora UTC del
timesync (§20).

**Expectativa honesta de decodificación:** en el corpus de referencia WSJT-X el firmware
decodifica **584/1289 (45 %)** en lectura Normal y **758/1289 (59 %)** en Fina; el ft8_lib original en 2×2
alcanza 933/1289 (72,4 %). En señales débiles recibirás **menos** decodificaciones que con
WSJT-X; no es un fallo (`RESULTADOS-FT8-OSR.md`, `FENIX.md` §3). El modo debug permite ver
los últimos decodificados (`ftx list`).

### 8.1 Ayudas de la 2.9

**Colores de la lista:** fila entera en color de aviso = estación vigilada; país en vídeo inverso = país nunca
trabajado; país en color = nuevo en esta banda; fila apagada = ya trabajada. Salen del log de la radio.

**Menú rápido (F1), dos páginas** (se abre en «More Options»: otra vez F1 pasa a la segunda):

| Opción | Qué hace |
|---|---|
| Directed CQ | A quién llamas: TODOS, DX, EU, NA, SA, AF, AS, OC, POTA, SOTA, WWFF, IOTA, QRP o TEST |
| TX Slot | Turno PAR o IMPAR para tu CQ |
| Free Frequency | **AUTO** busca un hueco libre al empezar cada contacto. **FIJA** la dejas tú (de fábrica) |
| Answer CQs | En modo AUTO, la radio contesta sola a un CQ. **Transmite sin que pulses nada**: se enciende cada vez, para a las 20 transmisiones y cualquier parada lo apaga |
| Watch Station | CAMB. añade o quita la estación elegida; − o + abre el editor para escribir un indicativo o un prefijo (EA8, 3Y). Hasta 16 |
| Hound Mode (página 2) | Para llamar a una DXpedición que trabaja como Fox. Pon tú su frecuencia de dial |
| FT8 Decoding (página 2) | **NORMAL** o **FINA**, y lo que tardó la última lectura |

**Lectura Fina:** lee estaciones más débiles, pero da más trabajo al procesador. Pruébala primero **en recepción** y con la
banda llena: si en el menú rápido aparece **CORTA** a menudo, no le da tiempo; vuelve a Normal. También está en EA2OY
Settings → «Lectura FT8». El cambio se aplica al abrir FT8.

En cualquier modo, tras **20 transmisiones seguidas sin que toques nada**, la radio deja de transmitir.

---

## 9. SSTV (RX + TX) y WEFAX

### 9.1 RX (SSTV)

**Entrar:** APPS tile 1. Detecta **VIS automáticamente**: Robot, Martin, Scottie (también DX), PD 50 a 290 y SC2-180,
15 modos. Si la otra estación manda su indicativo tras la imagen, sale en la barra como «DE …».

| Tecla | Acción |
|---|---|
| F1 | **GUARDAR** imagen BMP en pendrive USB |
| F2 | **ENVIAR** — pasa a la pantalla de enviar (no transmite todavía) |
| F3 | Forzar modo (ciclo) |
| F4 | Reiniciar decodificación |
| F5 | SALIR |

### 9.2 TX (SSTV)

**Entrar:** APPS **tile 1 con pulsación larga** → pantalla SSTV TX (entra en modo digital
SSTV en la frecuencia estándar de la banda). La pantalla **nunca tecla la radio sola**:
el envío es explícito.

| Tecla | Acción |
|---|---|
| F1 | **ARCH.** — explorador del pendrive USB (directorios + BMP de **320 px de ancho, 24 bits, sin comprimir**; se valida la cabecera) |
| F2 | **MODO** — cicla los 13 modos TX: todos menos Robot 36/72 |
| F3 | **ENVIAR** (explícito; durante la TX pasa a «PARAR») |
| F4 | **RECIBIR** — pasa a la pantalla de recepción |
| F5 | SALIR (restaura el estado previo) |

Detalles: la imagen se **streaming** fila a fila desde el pendrive (una imagen completa de
160–310 kB **no cabe** en los 192 kB de RAM del F407); el modulador emite **VIS**, así que
una estación receptora en auto-VIS elige el modo sola. El Send está gated por
`UiV2Radio_IsTxAllowed()` + plan de bandas (**warn-only**: segmento restringido avisa pero
permite). Pendiente de confirmar en radio: tasa en tiempo real y RAM (~6,5 kB .bss).

**Tu indicativo** se envía solo al acabar la imagen (FSKID, como MMSSTV), si lo tienes puesto.

**Requisitos:** pendrive USB con el BMP (320 px de ancho, 24 bits) y antena puesta.

### 9.3 FAX: mapas del tiempo

**Entrar:** APPS → FAX. Lista de 18 emisoras. Abajo sale el próximo mapa de la elegida, si se conoce su horario.

- Un toque elige la emisora; otro toque la escucha. Tocar la frecuencia pasa a otra de la misma emisora.
- **HORARIO** enseña todos sus mapas desde ahora. Necesita la hora puesta. **ZONA** salta a otra parte del mundo.
- El dial se pone solo, 1,9 kHz por debajo de la frecuencia de la emisora. Al recibir hay una ayuda para centrar la señal.
- Al acabar un mapa empieza solo con el siguiente. **GUARDAR** lo deja en el pendrive.
- Escuchando: **EMISORA** vuelve a la lista, **LPM** cambia la velocidad (casi siempre 120) y **EMPEZAR** pinta ya, si llegas con el mapa a medias.

Los horarios los cambia cada servicio cuando quiere: tómalos como una guía.

---

## 10. NAVTEX / CW / PSK (vista de texto)

**Entrar:** APPS → **CW PSK RTTY**, o APPS → **NAVTEX** (segunda página). Es la misma vista de texto. En NAVTEX,
cada aviso empieza con su tipo como título, los importantes van en color y los que ya tienes completos no se repiten. **F2 AVISOS**
elige qué tipos ver; búsqueda y rescate sale siempre:

- **NAVTEX / SITOR-B**: canal de 4209,5 kHz; **el dial marca 4207,8 kHz** (la señal se oye a 1700 Hz). *Cobertura RX sin verificar en
  radio (`FENIX.md` §3).*
- **CW2**: decodificador CW mejorado (sustituye al nativo).
- **PSK**: BPSK31 con **AFC**.

Si estás en CW, la vista inicia en modo CW; en PSK, en PSK31. F5 = SALIR.

---

## 11. WSPR / BALIZA

**Entrar:** APPS tile 3. Pantalla «WSPR / BALIZA» (`ui_v2_app.c`, `drivers/digimodes/wspr/`):

- **WSPR-2 TX** con **scheduler de salto de bandas** (9 frecuencias estándar:
  1836.6 / 3568.6 / 7038.6 / 10138.7 / 14095.6 / 18104.6 / 21094.6 / 24924.6 / 28124.6 kHz), indicativo y
  grid de EA2OY Settings, snapshot de dBm, hora UTC + estado de sync, barra de progreso TX.
  «**ESPERA PAR**» = esperando el minuto par para transmitir.
  Necesita la hora sincronizada: si no lo está, F1 abre el asistente.
- **Baliza**: modos **CW 12 WPM**, **QRSS3** (punto 3 s) y **FSKCW** (5 Hz).
- **Sin indicativo no transmite**: F1 y F2 abren el editor para ponerlo. WSPR pide también el locator, y no admite
  indicativos con «/» ni de más de 6 caracteres.
- **ENC2** = banda; **ENC3** = modo de baliza. Softkeys: WSPR / BALIZA / BANDA+ / PARAR / SALIR.
- **F1 corto** = WSPR en la banda elegida (otra pulsación la para). **F1 largo = salto por las 9 bandas:
  transmite en una banda distinta en cada turno de 2 minutos.** Úsalo solo con una antena válida en todas.
- TX en segmentos restringidos: **warn-only** (avisa, permite).

---

## 12. Herramientas (APPS 4–8)

- **ANALIZ. ROE**: barrido de ROE con 1 W de driv + control del T1 (§15).
  Al acabar el barrido, mueve el cursor a la frecuencia donde quieres el mínimo: abajo dice cuántos centímetros **alargar o
  acortar cada brazo** del dipolo (o una vertical de cuarto de onda). Es aproximado: corta menos de lo que dice y mide otra
  vez. «MAS DE» indica que el mínimo está fuera de lo barrido: abre el SPAN si no estás en la banda entera, o corrige y mide otra vez. Al cambiar el SPAN
  se borra la curva: hay que barrer de nuevo. **El barrido transmite.**
- **PROPAG. FT8**: escáner de propagación FT8 en 10 bandas (sintoniza y mide).
- **SOL / BAT.**: efemérides (orto, ocaso, grayline), alarma de batería y edición del
  locator (Maidenhead) usado por FT8/WSPR/SOL.
- **HORA UTC**: asistente de timesync (§20).
- **LOG / USB**: gestión del log y del pendrive (§19).

---

## 13. Filtros, DSP, notch, AGC, preamp/atenuador

- **Filtros**: **G4** cicla (píldora FILTRO + popup); hay **4 filtros por modo** (menú
  técnico → Filter Selection, nativo). G4-largo activa la selección de filtro por ENC3
  (sin indicador en v2, G6).
- **DSP**: **G2** cicla (NR pill; OFF/NR/A-NTC/NR+NTC/M-NTC/PEAK). **NR** y **NB** también
  conmutan desde sus píldoras/celdas.
- **NB (noise blanker)**: M2-largo conmuta `DSP_NB_ENABLE` (se ve como «NB» vs modo AGC en
  la celda ENC2).
- **Notch / peak / bass / treble**: funciones del **ENC2** (frecuencia de notch, de peak,
  graves, agudos).
- **AGC**: píldora AGC (modo) + menú técnico (STD + WDSP, hang).
- **Att/Pre — nota honesta:** la mcHF **no tiene preamplificador ni atenuador hardware**.
  La píldora «Att/Pre» de la v2 conmuta la **ganancia del códec RF** (`rf_codec_gain`
  AUTO/4) vía quick-menu/píldora (`GAP-ANALYSIS-UHSDR.md` fila 7). Con ATT activado la
  píldora se pone en aviso.
- **Menú rápido (F1 corto)**: 2×4 contextual — NR, NB, AGC, FILTER, POWER, ATT/PRE, THEME,
  TIME_SYNC, CW (WPM/decodificador/sidetone/beacon), FTX (proto/auto/paridad), SSTV
  (modo/guardar), DIGI (modo/AFC) según el modo actual (`quick_menu.c`).

---

## 14. Metros, ROE y potencia

- **S-meter**: barra + pico + texto S-units/dBm; attack/decay y calibración dBm en menú
  técnico (nativos, se aplican).
- **Metros inferiores**: Po/SWR/ALC (y AUD); **toque en los metros** = siguiente metrómetro
  (fila resaltada + popup «TX METER»).
- **Potencia**: píldora siempre visible; **G3** = nivel siguiente; popup con barra; Po
  numérico en W.
- **Si la ROE pone «--», no hay potencia suficiente para medirla.** Hasta la 2.9 podía salir **1.0 sin serlo**, por ejemplo con
  la antena suelta: si usas una versión anterior, no te fíes de un 1.0.
- **ROE/SWR**: lectura de acoplador (fw/reflex) + app ANALIZ. ROE; el menú técnico tiene
  «SWR/PWR Meter FWD/REV Swap» (ver §16 para el ATU interno).
- **Temperatura y TCXO** visibles; **alarma de batería** en EA2OY Settings (Off o
  10.5–12.5 V).

---

## 15. TUNE y afinador Elecraft T1

- **F4 = TUNE**: portadora para ajuste de antena; si el modo del jack KEY es «Elecraft
  T1», dispara el T1 a la potencia configurada (0.5–2.0 W, **lazo cerrado 1 W**, D8).
  **F4 largo = TX deshabilitada.**
- **Elecraft T1** (`drivers/digimodes/wspr/elecraft_t1.c`, docs `ADAPTADOR-T1.md`,
  `PRUEBA-T1.md`, `AUDITORIA-T1.md`):
  - Conexión por el **jack KEY** (punta = DATA = PE1, anillo = TUNE = PE0), cable TRS.
  - **Adaptador con MOSFET obligatorio en la línea TUNE**: conectado directo, **el T1 se
    bloquea** (su entrada TUNE está referida a su pila de 9 V; D35). Estado: conexión
    directa probada en radio → bloqueo; **adaptador sin probar aún** (`FENIX.md` §3).
  - Menú **Elecraft T1**: modo del jack, TUNE por transistor, potencia TUNE, seguir banda
    (No/Toque/Pulsado), enviar banda (TUNE 0.6 s + respuesta con la banda), bypass,
    respuestas, línea DATA/TUNE, último pulso, resistencias de DATA y TUNE.
  - Protocolo rev B (D33): TUNE de 600 ms, petición del T1 (alto de 50 ms) contestada
    **desde la interrupción**, portadora después del pulso.
  - **Pon el modo del jack ANTES de enchufar el cable** (en modo manipulador el T1 podría
    parecer una tecla pulsada).
- Comando debug `t1` para diagnóstico (FENIX-DEBUG.md).

---

## 16. Afinador interno (mchf.at / UT0UM) — nota

La mcHF v0.6 puede llevar el **ATU interno mchf.at (UT0UM)**. Es **hardware 100 %
autónomo**: su ATmega328 lleva firmware cifrado (AES) de lectura protegida, **nunca
liberado**, y **no existe protocolo UART radio↔ATU**. DF8OE (autor de UHSDR) lo confirma:
«UHSDR unterstützt softwareseitig keine ATUs». El ATU lee los detectores VF/VR y sintoniza
solo durante la portadora de TUNE (LED propio; bypass con su botón E3); el cable de 6 wires
va al conector P1 de la placa RF. **El firmware FÉNIX lo soporta tal cual, sin cambios: no
hay (ni hace falta) soporte de firmware, y no debe inventarse ninguno** (investigación
cerrada 2026-12-22, `cerebro.md` §3). El único ítem de menú relacionado es
«SWR/PWR Meter FWD/REV Swap» (orden de los detectores).

---

## 17. CAT y control por ordenador

- **Protocolo FT817** nativo (frecuencia, modo, PTT, split, VFO…), **audio USB**, clone
  TX/RX, PTT-vía-RTS, sandbox: todo íntegro (D1/GAP fila 10).
- **Extensiones EA2OY**: `SET_UTC` (0xA5), `LOG_DUMP` (0xD1) y **modo debug en el mismo
  puerto** (0xDB / `hello`, D27).
- **Limitación documentada**: los paquetes CDC van limitados a **≤60 bytes** (parche del
  HAL USB de ST, D32) → throughput CAT menor que el original; aceptable y documentado.
- WSJT-X y otros programas CAT funcionan con normalidad cuando **no** hay sesión de debug
  abierta (el puerto vuelve a CAT con `exit`, al cerrar el puerto o a los 10 min).

---

## 18. Modo debug por USB (nivel operador)

Para qué sirve: **ver, medir, controlar, capturar y diagnosticar** el firmware desde el PC
por el **mismo cable USB del CAT** (~70 comandos de texto + caja negra que sobrevive al
reinicio). Protocolo y tabla completa de comandos: [`FENIX-DEBUG.md`](FENIX-DEBUG.md).

**Uso seguro, resumen operativo:**

1. Abre el puerto COM del CAT con cualquier terminal (o `tools/fenix_dbg.py`) y escribe
   `hello`. Para salir: `exit`, cerrar el puerto, o 10 min de inactividad.
2. **Por defecto solo hay permisos de lectura** (`read`): `sys info`, `perf`, `mem`,
   `health`, `get <variable>`, `watch`, `snapshot`, `crash`, `selftest`, `lcd shot`.
3. `unlock control` permite cambiar frecuencia/modo/teclas y ajustes en RAM;
   `unlock danger` permite TX, escribir EEPROM, reiniciar y entrar al bootloader.
   Los permisos caducan al salir de la sesión; cada acción queda en el registro de eventos.
4. **TX por debug** (`tx tune`, `tx cw`, `tx tone`): exige `tx dummyload yes`, potencia
   limitada y tiempo máximo 30 s; se corta al perder el USB. **Nunca sin antena/carga.**
5. Los comandos `!!…` funcionan **siempre**, aunque no haya sesión y aunque el bucle
   principal esté colgado (modo emergencia: `!ping`, `!state`, `!pc`, `!trace`, `!perf`,
   `!reset`, `!safe`).
6. Primera prueba recomendada (FENIX-DEBUG.md §12): `hello` → `sys` → `selftest` → `perf`
   → `crash` → `python tools/fenix_dbg.py shot pantalla.png`.

El modo debug **no puede causar los fallos que quiere medir** (presupuesto de tiempo por
vuelta, nada pesado en interrupciones) y su coste se informa en `perf`.

---

## 19. Almacenamiento y copia de seguridad (pendrive USB)

La mcHF v0.6 almacena en un **pendrive USB por el puerto USB host (FatFs)**; **no hay
ranura SD** en este hardware/firmware.

| Operación | Dónde | Resultado |
|---|---|---|
| Exportar log QSO | LOG/USB → F1 (o EA2OY Settings → Exportar ADIF) | `LOG.ADI` en el pendrive |
| Copia de configuración | LOG/USB → F2 (o menú) | `CFGBAK.BIN` en el pendrive |
| Restaurar configuración | LOG/USB → F3 **doble pulsación** | Verifica `CFGBAK.BIN`, solo en RX, **reinicia** |
| Borrar log | LOG/USB → F4 **doble pulsación** | Borra el anillo EEPROM |
| Guardar imagen SSTV/WEFAX | Pantalla SSTV/WEFAX → F1 | `SSTV%04u.BMP` / `WEFAX%03u.BMP` |
| Fuente de imágenes SSTV TX | Pantalla SSTV TX → F1 ARCH. | BMP 320×24 bits del pendrive |
| Volcado del log por CAT | `LOG_DUMP` (0xD1) | ADIF al programa CAT |

El pendrive puede ir solo en el USB Host o en un **hub junto a un teclado** (§28).

Notas: el log **solo se escribe en RX** y por páginas (el I²C de la EEPROM se comparte con
el códec y escribir bloquea el cambio TX/RX, D7). El log vive en la EEPROM (~3.800 QSO,
anillo), no en el pendrive; el pendrive es para exportar/importar imágenes y copias CFG.

---

## 20. Log de QSO y reloj UTC

### 20.1 Reloj UTC (timesync)

Sin RTC de hardware (D6). Fuentes del reloj (`timesync.c`, `TSRC_*`):

- **Manual**: asistente **HORA UTC** (APPS tile 7, o toque en el reloj): SYNC (alinearse a
  :00/:15/:30/:45), EDITAR HORA (campos hora/min/día/mes/año; el tiempo editado espera al
  segundo :00 para-armarse), **RADIO RWM/WWV** (marcador de minuto, estación RWM/WWV/WWVH,
  timeout 120 s), OMITIR.
- **Automática**: corrección por **DT de FT8** (los decodificados FT8 llevan hora),
  **marcador de minuto de RWM/WWV**, y **hora por CAT** (`SET_UTC`).
- La estimación se guarda en EEPROM (0x1800); una hora **dudosa se marca en el log**
  (ADIF flags «incertain time»). El asistente pide confirmación cuando hace falta.

### 20.2 Log de QSO

- Anillo en EEPROM (~3.800 QSO, registros de 32 B con CRC), **escritura solo en RX** (D7).
- Se anota automáticamente desde FT8/FT4/FT2 (secuenciador con dup-check) con UTC, banda,
  modo, informes y fuente de hora.
- Los QSO de JTTY se guardan como concurso: en ADIF salen con 599, número enviado (`STX`) y recibido.
- FT8 y JTTY marcan las estaciones que ya están en el log en esa banda y modo.
- Exportación **ADIF** (`LOG.ADI`) al pendrive o volcado por CAT.

---

## 21. Menú EA2OY Settings y menú técnico

**F1 largo** abre el menú técnico completo UHSDR (mismo modelo `MenuDescriptor`, redibujado
en v2; D1 conserva todo) más dos grupos nuevos:

**EA2OY Settings:** Indicativo y Locator (**vacíos de fábrica**, ver abajo) · Modo Jack KEY
(manipulador CW o Elecraft T1) · Tema UI v2 · **Panel principal** (§2.5) · Pico central (Off/Auto/Calibrado) ·
Espectro centrado (Sí/No) · **Ancho espectro** (48/96 kHz, experimental, §22) · Calibrar
fondo (perfil del ruido propio, sin antena, en RX) · Alarma Batería · Log/USB · Exportar
ADIF · Copia Config · Restaurar Config · **Teclado USB** (distribución Espanol o US, §28).

**Poner tu indicativo (desde la 2.7.12):** en «Indicativo», gira el mando de cambiar valores para abrir el
editor. **ENC2** mueve el cursor, **ENC3** cambia el carácter, **F1** guarda y **F4** borra. El «Locator» se pone
igual (4 o 6 caracteres). Sin indicativo, FT8/FT4/FT2, WSPR y la baliza reciben pero **no transmiten**; al pulsar
CQ, RESPON., WSPR o BALIZA se abre este editor. Si vienes de una versión anterior, comprueba el valor: lo que
estuviera guardado se conserva, aunque sea EA2OY. El «firmware EA2OY» del arranque es la firma del autor y no se
transmite.

**Elecraft T1:** ver §15.

**System Info** incluye además **7 ítems de instrumentación**: heap, pila máxima, margen
heap/pila, carga de CPU y bucle principal (`drivers/instr/`).

El menú técnico conserva toda la calibración UHSDR (freq cal, IQ balance/phase por banda,
power adjust, coupling, dBm cal, TCXO, twin-peaks, keyer, CW, display…). **Guardar =
pulsación larga en el reloj/tensión** (o el atajo nativo al salir de menús según UHSDR).

---

## 22. Espectro de 96 kHz (experimental)

- **EA2OY Settings → Ancho espectro**: 48 kHz (normal) o 96 kHz. **Se aplica al arrancar**
  (guardar config o apagar con POWER). Si el equipo no arranca bien a 96 kHz, **al
  siguiente encendido vuelve solo a 48 kHz** (marcador en EEPROM 0x18F0, D19: BAND− al
  encender es la tecla del bootloader, así que no se puede usar una combinación de teclas).
- Qué es: el códec muestrea a 96 kHz y el espectro x1 muestra el doble de ancho; **toda la
  cadena DSP sigue a 48 kHz** (D16), con filtro halfband Kaiser de 59 coeficientes (>85 dB
  de rechazo, también en TX, D17). Los buffers se reservan con malloc solo si se elige
  (D20). En 96 kHz los zooms siguen sobre la señal de 48 kHz (D18).
- **Notas de campo (FENIX.md §3):** pendiente comprobar en radio carga de CPU, margen
  heap/pila, lectura de dBm sin antena (a 96 kHz sale de bins de 375 Hz), si los bordes del
  espectro caen por la parte analógica, y **TX primero en dummy load** buscando imágenes
  a 36–48 kHz.

---

## 23. Consejos prácticos de campo

1. **Antena siempre puesta antes de cualquier TX/TUNE** (regla #1). El banner de segmento
   restringido avisa, pero el TX es tu responsabilidad.
2. **Antes de cambiar nada: copia CFG** (`CFGBAK.BIN`). Después de un concurso: **exporta
   ADIF**.
3. **FT8**: espera menos decodificaciones débiles que WSJT-X (45,8 % vs 72,4 % en corpus;
   §8). El secuenciador AUTO + dup-check te evita QSO duplicados.
4. **T1**: el adaptador MOSFET es obligatorio (directo = bloqueo); pon el modo del jack
   antes de enchufar; «Seguir banda» y «Enviar banda» desde el menú Elecraft T1.
5. **96 kHz**: solo con antena/carga verificadas; TX primero en dummy load.
6. **Si la radio se comporta raro**: modo debug → `hello`, `selftest`, `crash` (la caja
   negra sobrevive a reinicios y watchdogs); `fenix_dbg.py report` reúne un zip de
   diagnóstico.
7. **Operación de noche**: tema Noct. Rojo; retroiluminación con PWR; splash se salta con
   un toque.
8. **Guardar configuración** tras cada cambio importante (toque largo en el reloj).
9. **NAVTEX 4209,5 kHz** (dial 4207,8): cobertura sin verificar en radio; trátalo como experimental.
10. **Todo lo posterior a la Beta 2.7.7** (FT2, SSTV TX, CB, G1–G4, warn-only, la 2.7.11 y la 2.7.12) está
    verificado en PC pero **pendiente de prueba en air**: sé conservador la primera vez.

---

## 24. Referencia rápida de teclas

| Quiero… | Cómo |
|---|---|
| Menú rápido / técnico | F1 corto / F1 largo |
| Split / quitar split | F2 |
| Snap al portador | F2 largo |
| VFO A/B / copiar | F3 / F3 largo |
| TUNE / TX deshabilitada | F4 / F4 largo |
| Modo siguiente / APPS | F5 / F5 largo |
| SALIR de pantalla secundaria | F5 |
| Modo memoria (MEM) | Toque largo en metros |
| Guardar configuración | Toque largo en reloj/tensión |
| Bloqueo de frecuencia | STEP−+STEP+ a la vez |
| Selector de banda | Toque en dígitos MHz/kHz |
| Banda CB + canal + región | Celda «CB» o BAND± · píldora CB (toque/larga = región) |
| Snap carrier CW | F2 largo (con tune-helper activo) |
| Macros CW | M1 largo (modo keyer) → F1–F3 |
| CQ de voz | M1 largo (modo keyer) en fonía → F1–F3 = VOZ 1–3; mantener = repetir |
| Grabar un CQ de voz | APPS → CONCURSO → Mensajes de voz (§26) |
| Texto preparado en CW/RTTY/PSK | APPS → TEXTOS (§30) |
| Teclado USB | Esc para la TX; tabla completa en §28 |
| JTTY / CONCURSO / MEMORIAS | F5 largo (APPS), última fila |
| WSPR RX / BALIZAS / DSC / TEXTOS | F5 largo (APPS), segunda página |
| NB on/off | M2 largo |
| Fuente de audio TX | M3 largo |
| Espectro: sintonizar / zoom | Toque / toque largo |
| Debug USB | `hello` en el COM del CAT (§18) |

---

*Manual generado a partir de las fuentes reales del proyecto: `FENIX.md`,
`KEYMAP_BETA2.md`, `GAP-ANALYSIS-UHSDR.md`, `FENIX-DEBUG.md`, `RESULTADOS-FT8-OSR.md`,
`ADAPTADOR-T1.md`/`PRUEBA-T1.md`/`AUDITORIA-T1.md`, el cerebro `cerebro_mchf_fenix/` y el
código de `UHSDR/mchf-eclipse/drivers/`. No se ha inventado ninguna función: lo que no
existe o no está verificado se indica como tal. Ver también [`MANUAL-Tecnico.md`](MANUAL-Tecnico.md).*

---

## 25. JTTY (APPS → JTTY)

JTTY es el modo de WSJT-X 3.2 pensado para sustituir a RTTY en concursos: ocupa 125 Hz, cada mensaje dura unos
segundos y **no hay turnos ni hace falta poner la hora**. La radio escucha a la vez de 200 a 2700 Hz.
Frecuencias de dial: 1838, 3575, 7090 y 14090 kHz (las de las pruebas de WSJT-X, pueden cambiar). BAND± salta
entre ellas; 21090 y 28090 son una propuesta nuestra.

| Tecla | RUN (llamas tú) | S&P (contestas) |
|---|---|---|
| **F1** | CQ: «CQ EA2OY CQ» | LLAMAR: tu indicativo |
| **F2** | Intercambio: «K1ABC 599 041» | «599 041» |
| **F3** | Guarda el QSO, pasa al número siguiente y envía «TU EA2OY CQ» | Solo guarda el QSO |
| **F4** | Cambia a S&P. Mantener: pide repetición («AGN?») | Vuelve a RUN |
| **F5** | SALIR. Transmitiendo: PARAR | Igual |

- **Elegir estación:** gira el mando grande o ENC2, o toca la línea. En RUN, si alguien te contesta cerca de tu
  frecuencia se elige solo. En S&P tu tono se pone en el de la estación.
- **ENC3** o tocar el espectro mueve tu tono de transmisión (marca roja).
- **Colores:** verde, CQ; ámbar, te nombran; gris, ya trabajada en esa banda; rojo, lo que envías tú. El cuadradito
  verde indica un mensaje que aún está llegando.
- **Pulsar F1, F2, F3 (en RUN) o mantener F4 transmite.** Nada se envía solo, ni sin indicativo.
- Número y texto del intercambio se cambian en CONCURSO (§26). Del intercambio recibido se guardan 4 caracteres.

---

## 26. CONCURSO y mensajes de voz (APPS → CONCURSO)

**Ajustes:** ENC2 elige la línea y ENC3 la cambia. El mando grande sigue moviendo el dial.

| Ajuste | Qué hace |
|---|---|
| Número | El que se envía ahora. F4 pasa al siguiente |
| Intercambio | Número, o un texto fijo (zona, provincia…) |
| Texto fijo | Se escribe manteniendo F4; hasta 8 letras y números |
| Cifras cortas en CW | 0 y 9 se envían como T y N |
| Mensajes de voz | Gira ENC3 en esa línea, o tócala dos veces: abre la pantalla de grabar (§26.1) |

**En CW, RTTY y PSK:** F1 = «CQ TEST …», F2 = 599 y el intercambio, F3 = «TU …» y número siguiente. F5 para.
En CW, el manipulador no puede estar en modo recto.

**En fonía (USB, LSB, AM, FM):** F1, F2 y F3 transmiten los mensajes de voz 1, 2 y 3. Hace falta un pendrive.

| Pulsación | Qué hace |
|---|---|
| Corta | Transmite el mensaje **una vez** y vuelve a recibir. Otra pulsación lo corta |
| **Mantener** | Lo **repite**: mensaje, pausa, mensaje… hasta que lo pares, **10 minutos como mucho** |

La repetición se para con cualquier tecla, un toque en la pantalla, el PTT o el manipulador, o al cambiar de modo. Mover el
dial la para solo durante la pausa: **mientras transmite, usa una tecla o la pantalla**. En FM con squelch espera a que el canal esté libre. Si aprietas el PTT durante un mensaje, entra el micrófono.

También funciona desde la pantalla principal: **mantén M1** (modo keyer) y F1–F3 son los mensajes 1–3.

### 26.1 Grabarlos en la radio (CONCURSO → Mensajes de voz)

1. Elige VOZ 1, 2 o 3 con el mando grande, ENC2 o un toque.
2. Pulsa **F1 GRABAR** y habla por el micrófono **sin apretar el PTT**. No se transmite: el PTT queda bloqueado y el
   receptor, en silencio.
3. Mira la barra. Lo bueno es que se mueva por la mitad; si avisa «SATURA», baja la *Ganancia de micro* ahí mismo con ENC3.
4. Pulsa **F1 PARAR** para guardar o **F3 ANULAR** para descartar. El mensaje anterior se conserva hasta que el nuevo está completo.
5. **F2 ESCUCHAR** lo reproduce por el altavoz. **F4 mantenida** lo borra.

| Ajuste | Valores | Qué hace |
|---|---|---|
| Repetir: pausa | 1–15 s (5) | Tiempo de escucha entre repeticiones |
| Nivel al transmitir | 10–200 % (100) | Volumen de los mensajes en antena, sin tocar el micrófono |
| Ganancia de micro | 2–99 | Es **la misma del menú**: cambia también tu voz en directo |

Cada mensaje dura entre medio segundo y **90 segundos**. Para grabar, la entrada de audio de TX tiene que ser MIC.

### 26.2 O hacerlos en el ordenador

Copia a la **raíz** del pendrive **VOZ1.WAV, VOZ2.WAV y VOZ3.WAV**: WAV PCM de 16 bits, mono o estéreo, de 8 a 48 kHz.

**Macros del keyer:** donde escribas `#` sale el intercambio, y `#+` pasa al número siguiente.

---

## 27. MEMORIAS (APPS → MEMORIAS)

40 memorias con nombre, frecuencia y modo. Se conservan al apagar y entran en la COPIA CFG.

| Tecla | Pulsar | Mantener |
|---|---|---|
| **F1 IR** | Sintoniza la memoria elegida | Incluirla o quitarla del escaneo |
| **F2 GUARDAR** | Guarda **encima** de la elegida la frecuencia y el modo actuales | — |
| **F3 NOMBRE** | Editar el nombre (12 caracteres) | Dos veces seguidas: borrar |
| **F4 SCAN** | Empezar o parar el escaneo | — |
| **F5** | SALIR | — |

- Mando grande o ENC2 mueve la lista; tocar una línea la elige, y tocarla otra vez la sintoniza.
- **Escaneo:** recorre las marcadas con SCAN por orden de frecuencia, unos 0,8 s en cada una. Se detiene cuando la señal
  pasa del **umbral** (ENC3, en dBm) y sigue tras 3 s sin señal. Cualquier tecla, el dial o el PTT lo paran.
- Si se para en todas, sube el umbral; si no se para nunca, bájalo.

---

## 28. Teclado USB y hub

En el USB Host puedes poner un **pendrive**, un **teclado** o un **hub con los dos**. Se conectan y desconectan en marcha;
la radio avisa con «TECLADO USB» y «SIN TECLADO USB». La distribución se elige en EA2OY Settings → **Teclado USB**.

- Vale un teclado normal y un hub sencillo. No funcionan un hub conectado a otro ni dos pendrives a la vez.
- **Mejor un hub con alimentación propia.** La radio no está pensada para alimentar un hub, un teclado y un pendrive.
- **Sin probar en la radio.** Si algún teclado no responde, cuéntalo en Issues con marca y modelo.

| Tecla | Qué hace |
|---|---|
| **Esc** | **Para la transmisión.** Si no la hay, borra la línea escrita o sale de la pantalla. No corta un PTT que mantenga un programa del ordenador por CAT |
| **F1–F5** | Las cinco teclas de la radio, en todas las pantallas; con **Mayús**, mantenidas. **Transmiten igual que ellas** |
| ↑ ↓ | En la pantalla principal, sintonizar. En las demás, elegir línea |
| ← → | En la principal, cambiar el paso. En las demás, cambiar el valor |
| Mayús + ↑ ↓ | El mando grande |
| Re Pág / Av Pág | Banda siguiente / anterior |
| Un número (en fonía) o **Ctrl+F** | Escribir la frecuencia: `7074`, `14074.5` (kHz) o `7.074` (MHz si es menor de 100). Enter |

**Escribir en CW, RTTY y PSK:** en la pantalla principal, lo que escribes aparece bajo la cascada tras un «>».
**No sale nada hasta pulsar Enter**; entonces se transmite la línea entera y la radio vuelve a recibir. Hasta 59 caracteres.
Necesita tu indicativo guardado y, en CW, que el manipulador no esté en modo recto.

**JTTY:** escribe el mensaje y Enter. **Indicativo, locator, memorias y texto de concurso:** se escriben directamente;
Enter guarda y Esc sale. Dejar una tecla apretada nunca repite una transmisión.

---

## 29. Escuchar: WSPR RX, BALIZAS y DSC

Las tres **solo reciben**. WSPR RX y BALIZAS necesitan la hora puesta y, si falta, abren antes el asistente.

### 29.1 WSPR RX

Escucha turnos de 2 minutos y luego lee: las estaciones aparecen unos segundos después de acabar el turno, con hora, dB,
indicativo, locator, potencia y distancia. **BANDA+** cambia entre 160 y 10 m, **SALTO** cambia de banda en cada turno,
**TX** abre la pantalla de transmitir WSPR (§11). **RESUMEN** enseña lo oído en cada banda; tocar una banda va a ella.
Dentro del resumen, **BORRAR** vacía lo oído y **LISTA** vuelve.

### 29.2 BALIZAS

18 balizas repartidas por el mundo transmiten por turnos en 14100, 18110, 21150, 24930 y 28200 kHz. La tabla enseña los dB con
que llega cada una en cada banda, y la distancia y el rumbo de la que toca ahora. **5 BANDAS** las recorre todas en unos
15 minutos; **BANDA+** se queda en una.

### 29.3 DSC

Llamadas digitales entre barcos y costeras: quién llama, a quién y para qué, también las de socorro. BAND± cambia de
canal: 2187,5, 4207,5, 6312, 8414,5, 12577 y 16804,5 kHz. El dial marca 1700 Hz menos.

---

## 30. TEXTOS (APPS → TEXTOS)

Textos preparados para CW, RTTY y PSK. Pon antes el modo y la frecuencia.

| Tecla | Qué hace |
|---|---|
| F1 ENVIAR | **Transmite** el texto elegido. En antena, lo para |
| F2 SU INDIC. | Indicativo de la otra estación |
| F3 ESCRIBIR | Escribe TEXTO 1, 2 o 3 (los otros seis no se cambian) |
| F4 NUM +1 | Siguiente número de concurso |
| F5 | Sale. En antena, para |

ENC2, ENC3 o un toque eligen el texto; tocar nunca transmite. Al escribir, estos signos se cambian por su dato:

| Signo | Se envía |
|---|---|
| `@` | Tu indicativo |
| `!` | El de la otra estación |
| `&` | Tu locator |
| `#` | El intercambio de CONCURSO; `#+` pasa además al número siguiente |

Si falta un dato, el texto no se envía y la radio dice cuál. TEXTO 1 a 3 son las macros del keyer: también salen con F1–F3
en la pantalla principal (mantén M1). En CW, el manipulador no puede estar en modo recto.

---

## 31. MORSE (APPS → MORSE)

Entrenador de Morse. Suena por el altavoz y **no transmite**: mientras está abierto, la emisión queda bloqueada.
Si la radio está en CW y tocas el manipulador, oyes tu tono, pero no sale nada por la antena.

| Juego | Qué hace |
|---|---|
| LETRAS | Desde cero, de dos en dos (método Koch). Con 18 bien de 20 entran dos letras nuevas |
| GRUPOS DE 5 | Cinco letras al azar |
| PALABRAS | Abreviaturas y palabras de radio |
| INDICATIVOS | 25 seguidos, como en un concurso |
| PILE-UP | Tres llaman a la vez durante 3 minutos. Si escribes un trozo, solo contestan los que lo llevan |

Si aciertas, sube la velocidad; si fallas, baja. Se contesta con el teclado de la pantalla, con uno USB o sin tocar: el mando
marca una letra y **F2 PONER** la escribe. **REPITE**, o tocar el recuadro, vuelve a sonar y vale la mitad de puntos. **NO SE** enseña la respuesta.

En **AJUSTES**: velocidad al empezar, pausas más largas entre letras, tono y letras que ya sabes. El volumen es el de la radio.
Los récords se guardan con la configuración: apaga la radio de la forma normal, o mantén pulsado el reloj.
