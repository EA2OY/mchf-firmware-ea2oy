# FÉNIX — Modo debug por USB

Estado: **implementado en Beta 2.7** (fases F1–F6) y **probado en la radio** con la 2.7.2 (auditoría completa, `RESULTADOS-AUDITORIA-FENIX-2.7.2.md`). La sección 12 resume lo que hay de verdad y en qué se aparta del diseño. Documento vivo: cualquier comando nuevo se añade aquí y en la tabla del firmware.

Objetivo: conectar la mcHF al PC por el mismo cable USB del CAT y poder **ver, medir, controlar, capturar y diagnosticar** todo el firmware. Debe servir tanto a una persona con un terminal como a un script (o a Claude) que la interroga sola.

La idea central para no tener que "recrearlo" ni parchearlo: **el núcleo es genérico y todo lo demás son tablas**.
- Un comando nuevo es una línea en la tabla de comandos.
- Una variable nueva es una línea en la tabla de variables.
- Una fuente de captura nueva es una línea en la tabla de capturas.

El protocolo y el programa del PC no cambian al añadir cosas.

---

## 1. Principios de diseño

| # | Principio | Por qué |
|---|---|---|
| P1 | **Mismo puerto USB que el CAT** (CDC, el COM virtual que ya existe). Se entra con un código CAT extendido y se sale con `exit` o al cerrar el puerto | Sin drivers nuevos, sin cables nuevos; WSJT-X y demás siguen funcionando cuando no hay sesión de debug |
| P2 | **Protocolo de texto por líneas**, legible a mano y fácil de procesar | Se puede usar con PuTTY y también con un script |
| P3 | **Respuestas estructuradas**: cada respuesta acaba en `OK` o `ERR <código> <texto>`; todas las líneas son `clave=valor`, fáciles de leer a mano y de procesar | Un script nunca tiene que "adivinar" dónde acaba una respuesta |
| P4 | **Versionado y capacidades**: `hello` devuelve la versión del protocolo y la lista de comandos y variables que existen | El programa del PC se adapta solo; firmware viejo y nuevo conviven |
| P5 | **Registros (tablas) para comandos, variables, capturas, eventos y pruebas** | Añadir = una línea. Es lo que evita "recrearlo" |
| P6 | **Niveles de permiso**: lectura (por defecto), control, peligroso | Leer nunca puede romper nada; transmitir o escribir la EEPROM exige desbloqueo explícito |
| P7 | **Coste de CPU casi nulo**: se atiende en el bucle principal con un presupuesto de tiempo por vuelta, y nada pesado en interrupciones | El modo debug no puede causar los fallos que quiere medir |
| P8 | **Funciona aunque el bucle principal esté colgado** (modo emergencia, §11) | Justo cuando más falta hace |
| P9 | **Memoria acotada**: unos 3 KB de RAM fija; las capturas grandes reutilizan búferes existentes | La RAM va justa (CCM casi llena) |
| P10 | **Seguridad de TX**: cualquier TX por debug tiene límite de potencia y tiempo, y se corta al perder el USB | Un script con un fallo no puede dejar la radio transmitiendo |

---

## 2. Transporte y sesión

- **Entrada**:
  - código CAT extendido nuevo (como los ya existentes `UHSDR_ID 0x42`, `LOG_DUMP 0xD1`, `SET_UTC 0xA5`), por ejemplo `0xDB` con la firma `F N X` en los bytes de parámetros;
  - o la opción de menú **"Puerto USB: CAT / Debug / Auto"**.

  En *Auto*, si la primera línea recibida es texto (`hello`), entra solo en debug.
- **Salida**: `exit`, cerrar el puerto (DTR) o 10 min sin actividad (configurable). Al salir se restaura el estado CAT.
- **Formato de línea**:
  - entrada: `[#id] comando arg1 arg2 ...\n`; el `#id` es opcional y se devuelve en la respuesta, para cuando se envían varias seguidas;
  - salida: líneas de datos, y al final `OK [#id]` o `ERR [#id] <código> <mensaje>`;
  - mensajes asíncronos (eventos, telemetría): empiezan por `!` y nunca se mezclan dentro de una respuesta.
- **Datos binarios** (capturas, capturas de pantalla, EEPROM):
  - bloques `=<n> <base64>` con CRC16 por bloque y `=end <bytes> <crc32>`;
  - con reanudación: `cap get <id> from <offset>`.
