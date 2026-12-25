# Auditoría de la Beta 2.8 (25-12-2026)

Revisado todo lo que cambia entre la 2.7.12 (`08c83bff`) y la 2.8 (`bc7ecfa5`), leyendo el código y con pruebas en PC.
**Nada se ha probado en la radio.**

## Qué puede poner la radio en transmisión y qué lo termina

| Camino | Empieza con | Termina con |
|---|---|---|
| Mensaje de voz | F1–F3 en CONCURSO o modo keyer, en fonía | Fin del archivo, 95 s, la misma tecla, PTT, cambio de modo, otra pantalla, fallo o retirada del pendrive |
| Mensaje de voz repetido | **Mantener** F1–F3 | Lo anterior, y cualquier tecla o toque, el dial (solo en la pausa) o 10 min. Cada repetición vuelve a pasar todos los permisos |
| Texto CW/RTTY/PSK | F1–F3 en CONCURSO, o Enter con teclado | Fin del texto, F5, Esc, salir de CONCURSO. Esc no corta un PTT mantenido por CAT |
| JTTY | F1–F3 o Enter | Fin del mensaje, F5, Esc, salir; 1 s si la radio no llega a transmitir |
| Teclado, F1–F5 | Pulsación (la repetición por tecla mantenida se ignora) | Como la tecla de la radio |
| Grabar un mensaje | No transmite | El PTT queda bloqueado mientras se graba |

## Fallos encontrados y corregidos

1. **Esc podía dejar la radio transmitiendo.** Con un menú abierto sobre un texto de RTTY o PSK, borraba la marca de fin sin
   parar la transmisión. En el analizador de ROE quitaba la portadora sin parar el barrido.
2. **BAND± cambiaba de banda mientras se grababa** un mensaje.
3. **Pendrive:** una lectura o escritura fallida se daba por buena; quitarlo a media escritura bloqueaba la radio (10 s por
   sector); descriptores USB largos o corruptos escribían fuera de su sitio; lectores con más de 2 unidades, también.
4. **Teclado:** se perdía por errores sueltos acumulados; el canal se reutilizaba sin pararlo tras un error; una pausa larga
   de la radio contaba como tecla mantenida y duplicaba la letra.
5. **Hub desconectado** a media identificación: el siguiente no se reconocía.

## Pruebas en PC

- 14 baterías (`tests/p1`–`p10`, `p12`–`p14`, y SSTV de punta a punta) sin fallos. FT8: 590/1289, igual que antes.
- `p13`: radio simulada milisegundo a milisegundo: grabar, escuchar, transmitir, repetir y **cada** forma de parar.
- `p14`: librería USB, pendrive, hub y teclado reales contra un bus simulado: 44 millones de comprobaciones, 400 momentos de
  desconexión, ruido y bucle principal lento (30 y 60 ms por vuelta).
- Compilación sin avisos. Memoria libre como en la versión anterior (unos 9,4 kB).

## Sin comprobar

- Teclados y hubs reales (sobre todo, teclados de baja velocidad tras un hub) y consumo en los 5 V.
- Nivel de lo grabado frente a la voz en directo, y ruido al cambiar el códec a micrófono en recepción.
- `ui_v2_app.c` no tiene prueba automática: su parte se ha revisado leyendo.
- Conocido, sin tocar: si el conector USB rebota justo al desconectar, la librería de ST puede ignorar la reconexión; se
  arregla volviendo a enchufar.
