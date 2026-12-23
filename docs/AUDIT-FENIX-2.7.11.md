# Revisión general del firmware — Beta 2.7.11 (2026-12-23)

Revisión del código propio de FÉNIX y contraste de **lo que cada función documentada debe hacer** con lo que
hace el código. Rama `ea2oy`, de `ea13acf2` (2.7.10) a `987b7a14` (2.7.11).

**Verificado en PC. Nada de esta versión se ha probado en la radio.**

## Fallos corregidos

### Núcleo
| Fallo | Consecuencia | Arreglo |
|---|---|---|
| `bool` ocupaba 4 bytes en el núcleo UHSDR y 1 byte en 11 ficheros que incluían `<stdbool.h>` antes: las estructuras compartidas (`ts`…) se leían con otros desplazamientos | BAND± con bandas equivocadas (160-80-20-CB-10-430), BAND± sin protección en TX, banda no guardada, aviso MEM, macros del keyer, estado del NR | Orden de inclusión corregido y comprobación al compilar (`UHSDR_ASSERT_BOOL_LAYOUT`) |
| La opción «Mic boost» del menú se guardaba como 4 bytes sobre una variable de 1 | Pisaba 3 bytes vecinos | Tipo `UInt8` |
| El reloj de microsegundos de la UI v2 saltaba cada 25,5 s | Medidas de tiempo erróneas en ese instante | Cuenta continua |
| La rejilla táctil de bandas no guardaba la frecuencia y el modo de la banda que se dejaba | Se perdía la última frecuencia | Se guarda al salir |
| La versión que da el modo debug seguía en «2.7.7» en las 2.7.8, 2.7.9 y 2.7.10 | Versión falsa en `hello`/`sys` | 2.7.11 |

### FT8 / FT4 / FT2
- **FT4 y FT2 transmitían en el turno equivocado la mitad de las veces**: la paridad se calculaba con segundos
  enteros. Ahora sale exacta (200.000 turnos por modo, 0 errores; antes 100.000).
- La radio se ponía en TX aunque el generador rechazara empezar (demasiado tarde en el turno).
- Si la TX se cortaba, el mensaje se daba por enviado o la aplicación se quedaba en TX. Ahora avisa «TX INTERRUMPIDA».
- Abrir el menú rápido desde FT8 y cerrarlo llevaba a la pantalla principal con FT8 aún en marcha, el espectro
  parado y, si había TX, sin nadie que la cortase. Ahora se vuelve a FT8.
- La opción PAR/IMPAR del menú rápido no hacía nada.
- Por debajo de 10 MHz, el cambio automático de banda lateral ponía los modos digitales en LSB. Ahora van en USB.
- FT2 usaba las frecuencias de FT8. Ahora tiene las suyas. En 17 m baja el audio para no pisar las balizas IBP (18109–18111 kHz).
- FT4 en 80 m: 3575 kHz (era 3575,5).
- Log: FT2 se guarda con informe en dB y se exporta como `MODE MFSK` / `SUBMODE FT2`.

### SSTV TX
- **El código VIS no era el estándar** (0 = 1300 Hz, bits de inicio y parada de 30 ms): un receptor normal no
  reconocía el modo. Comparado con un codificador independiente: 6 de 6 modos correctos; antes, 0 de 6.
- Arranque sin huecos, una fila ilegible sale en negro y no bloquea, el explorador pasa de página y oculta
  ficheros de sistema, y se detecta una TX que no arranca o se corta.
- Banda lateral por frecuencia: LSB en 80 y 40 m, USB desde 20 m. Frecuencias IARU R1: 3735 y 7165 kHz.

### WSPR y balizas
- **La baliza CW/QRSS se paraba tras el primer punto o raya.** Ahora la radio sigue en TX durante todo el mensaje.
- WSPR ponía la radio en TX antes de comprobar indicativo y locator: con datos no válidos se quedaba en TX.
- WSPR y el escáner de propagación piden sincronizar la hora si no lo está.
- El **salto de bandas** estaba documentado pero no se podía activar: ahora es F1 largo.
- F1 y F2 paran lo que está en marcha; BAND± para la WSPR armada.

### Otros
- BAND± en modos digitales cambiaba de frecuencia **durante la transmisión**.
- NAVTEX: dial en 4207,8 kHz (4209,5 menos los 1700 Hz a los que escucha el decodificador). Antes la señal no caía en el decodificador.
- Reloj por RWM: dial en 9995 kHz, para que la portadora de 9996 dé el tono de 1000 Hz que busca el detector.
- El asistente de hora devuelve a la banda en la que estabas, aunque haya sintonizado RWM o WWV.
- Menú rápido: el modo SSTV y el AFC de PSK ya funcionan (se veían, pero no hacían nada).

## Pruebas (PC)
- Compilación limpia: 0 avisos. `.text` 651.808, `.data` 3.656, `.bss` 101.280, `.ccm` 62.012 bytes.
- `tests/p1` a `p10`: pasan. **`p2`, `p9` y `p10` no pasaban** antes de esta revisión (`p2` y `p10` ni compilaban); están puestas al día.
  `p11` pasó y su código no ha cambiado.
- FT8, 60 grabaciones: 590/1289, igual que antes. FT2: TX→RX correcto.
- SSTV: 7 pruebas TX→RX, 5 de lectura desde fichero y 6 modos contra el codificador independiente.
- **Sin prueba automática:** `ui_v2_app.c` (menú rápido, asistente, WSPR, balizas) solo está compilado y revisado a mano.

## Pendiente
- Probarlo todo en la radio. Transmitir solo con antena o dummy load.
- Los cuelgues con MODO+ y NR no se han reproducido. El fallo de `bool` afectaba al NR y podría ser la causa; no está demostrado.
- Las frecuencias FT2 salen de tablas publicadas por radioaficionados, no de una norma.
- **F1 largo en WSPR transmite en 9 bandas, en todos los turnos de 2 minutos**: hace falta una antena válida en todas.