- **Control de flujo**:
  - la radio nunca bloquea esperando al PC; si el PC no lee, la salida se descarta y se cuenta (`stat usb`);
  - el streaming tiene un tope de ancho de banda.
- **Eco y edición** (para uso a mano): eco opcional (`echo on`), retroceso e historial de la última línea.
- **Ayuda integrada**: `help` y `help <comando>`, generados desde la tabla, con sintaxis y nivel de permiso.

---

## 3. Permisos

| Nivel | Qué permite | Cómo se activa |
|---|---|---|
| `read` | Leer todo: estado, métricas, configuración, registros, capturas | Por defecto |
| `control` | Cambiar frecuencia, modo, filtros, pulsar teclas, tocar la pantalla, ajustar la configuración en RAM | `unlock control` |
| `danger` | TX, guardar o escribir EEPROM, reiniciar, entrar al bootloader, escribir registros del códec | `unlock danger` (sin código en pantalla, decisión del usuario) |

- Los permisos caducan al salir de la sesión.
- Cada acción de `control`/`danger` se apunta en el registro de eventos (`!audit ...`).

---

## 4. Catálogo de funciones

Convención: `cmd` es el nombre del comando; entre paréntesis, el nivel de permiso si no es `read`.

### 4.1 Identidad y sistema
- `hello`: protocolo, versión FÉNIX, beta, hash git, fecha de compilación, capacidades.
- `sys info`:
  - placa (versión mcHF detectada) y chip (ID único y revisión de la STM32);
  - relojes (SYSCLK, PLL, PLLI2S);
  - pantalla (tipo, SPI o paralelo, ID), táctil (tipo y calibración) y EEPROM (tipo y tamaño);
  - oscilador (Si570 o Si5351: tipo, frecuencia de arranque, rango), códec y revisión de la placa RF;
  - tamaño de flash y versión del bootloader.
- `sys uptime`, `sys boots`: contador de arranques, guardado en EEPROM.
- `sys reset-cause`: motivo del último reinicio (alimentación, pin, watchdog, software, bajo voltaje) leído de RCC_CSR, más el registro de cuelgue si lo hay (§4.3).
- `sys clocks`, `sys option-bytes`.

### 4.2 Rendimiento y salud
- `perf`:
  - carga de la interrupción de audio y de PendSV (NR y FreeDV) en ‰;
  - vueltas por segundo del bucle principal, vuelta más larga y pico histórico.

  Ya existe en `drivers/instr`; aquí solo se expone.
- `perf marks`: tiempos por bloque marcados (`Instr_Mark*`):
  - dibujo del espectro, cascada y pantalla completa;
  - FFT del espectro, NR, decodificadores, escrituras de EEPROM.

  Añadir una marca es una línea.
- `perf audio`:
  - bloques procesados;
  - interrupciones de audio perdidas o solapadas (contador nuevo: si llega un bloque antes de acabar el anterior);
  - huecos de los búferes de NR y FreeDV (entrada llena o salida vacía), errores de I2S y DMA;
  - estado del modo 96k (activo, marca de arranque, coste por bloque del filtro de media banda).
- `perf profile <s>`: **perfilador estadístico**.
  - Durante *s* segundos, la interrupción de audio anota la dirección (PC) que interrumpió (1500 muestras/s, coste casi nulo).
  - Devuelve un histograma de direcciones; el programa del PC lo convierte en nombres de función con el `.elf`.
  - Dice exactamente dónde se va la CPU (o dónde está atascado el bucle).
- `mem`:
  - heap usado/libre, margen mínimo entre heap y pila, pila máxima usada;
  - uso de CCM y de RAM;
  - bloques `malloc` vivos (96k, etc.).
- `health`: temperatura, tensión de alimentación, desbordes del ADC (clip), estado del PA, SWR.
- `stat usb`: bytes, líneas, descartes, errores.

### 4.3 Caja negra: cuelgues y fallos
- **Registro de eventos en RAM no inicializada** (sobrevive a un reinicio):
  - anillo de unos 1–2 KB con marca de tiempo, módulo, código y 2 parámetros;
  - eventos: cambio de modo, banda o filtro; TX on/off; NR on/off; menú; 96k on/off/fallback; errores; avisos; acciones por debug.
