<div align="center">

<a href="https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta3.0"><img src="docs/img/banner.gif" alt="FÉNIX: segunda vida para tu mcHF. Pantallas del firmware: principal, FT8, analizador de ROE, propagación y tema nocturno" width="100%"></a>

# FÉNIX · firmware para la M0NKA mcHF

**FT8, SSTV, WSPR y una pantalla estilo Icom en tu mcHF. Sin ordenador y sin cambiar una sola pieza.**

[![Descargar la Beta 3.0](https://img.shields.io/badge/Beta%203.0-Descargar-ff5a14?style=for-the-badge&logo=github&logoColor=white)](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta3.0)
[![Manual de usuario](https://img.shields.io/badge/Manual-PDF-12b8d0?style=for-the-badge&logo=readthedocs&logoColor=white)](docs/MANUAL-USUARIO.pdf)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Invítame%20a%20un%20café-ff5e5b?style=for-the-badge&logo=kofi&logoColor=white)](https://ko-fi.com/ea2oy)

[![Descargas](https://img.shields.io/github/downloads/EA2OY/mchf-firmware-ea2oy/total?label=descargas&color=2ea44f)](https://github.com/EA2OY/mchf-firmware-ea2oy/releases)
[![Estrellas](https://img.shields.io/github/stars/EA2OY/mchf-firmware-ea2oy?label=estrellas&color=ffd35c)](https://github.com/EA2OY/mchf-firmware-ea2oy)
[![Base: UHSDR 2.12.2](https://img.shields.io/badge/base-UHSDR%202.12.2-2ea44f)](https://github.com/df8oe/UHSDR)
[![Radio: mcHF v0.6](https://img.shields.io/badge/radio-mcHF%20v0.6%20·%20STM32F407-555)](#-instalar)
[![Licencia GPL v3](https://img.shields.io/badge/licencia-GPL%20v3-blue)](LICENSE)

[Pantallas](#-así-se-ve) · [Qué añade](#-qué-añade) · [Instalar](#-instalar) · [Teclas](#%EF%B8%8F-teclas-en-un-minuto) · [Manuales](#-manuales) · [Apoyar](#-apoyo-voluntario) · [English](#-english)

</div>

> [!WARNING]
> **Es una beta.** La 3.0 ha pasado las pruebas en PC, pero **aún no se ha probado en la radio**. Empieza en recepción y **no transmitas nunca sin antena o carga artificial**.
> Si la pruebas, [cuéntame cómo te va](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose): es la mejor ayuda que puedes dar.

La **mcHF** de Chris M0NKA es una radio SDR de HF que funciona sin ordenador y que muchos nos montamos en casa. **FÉNIX** le da una segunda vida: toma [UHSDR](https://github.com/df8oe/UHSDR), le pone una interfaz nueva y mete dentro los modos digitales que antes pedían un portátil al lado. Tu menú, tu configuración y tu calibración de UHSDR se conservan.

## 📺 Así se ve

<table>
<tr>
<td width="50%" valign="top"><img src="docs/img/pantalla_principal.png" alt="Pantalla principal" width="100%"><br><b>Pantalla principal</b><br>VFO grande, S-meter, espectro con el plan de bandas y cascada que sigue al dial. Toca una señal para sintonizarla.</td>
<td width="50%" valign="top"><img src="docs/img/ft8.png" alt="FT8 / FT4 / FT2 sin ordenador" width="100%"><br><b>FT8 / FT4 / FT2 sin ordenador</b><br>Decodifica, contesta y apunta el QSO. Prefijo DXCC y distancia de cada estación.</td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/img/analizador_roe.png" alt="Analizador de ROE" width="100%"><br><b>Analizador de ROE</b><br>Barre la banda y dibuja la curva de tu antena con 1 W.</td>
<td width="50%" valign="top"><img src="docs/img/propagacion_ft8.png" alt="Escáner de propagación" width="100%"><br><b>Escáner de propagación</b><br>Recorre 10 bandas escuchando FT8 y te dice cuál está abierta.</td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/img/sol_bateria.png" alt="Sol y batería" width="100%"><br><b>Sol y batería</b><br>Orto, ocaso y línea gris en tu locator. Alarma de batería para el campo.</td>
<td width="50%" valign="top"><img src="docs/img/nocturno_rojo.png" alt="Nocturno rojo" width="100%"><br><b>Nocturno rojo</b><br>Para no deslumbrarte de noche. También hay tema oscuro y de alto contraste.</td>
</tr>
</table>

<sub>Imágenes sacadas en el PC con el mismo código de pantalla que lleva el firmware. Las estaciones y las medidas son de ejemplo.</sub>

<details>
<summary><b>Más pantallas</b></summary>

<br>

<table>
<tr>
<td width="50%" align="center"><img src="docs/img/b2_after_band_selector.png" alt="Selector de banda táctil" width="100%"><br>Selector de banda táctil</td>
<td width="50%" align="center"><img src="docs/img/menu_rapido.png" alt="Menú rápido" width="100%"><br>Menú rápido</td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/b2_after_decoder_strip.png" alt="Texto de RTTY, PSK y CW bajo la cascada" width="100%"><br>Texto de RTTY, PSK y CW bajo la cascada</td>
<td width="50%" align="center"><img src="docs/img/tx_medidores.png" alt="Potencia, ROE y ALC en transmisión" width="100%"><br>Potencia, ROE y ALC en transmisión</td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/f_main_high_contrast.png" alt="Tema de alto contraste" width="100%"><br>Tema de alto contraste</td>
<td width="50%" align="center"><img src="docs/img/d_menu_dark.png" alt="Menú técnico" width="100%"><br>Menú técnico</td>
</tr>
<tr>
<td width="50%" align="center"><img src="docs/img/voz_grabar.png" alt="Grabar un CQ de voz" width="100%"><br>Grabar un CQ de voz</td>
<td width="50%" align="center"><img src="docs/img/memorias.png" alt="Memorias con nombre y escaneo" width="100%"><br>Memorias con nombre y escaneo</td>
</tr>
</table>

</details>

## 🔥 Qué añade

| | |
| :--- | :--- |
| 🎛️ **Interfaz nueva** | Estilo Icom, táctil, con tres temas, menú rápido según el modo y lanzador de aplicaciones. |
| 💬 **FT8 · FT4 · FT2** | Recepción y transmisión en la propia radio, con secuenciador manual, semiautomático o automático. Lectura fina y avisos de países nuevos *(2.9)*. |
| 👂 **WSPR RX, balizas y DSC** *(2.9)* | Quién te llega en WSPR, qué balizas NCDXF se oyen y las llamadas de los barcos. |
| ✍️ **TEXTOS** *(2.9)* | Mensajes preparados para CW, RTTY y PSK, con los indicativos ya puestos. |
| 🎙️ **CQ de voz** *(2.8)* | Grábalo en la propia radio, como en las Icom, y repítelo con la pausa que quieras. |
| ⌨️ **Teclado USB y hub** *(2.8)* | Teclado y pendrive a la vez: escribe la frecuencia, el indicativo o el texto en CW, RTTY, PSK y JTTY. |
| 🏁 **JTTY y concursos** *(2.8)* | El nuevo teletipo digital de WSJT-X, número de serie automático y mensajes hechos. |
| 🔖 **Memorias** *(2.8)* | 40 con nombre, y escaneo que se para donde hay señal. |
| 🖼️ **SSTV y WEFAX** | Recibe imágenes y las guarda en un pendrive. En SSTV también transmite las tuyas, en 13 modos. |
| 📡 **WSPR y balizas** | WSPR-2 con salto por 9 bandas, y balizas CW, QRSS y FSKCW. |
| 📝 **NAVTEX, CW y PSK** | Texto decodificado en pantalla, con un decodificador de CW mejorado. |
| 🕐 **Hora UTC sin reloj** | Se sincroniza a mano, con FT8, con emisoras horarias (RWM, WWV) o por CAT. |
| 📒 **Log de QSO** | Unos 3.800 contactos en la memoria de la radio, exportables en ADIF. |
| 📻 **Banda CB** | 40 canales con número en pantalla, tabla EU o US. |
| 🔧 **Elecraft T1** | Control del acoplador desde la radio. Necesita un [adaptador con MOSFET](docs/ADAPTADOR-T1.md), **aún sin probar**. |
| 🐞 **Diagnóstico por USB** | Unos 70 comandos por el cable del CAT y una caja negra que sobrevive al reinicio. |

<details>
<summary><b>Ver la lista completa de funciones</b></summary>

<br>

**Interfaz (UI v2, estilo Icom, 320×240)**
- Capa gráfica nueva: fuentes DejaVu antialias, temas Oscuro, Alto contraste y Nocturno Rojo.
- Pantalla principal estilo Icom: barra de estado con píldoras, VFO grande, medidor S/Po/SWR/ALC, espectro, cascada y teclas F.
- Plan de bandas IARU R1 sobre el espectro y aviso de TX fuera de banda.
- Menú técnico completo redibujado + menú rápido contextual 2×4 + lanzador APPS (3×4 desde la 2.8, dos páginas desde la 2.9).
- Barra de encoders fiel a M1–M3 (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN).
- Potencia siempre visible, avisos emergentes estilo Icom (OSD), toasts, mensaje de filtro RX, temperatura/TCXO, selector de banda táctil.
- Subrayado del paso de sintonía, candado de bloqueo y banda en la cabecera.
- Franja de texto de los decodificadores RTTY/PSK/CW.
- Atajos: pulsación larga en el reloj = guardar configuración; F4 largo = TX deshabilitada.
- Splash de arranque FÉNIX animado: progreso, panel de problemas y aviso de firmware nuevo; tocar = saltar.
- Teclas: F1 corto = menú rápido, F1 largo = menú técnico, F2 = SPLIT, F3 = VFO A/B, F4 = TUNE, F5 corto = MODO+, F5 largo (o toque en APPS) = lanzador APPS; F5 = SALIR en pantallas secundarias.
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
- **Ayudas de FT8** (B2.9): lectura fina opcional, países nuevos, hasta 16 estaciones vigiladas, filtro de CQ nuevos, CQ dirigido, frecuencia libre, contestar a un CQ (apagado de fábrica) y Hound. Límite de 20 transmisiones desatendidas.
- **WSPR RX**, **balizas NCDXF** (18 balizas, 5 bandas) y **DSC** marino (B2.9): solo reciben.
- **TEXTOS** (B2.9): seis hechos y tres propios de hasta 60 caracteres para CW, RTTY y PSK; `@`, `!`, `&` y `#` se cambian por tu indicativo, el otro, tu locator y el número.
- **FT2** RX+TX (B2.7.8): FT4 a doble velocidad de símbolo (slot de 3,75 s); la píldora de protocolo cicla FT8 → FT4 → FT2.
- **SSTV** RX (VIS + 15 modos Robot/Martin/Scottie/PD/SC2-180) y **WEFAX** RX, con guardado BMP en pendrive.
- **SSTV TX** (B2.7.8): APPS tile 1 con pulsación larga → pantalla propia con explorador del pendrive (BMP 320 px de ancho validados), 13 modos (los 7 nuevos son de la B2.9, que además envía tu indicativo al acabar la imagen) y envío **explícito** (F3 ENVIAR; durante la TX pasa a PARAR): la radio nunca se teclea sola.
- **JTTY** (B2.8): recepción de toda la banda de audio y transmisión, con CONCURSO (número de serie, mensajes hechos).
- **CQ de voz** (B2.8): tres mensajes de hasta 90 s grabados en la radio o en el PC; pausa de 1 a 15 s y nivel de 10 a 200 %.
- **NAVTEX / SITOR-B**, decodificador **CW mejorado (CW2)**, **PSK con AFC** y vista de texto.
- Balizas **WSPR-2** (F1 largo = salto por 9 bandas; transmite en todas) y **CW/QRSS**.
- Al entrar en un modo digital: USB (SSTV: LSB en 80/40 m) + filtro ancho + NR/notch apagados, Banda± salta a las frecuencias estándar; al salir se restaura todo.

**Hora, log y herramientas**
- **Teclado USB y hub** (B2.8): teclado y pendrive a la vez, distribución española o US.
- **40 memorias con nombre** y escaneo con umbral (B2.8).
- Reloj UTC por software: asistente SYNC, corrección por DT de FT8, marcador de minuto de RWM/WWV, hora por CAT.
- Log de QSO en EEPROM (~3.800 registros), exportación ADIF, copia y restauración de configuración en pendrive USB, volcado por CAT.
- Analizador de ROE, con cuánto alargar o acortar el hilo (B2.9), escáner de propagación FT8, salida/puesta de sol, alarma de batería.
- **Elecraft T1** por el jack KEY (punta = DATA = PE1, anillo = TUNE = PE0), con limitación en lazo cerrado a 1 W (0,5–2 W). **Requiere adaptador con MOSFET en la línea TUNE** ([`docs/ADAPTADOR-T1.md`](docs/ADAPTADOR-T1.md)): conectado directamente, el T1 se bloquea (su entrada TUNE está referida a su pila de 9 V). F4 = TUNE (portadora tras el pulso, hasta ROE estable 2 s o 10 s). Menú propio **«Elecraft T1»**: modo del jack, potencia, TUNE por transistor (B2.7.7), seguir banda (No/Toque/Pulsado), enviar banda, bypass, respuestas, línea DATA/TUNE, último pulso, resistencias de DATA y TUNE. Comando debug `t1`. Protocolo según manual rev B (B2.7.3): TUNE de 600 ms y petición de banda de 50 ms contestada desde la interrupción. Prueba: [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md), diagnóstico: [`docs/AUDITORIA-T1.md`](docs/AUDITORIA-T1.md).
- Instrumentación en *System Info*: heap, pila máxima, márgenes, carga de CPU, bucle principal.
- **Modo debug por USB** (B2.7→B2.7.6): ~70 comandos de consulta, control, captura, autodiagnóstico, TX de pruebas y emergencia; caja negra que sobrevive al reinicio (**también a reinicios por watchdog**); reinicio automático tras fallo grave con protección contra bucles (modo seguro a partir del 3.º, parada en el 5.º); marca 0x55 del bootloader en cada reinicio provocado; programa PC `tools/fenix_dbg.py`. Se entra escribiendo `hello` en el puerto COM del CAT. Probado en radio (auditoría 2.7.2: sin cuelgues ni fugas). Uso y diseño: [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md).
- Menú **EA2OY Settings**: indicativo, locator, jack KEY, tema, alarma de batería, log/USB, pico central, calibrar fondo, ancho de espectro, espectro centrado (la potencia del T1 pasó al menú «Elecraft T1» en B2.7.3).

</details>

## 🆕 Lo nuevo de la 3.0

> [!CAUTION]
> **Hasta la 2.9, la ROE podía salir 1.0 sin serlo**, por ejemplo con la antena suelta. Si usas una versión anterior, no te fíes de un 1.0. En la 3.0 sale «--» cuando no se puede medir.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/img/panel_aguja.png" alt="Panel de aguja con dos VFO" width="100%"><br><b>Aguja y dos VFO</b><br>Medidor redondo y el otro VFO siempre a la vista.</td>
<td width="50%" valign="top"><img src="docs/img/panel_relieve.png" alt="Espectro en relieve 3D" width="100%"><br><b>Relieve 3D</b><br>Delante, lo de ahora; hacia el fondo, lo anterior.</td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/img/morse.png" alt="Entrenador de Morse" width="100%"><br><b>Entrenador de Morse</b><br>De la primera letra al pile-up. Suena por el altavoz y no transmite.</td>
<td width="50%" valign="top"><img src="docs/img/fax.png" alt="Fax meteorológico" width="100%"><br><b>Mapas del tiempo</b><br>18 emisoras con sus frecuencias y horarios.</td>
</tr>
</table>

- **Elige el aspecto de la pantalla principal:** clásico, aguja o relieve, en **EA2OY Settings → Panel principal** o en la app **PANEL**.
- **NAVTEX por avisos:** cada uno con su tipo, sin repetir los ya recibidos, y eliges cuáles ver.
- **Táctil repasado punto por punto:** lo que parece un botón hace algo, en todas las pantallas.
- **F1 en FT8, FT4 y FT2, como en la pantalla principal:** toque corto, **menú rápido**; mantenida, **llama CQ (transmite)**. En la 2.9 era al revés: **F1 corto llamaba CQ**. En marcha pone **PARAR** y corta al momento.

**Lo que más nos ayuda saber:** si los paneles nuevos parpadean, y qué ROE te da con una carga de 50 Ω. [Cuéntanoslo](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose).

### De la 2.9

- **FT8 que lee más.** La nueva lectura **Fina** saca 758 mensajes donde la Normal saca 584, con las mismas grabaciones en el PC. Viene **apagada**: no sabemos aún si a la radio le da tiempo. Se enciende en **EA2OY Settings → Lectura FT8**, o en el menú rápido de FT8 (**F1**, página 2), donde también ves lo que tarda.
- **Ayudas de FT8.** Colores para países nuevos, estaciones que vigilas y ya trabajadas; CQ dirigido, búsqueda de frecuencia libre y modo Hound. Contestar solo a un CQ también se puede, pero hay que encenderlo cada vez.
- **Tres aplicaciones para escuchar**, en la segunda página de APPS: **WSPR RX**, **balizas NCDXF** y **DSC** de barcos.
- **SSTV con 7 modos más.** Al acabar la imagen **se transmite tu indicativo**, si lo tienes puesto.
- **TEXTOS** para CW, RTTY y PSK: seis hechos y tres tuyos, con los indicativos y el locator ya rellenos.
- **El analizador de ROE** calcula cuánto alargar o acortar el hilo. Es una aproximación: corta siempre de menos.
- **Más seguro:** FT8, FT4 y FT2 dejan de transmitir tras 20 transmisiones seguidas sin que toques nada.

**Lo que más nos ayuda saber:** cuántos segundos tarda la lectura Fina con la banda llena, y si sale «CORTA». [Cuéntanoslo](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose).

[Manual, apartados 8.1, 9, 12, 29 y 30](docs/MANUAL-USUARIO.pdf) · [Historial de cambios](CHANGELOG.md)

### De la 2.8

- **CQ de voz grabado en la radio.** APPS → CONCURSO → Mensajes de voz: tres mensajes de hasta 90 segundos, con medidor y escucha. Pulsación corta, una vez; **mantener, se repite** hasta que toques algo.
- **Teclado USB, también en un hub con el pendrive.** El texto sale solo al pulsar Enter, y **Esc para la transmisión**. Ojo: F1–F5 son las teclas de la radio, y F4 es TUNE. Mejor un hub con alimentación propia.
- **JTTY y concurso**, sin turnos ni reloj, con número de serie automático.
- **40 memorias con nombre** y escaneo.
- **FT8, FT4 y FT2** dan informes de señal correctos y marcan las estaciones ya trabajadas.

**Aún no sabemos** si todos los teclados funcionan detrás de un hub ni cómo queda el nivel de las grabaciones: [cuéntanos cómo te va](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose).

[Manual, apartados 25 a 28](docs/MANUAL-USUARIO.pdf) · [Auditoría de la 2.8](docs/AUDIT-FENIX-2.8.md)

### De la 2.7.12

- **Pon tu indicativo.** FÉNIX ya no trae ninguno de fábrica: recibes sin él, pero FT8/FT4/FT2, WSPR y la baliza no transmiten hasta que lo pongas. Al pulsar CQ, WSPR o BALIZA se abre el editor.
- **¿Vienes de una versión anterior?** Mira qué hay en **EA2OY Settings → Indicativo**. Lo guardado se conserva, y **si pone EA2OY y no eres tú, cámbialo**.
- **El editor** comprueba el formato, y el cambio vale al momento aunque tengas FT8 abierto.

### Y de la 2.7.11

Una revisión a fondo: se ha comparado cada función documentada con lo que hace el código.

- **BAND±** recorre las bandas correctas y no cambia de frecuencia mientras transmites.
- **FT4 y FT2** transmiten siempre en su turno; antes fallaban la mitad de las veces.
- **SSTV** envía el código de modo estándar, para que otros receptores la reconozcan.
- **La baliza CW/QRSS** ya no se para tras el primer punto.
- **WSPR** puede saltar de banda con F1 largo. **Transmite en las 9 bandas**: úsalo solo con antena válida en todas.

[Informe de la revisión](docs/AUDIT-FENIX-2.7.11.md) · [Historial de cambios](CHANGELOG.md)

<details>
<summary><b>Historial de todas las betas</b></summary>

<br>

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
- **2.7.12**: indicativo y locator vacíos de fábrica; sin indicativo no se transmite en FT8/FT4/FT2, WSPR ni baliza.
- **2.8**: CQ de voz grabado en la radio, teclado USB y hub, JTTY, concurso, 40 memorias con escaneo e informe de señal de FT8 corregido.
- **2.9**: lectura fina y ayudas de FT8, WSPR RX, balizas NCDXF, DSC, 7 modos más de SSTV con indicativo, TEXTOS y largo del hilo en el analizador.
- **3.0**: ROE corregida, tres paneles, entrenador de Morse, fax con emisoras, avisos NAVTEX, táctil repasado y F1 de FT8 (corto = menú, largo = CQ).

</details>

## ⚡ Instalar

Hecho para la **mcHF v0.6** (STM32F407). En otras versiones de la radio no está probado.

1. Descarga **[`fw-mchf.bin`](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/download/fenix-beta3.0/fw-mchf.bin)** y cópialo en la raíz de un pendrive FAT32.
2. Con la radio **apagada**, pon el pendrive en el USB Host.
3. Mantén **BAND−** y pulsa **POWER**. El bootloader graba el firmware.
4. El primer arranque se queda 10 segundos en «Firmware change detected». Es normal; un toque lo salta.

**¿Quieres volver atrás?** El bootloader guarda tu firmware anterior en el pendrive como `fw-mchf.old`. En la release también hay un `.dfu`, por si prefieres grabarlo por DFU.

<sub>MD5 de <code>fw-mchf.bin</code>: <code>2e177baf4f98243e1487c14ae9052337</code></sub>

## ⌨️ Teclas en un minuto

| Tecla | Toque corto | Pulsación larga |
| :---: | :--- | :--- |
| **F1** | Menú rápido | Menú técnico completo |
| **F2** | Split | Centrar la portadora (CW) |
| **F3** | VFO A/B | Copiar A en B |
| **F4** | TUNE (**transmite**) | Desactivar la transmisión |
| **F5** | Modo siguiente | Lanzador de aplicaciones |
| **Espectro** | Sintonizar | Zoom |
| **Reloj** | Poner en hora | **Guardar la configuración** |

En las demás pantallas, **F5 siempre es SALIR** y las otras teclas cambian: en FT8, F1 corto abre el menú rápido y **F1 largo llama CQ (transmite)**.

## 📚 Manuales

| | |
| :--- | :--- |
| 📘 **Manual de usuario** | [PDF](docs/MANUAL-USUARIO.pdf) · [web](docs/MANUAL-USUARIO.md) |
| 🛠️ **Manual técnico** (compilar, grabar, memoria) | [PDF](docs/MANUAL-Tecnico.pdf) · [web](docs/MANUAL-Tecnico.md) |
| 📖 **Referencia**: funciones, decisiones y límites conocidos | [FENIX.md](docs/FENIX.md) |
| 🐞 **Diagnóstico por USB** | [FENIX-DEBUG.md](docs/FENIX-DEBUG.md) |
| 🔧 **Elecraft T1** | [Adaptador](docs/ADAPTADOR-T1.md) · [prueba](docs/PRUEBA-T1.md) · [diagnóstico](docs/AUDITORIA-T1.md) |
| 🔍 **Comparación con UHSDR** | [Análisis](docs/GAP-ANALYSIS-UHSDR.md) · [auditoría 2.7.9](docs/AUDIT-UHSDR-2.7.9.md) |

## ☕ Apoyo voluntario

FÉNIX es **libre y gratuito**, hecho en ratos libres por y para radioaficionados. Si te ha devuelto las ganas de encender la mcHF y quieres invitarme a un café, me ayudas con componentes y placas de prueba:

<div align="center">

[![Apoyar en Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/ea2oy)

**¿Sin café? Una ⭐ en el repositorio también ayuda.**

</div>

## 🙏 Créditos y licencia

A **Chris M0NKA** y **Clint KA7OEI** por la mcHF, y a **Andreas DF8OE** y la comunidad de **UHSDR** por la base de todo esto. También lleva ft8_lib (MIT), fuentes DejaVu, cty.dat de AD1C y el plan de bandas de la IARU R1.

Licencia **[GPL v3](LICENSE)**, sin garantía de ningún tipo. 73 de **EA2OY**.

---

## 🌍 English

**FÉNIX is custom firmware for the M0NKA mcHF v0.6: FT8, SSTV, WSPR and an Icom-style screen, with no computer and no hardware changes.** It builds on [UHSDR 2.12.2](https://github.com/df8oe/UHSDR) and keeps its menu, configuration and calibration.

> [!WARNING]
> **This is a beta.** 3.0 passes its tests on a PC but **has not been tested on the radio yet**. Start in receive, and **never transmit without an antenna or dummy load**. [Reports are very welcome](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose).

**[⬇️ Download Beta 3.0](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/tag/fenix-beta3.0)** · [Changelog](CHANGELOG.md) · [☕ Ko-fi](https://ko-fi.com/ea2oy)

<table>
<tr>
<td width="50%" valign="top"><img src="docs/img/tx_medidores.png" alt="Transmitting" width="100%"><br><b>Transmitting</b><br>Power, SWR and ALC at a glance.</td>
<td width="50%" valign="top"><img src="docs/img/menu_rapido.png" alt="Quick menu" width="100%"><br><b>Quick menu</b><br>The eight settings that matter in the current mode, one key away.</td>
</tr>
</table>

<sub>Rendered on a PC with the firmware's own screen code, using sample data. Key labels are in Spanish.</sub>

| | |
| :--- | :--- |
| 🎛️ **New interface** | Icom style, touch, three themes, per-mode quick menu and app launcher. |
| 💬 **FT8 · FT4 · FT2** | Receive and transmit on the radio itself, with manual, semi-automatic or automatic sequencing. Fine decoding and new-country alerts *(2.9)*. |
| 👂 **WSPR RX, beacons and DSC** *(2.9)* | Who you hear on WSPR, which NCDXF beacons get through, and ship calls. |
| ✍️ **Prepared texts** *(2.9)* | CW, RTTY and PSK messages with both callsigns filled in. |
| 🖼️ **SSTV and WEFAX** | Receives pictures and saves them to a USB stick. SSTV also transmits yours, in 13 modes. |
| 📡 **WSPR and beacons** | WSPR-2 with 9-band hopping, plus CW, QRSS and FSKCW beacons. |
| 📝 **NAVTEX, CW and PSK** | Decoded text on screen, with an improved CW decoder. |
| 🕐 **UTC clock and log** | Synced by hand, FT8, time stations or CAT. About 3,800 QSOs on board, ADIF export. |
| 🧭 **Field tools** | SWR analyser, FT8 propagation scanner, grey line, battery alarm, CB channels. |
| 🔧 **Elecraft T1** | Tuner control from the radio. Needs a [MOSFET adapter](docs/ADAPTADOR-T1.md), **not tested yet**. |
| 🎙️ **Voice keyer** *(2.8)* | Record your CQ on the radio itself and repeat it with the pause you choose. |
| ⌨️ **USB keyboard and hub** *(2.8)* | Keyboard and stick together: type the frequency, your callsign, or CW, RTTY, PSK and JTTY text. |
| 🏁 **JTTY and contesting** *(2.8)* | WSJT-X's new digital teletype, automatic serial numbers and ready-made messages. |
| 🔖 **Memories** *(2.8)* | 40 named channels, with a scan that stops on signals. |
| 🐞 **USB diagnostics** | About 70 commands over the CAT cable and a black box that survives reboots. |

**Install**

1. Copy **[`fw-mchf.bin`](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/download/fenix-beta3.0/fw-mchf.bin)** to the root of a FAT32 USB stick.
2. With the radio **off**, plug the stick into the USB Host port.
3. Hold **BAND−** and press **POWER**.
4. The first boot waits 10 seconds on "Firmware change detected". That is normal; tap to skip.

**USB keyboard:** text goes out only when you press Enter, and **Esc stops transmitting**. F1–F5 act as the radio's own keys, and F4 is TUNE. A powered hub is safer.

**SWR warning:** up to 2.9 the radio **could show SWR 1.0 when it was not**, for example with the antenna disconnected. Do not trust a 1.0 on earlier versions. 3.0 shows "--" when it cannot be measured.

**New in 3.0:** three main-screen panels (classic, needle meter with both VFOs, 3D relief), a Morse trainer that never transmits, 18 weather fax stations with schedules, NAVTEX warnings titled by kind with repeats skipped, and touch checked on every screen. In FT8, FT4 and FT2 a short **F1** press opens the quick menu and **holding F1 calls CQ (transmits)**. While calling, in a contact or on the air it reads PARAR (stop), and one press also cuts the message being sent. In 2.9 and earlier a short press called CQ.

**New in 2.9:** FT8 *fine decoding* reads 758 messages where normal reads 584 on the same PC test recordings. It is **off by default** because its speed on the radio is still unknown: turn it on in **EA2OY Settings → Lectura FT8**, or in the FT8 quick menu (**F1**, page 2), which also shows the time it takes. SSTV now **transmits your callsign** after each picture, if set. FT8, FT4 and FT2 stop after 20 unattended transmissions.

**Set your callsign:** hold **F1** → **EA2OY Settings** → **Indicativo**. FT8/FT4/FT2, WSPR and the beacon will not transmit without it. If you are updating, check it: a saved **EA2OY** is kept, so change it unless that is you.

To go back, use the `fw-mchf.old` that the bootloader leaves on the stick.

<details>
<summary><b>Full feature list</b></summary>

<br>

**Interface (UI v2, Icom style, 320×240)**
- New graphics layer: antialiased DejaVu fonts, Dark, High-contrast and Red-Night themes.
- Icom-style main screen: status bar with pills, large VFO, S/Po/SWR/ALC meter, spectrum, waterfall and F-keys.
- IARU R1 band plan over the spectrum and out-of-band TX warning.
- Full technical menu redrawn + contextual 2×4 quick menu + APPS launcher (3×4 since 2.8, two pages since 2.9).
- Encoder bar faithful to M1–M3 (AF/STG/CMP, RF/NB/NR/NOT/PEAK/BAS/TRE/SHF, RIT/WPM/PSK/MIC/LIN).
- Always-visible power, Icom-style OSD pop-up warnings, toasts, RX filter message, temperature/TCXO, touch band selector.
- Tuning-step underline, lock indicator and band in the header.
- RTTY/PSK/CW decoder text strip.
- Shortcuts: long press on the clock = save configuration; F4 long = TX disabled.
- Animated FÉNIX boot splash: progress, problems panel and new-firmware notice; tap = skip.
- Keys: F1 short = quick menu, F1 long = technical menu, F2 = SPLIT, F3 = VFO A/B, F4 = TUNE, F5 short = MODO+, F5 long (or APPS tap) = APPS launcher; F5 = EXIT on secondary screens.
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
- **FT8 aids** (B2.9): optional fine decoding, new countries, up to 16 watched stations, new-CQ filter, directed CQ, free TX frequency, CQ answering (off by default) and Hound. At most 20 unattended transmissions.
- **WSPR receive**, **NCDXF beacons** (18 beacons, 5 bands) and marine **DSC** (B2.9): receive only.
- **TEXTOS** (B2.9): six ready-made and three own texts up to 60 characters for CW, RTTY and PSK; `@`, `!`, `&` and `#` become your callsign, theirs, your locator and the number.
- **FT2** RX+TX (B2.7.8): FT4 at double symbol rate (3.75 s slot); the protocol pill cycles FT8 → FT4 → FT2.
- **SSTV** RX (VIS + 15 Robot/Martin/Scottie/PD/SC2-180 modes) and **WEFAX** RX, saving BMP to USB stick.
- **SSTV TX** (B2.7.8): APPS tile 1 long press → own screen with USB stick explorer (320 px-wide BMPs validated), 13 modes (7 of them new in B2.9, which also sends your callsign after the picture) and **explicit** send (F3 SEND; becomes PARAR during TX): the radio is never keyed automatically.
- **JTTY** (B2.8): full-passband receive and transmit, with contest serials and ready-made messages.
- **Voice keyer** (B2.8): three messages up to 90 s recorded on the radio or a PC; 1–15 s pause, 10–200 % level.
- **NAVTEX / SITOR-B**, improved **CW decoder (CW2)**, **PSK with AFC** and text view.
- **WSPR-2** beacons (F1 long = hop over 9 bands; it transmits on all of them) and **CW/QRSS** beacons.
- Entering a digital mode: USB (SSTV: LSB on 80/40 m) + wide filter + NR/notch off, Band± jumps to standard frequencies; everything is restored on exit.

**Clock, log and tools**
- **USB keyboard and hub** (B2.8): keyboard and stick together, Spanish or US layout.
- **40 named memories** with threshold scan (B2.8).
- Software UTC clock: SYNC assistant, FT8 DT correction, RWM/WWV minute mark, CAT time.
- QSO log in EEPROM (~3,800 records), ADIF export, configuration backup/restore to USB stick, CAT dump.
- SWR analyser, with how much to lengthen or shorten the wire (B2.9), FT8 propagation scanner, sunrise/sunset, battery alarm.
- **Elecraft T1** via the KEY jack (tip = DATA = PE1, ring = TUNE = PE0), closed-loop limited to 1 W (0.5–2 W). **Requires a MOSFET adapter on the TUNE line** ([`docs/ADAPTADOR-T1.md`](docs/ADAPTADOR-T1.md)): connected directly, the T1 locks up (its TUNE input is referenced to its internal 9 V battery). F4 = TUNE (carrier after the pulse, until ROE stable for 2 s or 10 s). Own **«Elecraft T1»** menu: jack mode, power, TUNE by transistor (B2.7.7), follow band (No/Touch/Pressed), send band, bypass, responses, DATA/TUNE line, last pulse, DATA and TUNE resistors. Debug command `t1`. Protocol per manual rev B (B2.7.3): 600 ms TUNE and 50 ms band request answered from the interrupt. Test: [`docs/PRUEBA-T1.md`](docs/PRUEBA-T1.md), diagnostics: [`docs/AUDITORIA-T1.md`](docs/AUDITORIA-T1.md). *(Spanish)*
- Instrumentation in *System Info*: heap, max stack, margins, CPU load, main loop.
- **USB debug mode** (B2.7→B2.7.6): ~70 commands for query, control, capture, self-diagnosis, test TX and emergency; black box surviving reboots (**including watchdog restarts**); automatic restart after a serious fault with loop protection (safe mode from the 3rd, stop at the 5th); 0x55 bootloader mark on every firmware-initiated restart; PC program `tools/fenix_dbg.py`. Enter by typing `hello` on the CAT COM port. Radio-tested (2.7.2 audit: no hangs, no leaks). Usage and design: [`docs/FENIX-DEBUG.md`](docs/FENIX-DEBUG.md).
- **EA2OY Settings** menu: callsign, locator, KEY jack, theme, battery alarm, log/USB, centre spike, background calibration, spectrum width, centred spectrum (T1 power moved to the «Elecraft T1» menu in B2.7.3).

</details>

<details>
<summary><b>Beta history</b></summary>

<br>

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
- **2.7.12**: callsign and locator are empty by default; no FT8/FT4/FT2, WSPR or beacon TX until the callsign is set.
- **2.8**: voice keyer recorded on the radio, USB keyboard and hub, JTTY, contest messages, 40 named memories with scan, corrected FT8 signal reports.
- **2.9**: FT8 fine decoding and aids, WSPR receive, NCDXF beacons, DSC, 7 more SSTV modes with callsign, prepared texts and wire length in the SWR analyser.
- **3.0**: SWR fix, three panels, Morse trainer, weather fax stations, NAVTEX warnings, touch review, and F1 in FT8 (short = menu, long = CQ).

</details>

**Manuals** are in Spanish: [user](docs/MANUAL-USUARIO.pdf) · [technical](docs/MANUAL-Tecnico.pdf) · [reference](docs/FENIX.md) · [USB debug](docs/FENIX-DEBUG.md)

**Credits:** Chris M0NKA and Clint KA7OEI (mcHF), Andreas DF8OE and the UHSDR community, ft8_lib (MIT), DejaVu fonts, cty.dat (AD1C), IARU R1 band plan. **[GPL v3](LICENSE)**, no warranty. 73 de EA2OY.