- `trace`, `trace clear` y `trace stream on|off`, para ver los eventos en directo.
- **HardFault**:
  - el manejador guarda en RAM no inicializada los registros (r0–r3, r12, LR, PC, xPSR), CFSR, HFSR, MMFAR, BFAR y 64 bytes de pila;
  - después reinicia.
  - En el siguiente arranque se copia a la EEPROM y se avisa en pantalla ("La radio se reinició por un fallo; datos guardados").
- **Detección de cuelgues** (el bucle principal deja de dar vueltas):
  - la interrupción de audio vigila un latido del bucle principal;
  - si lleva más de 2 s parado, guarda las últimas 64 direcciones interrumpidas (dónde está atascado), los contadores de carga y el último evento.
  - Configurable: solo registrar, mostrar aviso, o reiniciar (watchdog IWDG como última red).
- `crash`, `crash clear`, `crash history`: últimos N fallos en EEPROM.
- `assert`: macro `FNX_ASSERT(cond)` que en vez de colgarse anota fichero y línea en la caja negra.

### 4.4 Registro de mensajes (log por módulos)
- Macro `FNX_LOG(modulo, nivel, "fmt", ...)`: casi gratis cuando el nivel está apagado. Los mensajes van al anillo y, si hay sesión, al USB.
- `log level <modulo|all> <off|err|warn|info|debug>`, `log show`, `log stream on|off`.
- Módulos previstos: `audio`, `iq96`, `dsp`, `nr`, `agc`, `cat`, `ui`, `touch`, `scope`, `wfall`, `band`, `tx`, `pa`, `osc`, `eeprom`, `log`, `ftx`, `wspr`, `cw`, `sstv`, `timesync`, `usb`, `sys`.

### 4.5 Variables (lectura y escritura genérica)
Una **tabla de variables** describe cada dato: nombre, puntero, tipo, unidades, escala, mín/máx, solo lectura o no, y módulo.

Con ella:
- `get <nombre|patrón>`: por ejemplo `get ts.dmod_mode`, `get nr.*`, `get *` (volcado completo).
- `set <nombre> <valor>` (control): en RAM, con límites comprobados. No se guarda en EEPROM salvo con `cfg save`.
- `vars`: lista con descripción. El PC la usa para autocompletar.
- `watch <v1,v2,...> <hz>`: telemetría periódica en una línea (`!w t=1234 freq=14074000 smeter=-73.5 isr=412 ...`), para gráficas en vivo.
- `snapshot`: volcado coherente de todo el estado de la radio en un instante, para comparar antes y después de un fallo.

Variables iniciales: frecuencias VFO A/B, RX/TX, split, RIT/XIT, modo, filtro y anchos, AGC, RF gain, atenuador y preamplificador, NR/NB/notch y sus parámetros, traslación de FI, potencia, S-meter dBm, suelo de ruido, SWR/directa/reflejada, ALC, micro, compresor, CW (velocidad, tono, retardo), banda, segmento del plan de bandas, lock, step, `dyn tune`, tema, opciones EA2OY, estado 96k, parámetros del espectro (zoom, `hz_per_pixel`, posición del portador, recorte).

### 4.6 Control remoto y automatización de la interfaz (control)
- `freq <hz> [a|b]`, `mode <usb|lsb|cw|am|...>`, `filter <n>`, `band <nombre>`, `step <hz>`, `split on|off`, `vfo a|b|swap|copy`.
- `key <tecla> [hold] [ms]`: pulsación virtual de cualquier tecla física (F1–F5, M1–M3, BAND±, STEP±, POWER, MODE...).
- `enc <1|2|3|freq> <pasos>`: giro virtual de los mandos.
- `touch <x> <y> [hold]`: toque virtual en coordenadas de pantalla.
- `menu list`, `menu get <id>`, `menu set <id> <valor>`: acceso a cualquier opción del menú.
- `ui screen`: pantalla actual. `ui state`: volcado de `MainScreenState`.

Con esto se puede **automatizar una prueba completa** ("pulsa MODO+ 10 veces y mide la CPU en cada modo") sin tocar la radio.

### 4.7 Transmisión de pruebas (danger)
- `tx tune <s> [w]`: portadora con tiempo máximo obligatorio (por defecto 5 s, máximo 30 s) y potencia limitada (por defecto la mínima).
- `tx cw "<texto>"`, `tx tone <hz> <s>`: tono de audio interno en SSB, para medir ALC, compresor o FT8.
- Se exige `tx dummyload yes` en la sesión, como recordatorio consciente.
- Si se pierde el USB, se corta la TX (P10). Cada TX queda en la caja negra.

### 4.8 Configuración y EEPROM
- `cfg list`: todas las entradas de la tabla de configuración (id, nombre, valor, por defecto, mín, máx). Ya existe como `ConfigEntryInfo[]`.
- `cfg get/set <id|nombre>`, `cfg diff`: solo lo que difiere del valor por defecto.
- `cfg export`: configuración completa como texto (`nombre=valor`, una por línea).
  - Se puede **comparar** entre versiones y guardar en git.
  - Complementa a la copia CFGBAK del pendrive.
- `cfg import` (danger), con verificación de cada valor y resumen de cambios antes de guardar.
- `cfg save` (danger), `cfg defaults <grupo>` (danger).
- `ee map`: mapa de regiones de la EEPROM (configuración, perfil de pico central 0x1900, marca 96k 0x18F0, log de QSO 0x2000.., timesync, caja negra) con CRC y estado.
- `ee read <addr> <len>` (hex o base64); `ee write` (danger).
- `ee check`: verificación de CRC de todas las regiones con cabecera.

### 4.9 Pantalla
- `lcd shot`: **captura de pantalla** leyendo la memoria gráfica del LCD; el PC la guarda como PNG.
  - Viable en pantalla paralela.
  - En SPI depende del controlador: hay que comprobarlo en la radio.
  - Si no se puede leer, la alternativa es redibujar en un búfer línea a línea, que es más lento pero funciona siempre.
- `lcd redraw`, `lcd theme <n>`, `lcd backlight <n>`.
- `touch raw`: lecturas crudas del táctil (presión, x, y) y valores de calibración; `touch log on`: cada toque con coordenadas y zona que lo recibió. Habría detectado el fallo de los 8 huecos al instante.
- `lcd test <patrón>`: barras, rejilla, colores (para la pantalla y el táctil).

### 4.10 Laboratorio de audio y DSP
- `cap list`: fuentes de captura registradas.
  - IQ de entrada (48k o 96k);
  - IQ decimado;
  - audio tras la demodulación;
  - audio de salida;
  - micro y TX;
  - bins de la FFT del espectro;
  - filas de la cascada;
  - entrada y salida de NR.
- `cap start <fuente> <n_muestras> [disparo]`:
  - captura un bloque reutilizando búferes que no se usan en ese momento;
  - disparo opcional: nivel, clip o evento.

  `cap get` lo descarga y el PC lo guarda como WAV o CSV para analizarlo.
- `dsp sweep <f0> <f1>`: barrido con generador interno para medir la respuesta real de los filtros de audio.
- `dsp gen <hz> [dbfs]` (o `hz=<hz> dbfs=<dbfs>`): generador de señal de prueba inyectado en la cadena de RX (sin antena). `hz` es la distancia al oscilador local, de −23000 a 23000; `dbfs` vale −60 si no se da.
- `iq cal`: lanza la autocalibración de balance IQ y lee los coeficientes. `iq stats`: desequilibrio de amplitud y fase medido.
- `scope cal`, `scope profile`: calibración y perfil del pico central (`ScopeClean`).
- `codec reg <n> [valor]`: leer o escribir registros del WM8731 (escribir es danger).
- `agc trace on`: telemetría de la AGC (ganancia, nivel, retención) para ajustarla.
- `bench <nr|fft|hb96|...>`: mide cuánto tarda cada algoritmo por bloque en la radio real.

### 4.11 Decodificadores y aplicaciones
- `ftx list`: últimos decodificados FT8/FT4 (hora, SNR, dt, frecuencia, texto) y tiempo de decodificación.
- `timesync`: estado, fuente, desfase y última sincronización.
- `wspr`, `cw text`, `rtty text`, `psk text`, `sstv status`, `wefax status`.
- `log dump`: ADIF (ya existe vía CAT), `log count`, `log import` (danger).

### 4.12 Autodiagnóstico
- `selftest [grupo]`: pruebas internas con resultado PASA/FALLA. Ejemplos:
  - EEPROM: lectura y escritura en una zona reservada, CRC;
  - I2C: escaneo de direcciones esperadas;
  - oscilador: rango y bloqueo;
  - códec: registros y bucle digital;
  - táctil: lectura;
  - RAM: libre;
  - teclas: lectura del estado;
  - comprobación de la tabla de configuración (valores fuera de rango).
- `selftest report`: resumen para adjuntar a un informe de fallo.

### 4.13 Mantenimiento (danger)
- `reboot`, `reboot safe`: arranque en **modo seguro**, con todo lo experimental apagado (96k, pico central, centrado) solo para ese arranque.
- `reboot dfu` / `reboot bootloader`: entrar al modo de actualización **sin pulsar botones**; así se puede flashear desde el PC.
- `power off`, `cfg save`, `crash clear`.
- `feature list`, `feature set <nombre> on|off`: interruptores de funciones experimentales en tiempo real.

### 4.14 Emergencia (bucle principal colgado)
Ver §11. Solo `!ping`, `!state`, `!pc`, `!trace`, `!perf`, `!reset`, `!safe`.

---

## 5. Programa del PC (`tools/fenix_dbg.py`)
- **Conexión**: detecta el puerto COM de la mcHF, hace el `hello` y descarga la lista de capacidades.
- **Consola interactiva**: autocompletado de comandos y variables, historial y ayuda.
- **Comandos de una línea** para scripts: `fenix_dbg.py get ts.dmod_mode`, `fenix_dbg.py perf`.
- **Panel en vivo** (`watch`): carga de CPU, memoria, S-meter, frecuencia, eventos.
- **Capturas**:
  - IQ y audio a WAV;
  - FFT a CSV o PNG;
  - pantalla a PNG.
- **Perfilador**: traduce direcciones a funciones con `arm-none-eabi-addr2line` y el `.elf` de la compilación.
- **Informe de fallo**: `fenix_dbg.py report` reúne en un zip `sys info`, `crash`, `trace`, `perf`, `mem`, `snapshot`, `cfg diff`, `selftest report` y la captura de pantalla.
- **Pruebas automáticas** (`tests/hw/*.py`): guiones como "recorrer todos los modos con NR on/off, a 48k y 96k, midiendo CPU". Sirven de regresión antes de cada beta.

Así Claude podría conectarse a la radio, reproducir un fallo y leer los datos directamente.

---

## 6. Estructura en el firmware
```
drivers/debug/
  dbg_core.c/.h      sesión, lectura de líneas, salida, permisos, presupuesto de tiempo
  dbg_cmds.c         tabla de comandos (nombre, permiso, ayuda, función)
  dbg_vars.c         tabla de variables
  dbg_cap.c          tabla de fuentes de captura + motor de captura
  dbg_bin.c          base64 + CRC, reanudación
  blackbox.c/.h      anillo de eventos y registro de fallos en RAM no inicializada, HardFault, cuelgues
  fnx_log.h          macros FNX_LOG / FNX_ASSERT / FNX_EVENT
  dbg_emerg.c        modo emergencia (se ejecuta en la interrupción USB)
tools/fenix_dbg.py   programa del PC
tests/hw/            guiones de prueba con la radio conectada
tests/fenix_dbg/     pruebas en el PC del analizador de líneas, base64, tablas
```
- **Gancho en CAT**: estado nuevo `CAT_DEBUG` en `CatDriver_HandleProtocol` (como el volcado de log que ya existe).
- **RAM no inicializada**: sección `.noinit` en el linker para la caja negra (unos 1,5 KB).

## 7. Presupuesto de recursos (estimado)
| Recurso | Coste |
|---|---|
| Flash | 20–30 KB en total (hay más de 400 KB libres) |
| RAM fija | ~1 KB de sesión (línea de entrada y anillo de salida) + ~1,5 KB de caja negra en `.noinit` |
| RAM de capturas | Reutiliza búferes existentes, o se reserva con `malloc` al capturar y se libera al acabar |
| CPU sin sesión | Prácticamente 0 (comprobar un flag por vuelta; caja negra y vigilancia de cuelgues: unas decenas de ciclos por interrupción) |
| CPU con sesión | Limitado por presupuesto (p. ej. ≤ 1 ms por vuelta del bucle) |

## 8. Fases de implementación
| Fase | Contenido | Qué resuelve ya |
|---|---|---|
| **F1** | Núcleo de sesión, `hello`/`help`, permisos, tabla de comandos, `sys`, `perf`, `mem`, tabla de variables con `get`/`watch`/`snapshot`, `fenix_dbg.py` básico | Diagnosticar los cuelgues de MODO+ y NR midiendo CPU en vivo |
| **F2** | Caja negra: eventos, HardFault, detección de cuelgues, perfilador estadístico, `crash`, `trace`, `FNX_LOG` | Saber qué pasó aunque la radio se cuelgue o reinicie |
| **F3** | Control: `freq`/`mode`/`key`/`enc`/`touch`/`menu`, `cfg` completo, `ee`, `reboot safe/dfu`, `feature` | Pruebas automáticas, flashear sin botones |
| **F4** | Capturas (IQ, audio, FFT), `lcd shot`, `touch raw`, `bench`, `iq`, `codec`, `agc trace` | Laboratorio de DSP desde el PC |
| **F5** | TX de pruebas con seguridad, `selftest`, decodificadores, informe de fallo, pruebas de regresión en `tests/hw` | Validación completa de cada beta |
| **F6** | Modo emergencia en la interrupción USB | Diagnóstico con el bucle principal muerto |

## 9. Riesgos y cómo se evitan
| Riesgo | Medida |
|---|---|
| Un programa CAT (WSJT-X, etc.) manda bytes binarios que parezcan texto | La entrada solo se produce con la firma exacta o la opción de menú; en *Auto* hace falta `hello` completo |
| El debug carga la CPU y altera lo que se mide | Presupuesto por vuelta, nada pesado en interrupciones; `perf` informa de su propio coste |
| TX accidental por un script | Nivel danger + `tx dummyload yes` + máximo 30 s + corte al perder USB |
| Desgaste de la EEPROM | La telemetría nunca escribe; la caja negra solo escribe tras un fallo real |
| Falta de RAM | Capturas con `malloc` temporal o búferes prestados; RAM fija ≈ 2,5 KB |
| Comandos que cambian de significado entre versiones | Versión de protocolo + capacidades en `hello`; los nombres no se reutilizan con otro significado |

## 10. Ejemplo de sesión
```
> hello
fenix 2.7 proto 1 git a7996bbb built 2026-12-15
caps sys perf mem get set watch snapshot trace crash cfg ee key enc touch menu cap lcd ...
OK
> perf
isr_pm 412  psv_pm 287  loops_s 118  loop_max_us 48210  iq96 on
OK
> watch isr_pm,psv_pm,loops_s,ts.dsp_active 4
!w t=1001 isr_pm=413 psv_pm=290 loops_s=117 ts.dsp_active=0x04
!w t=1251 isr_pm=414 psv_pm=702 loops_s=3 ts.dsp_active=0x05   <- NR activado: PendSV se dispara
```

## 11. Modo emergencia
- Si el bucle principal está colgado, la sesión normal no responde. Pero la interrupción USB sí sigue funcionando.
- Un pequeño intérprete dentro de esa interrupción acepta solo líneas que empiezan por `!`:

| Comando | Qué hace |
|---|---|
| `!ping` | Comprueba que la radio responde |
| `!pc` | Últimas direcciones interrumpidas: dónde está atascado |
| `!perf` | Contadores de carga |
| `!trace` | Últimos eventos |
| `!state` | Frecuencia, modo, flags DSP, estado 96k |
| `!safe` | Marca arranque seguro y reinicia |
| `!reset` | Reinicia |

- Todo lee datos ya preparados (copias de unas decenas de bytes) y responde en un único paquete USB, así que no puede empeorar el cuelgue.

---

## 12. Estado de la implementación (Beta 2.7)

**Cómo entrar.** Abrir el COM virtual del CAT con cualquier terminal y escribir `hello` (Intro). También vale el código CAT `0xDB` con los parámetros `F N X x`. `exit`, 10 min sin actividad o cerrar el puerto devuelve el puerto al CAT normal. Los `!!...` funcionan siempre, aunque no haya sesión y aunque el bucle principal esté colgado.

**Diferencias con el diseño:**
- Sin código en pantalla: `unlock control` y `unlock danger` bastan.
- Respuestas `clave=valor`, sin JSON.
- Algunos comandos tienen un nombre más simple: `dsp gen` (generador), `codec reg`, `bench`, `scope [cal]`, `dec`, `timesync`.
- Pendientes, la tabla los admite sin tocar el protocolo: `menu` (navegar menús), `agc trace`, `iq` (balance en vivo) y `tests/hw`.

**Archivos:**

| Archivo | Contenido |
|---|---|
| `drivers/debug/dbg.c` | Sesión, entrada y salida, base64 y CRC, `!!` de emergencia, eventos automáticos |
| `drivers/debug/dbg_cmds.c` | Tabla de comandos y de variables, capturas, captura de pantalla, TX de pruebas |
| `drivers/debug/blackbox.c` | Caja negra en RAM `.noinit`, fallos, cuelgues, perfilador, historial en EEPROM 0x1C00 |
| `tools/fenix_dbg.py` | Programa del PC |

**Integración en el firmware:**

| Punto | Qué hace |
|---|---|
| `DMA1_Stream2_IRQHandler` (envoltorio *naked*) | Muestrea el PC interrumpido 1500 veces/s: perfilador y detector de cuelgues |
| `HardFault` | Guarda el fallo y reinicia. Si en 15 s se repite: al 3.º arranca en modo seguro y al 5.º se para como antes |
| `CDC_Receive_FS` | Mensajes `!!` |
| CAT | `hello` y código `0xDB` |
| Teclas, mandos y LCD | Inyección de teclas y encoders, espía de la pantalla |
| Audio | Generador y capturas, solo cuando hay algo armado |

**Seguridad:**
- El detector de cuelgues no actúa hasta la primera vuelta del bucle principal.
- `hang reset` viene apagado: con él encendido, una operación larga de verdad (guardar la configuración) podría cortarse.
- El historial en EEPROM solo se usa con una EEPROM de 8 KB o más.

**Primera prueba recomendada:**
1. `hello`.
2. `sys`.
3. `reboot` (antes `unlock danger`) y otra vez `sys`: `boots` debe haber subido, lo que demuestra que la RAM `.noinit` sobrevive al reinicio.
4. `selftest`.
5. `perf`.
6. `crash`.
7. `python tools/fenix_dbg.py shot pantalla.png`.


## Notas de la 2.7.4 (tras la auditoría de la 2.7.2)

- Los valores con decimales salen ahora con un formateador propio. El `printf` reducido (newlib-nano) no imprimía nada con `%f`, así que esos campos llegaban vacíos.
- `band <nombre>` ya existe: sin argumento dice la banda actual; con nombre (`20m`, `40m`...) cambia a la memoria de esa banda en el VFO activo. Requiere `unlock control`.
- `=end <bytes> <crc32>` en `lcd shot`, `cap get` y `cap wfall`. Es CRC-32 IEEE, como zlib, de los datos enviados desde el desplazamiento 0.
- Un reinicio por watchdog deja en `crash` un registro `hang` con `source=watchdog`.
- Envía cada comando terminado en salto de línea. Sin él, la línea se junta con el siguiente comando (en la auditoría, `mode usb` + `key g2` llegó como `mode usbkey g2` y devolvió el ERR de modo).

## Elecraft T1 (2.7.5 a 2.7.7)

| Comando | Permiso | Qué hace |
|---|---|---|
| `t1` | lectura | Resistencias (`pull`, `tunepull`), `tunefet`, modo del jack, seguir banda, niveles de DATA y TUNE, flancos, último alto y bajo en µs, peticiones, respuestas, última banda |
| `t1 log` / `t1 log clear` | lectura | Últimos 64 flancos de DATA y TUNE: tiempo en µs desde el primero, línea, nivel tras el flanco y tiempo desde el anterior |
| `t1 pulse <ms>` | control | Tira TUNE durante 20 a 3000 ms (solo en RX). La radio no transmite |
| `t1 send` | control | Pulso de 0,6 s y respuesta con la banda actual cuando el T1 la pida |
| `t1 pull down\|up\|none` | control | Resistencia interna de DATA (punta) |
| `t1 tunepull up\|none` | control | Resistencia interna de TUNE (anillo), solo en conexión directa |

Con "TUNE por transistor = Sí", PE0 es una salida push-pull: baja en reposo y alta para "pulsar" TUNE a través del MOSFET del adaptador (`ADAPTADOR-T1.md`).
