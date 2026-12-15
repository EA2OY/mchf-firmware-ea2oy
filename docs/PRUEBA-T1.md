# Prueba del Elecraft T1 con FÉNIX Beta 2.7.4

> **Actualización (2.7.7):** conectado directamente con un cable, el T1 se bloquea, incluso con la mcHF apagada. Hace falta el adaptador con MOSFET de [`ADAPTADOR-T1.md`](ADAPTADOR-T1.md) y la opción "TUNE por transistor = Sí". Las pruebas de abajo siguen valiendo con el adaptador puesto. La sección "Cable y conexión" queda sustituida por esa hoja.

Flashea la 2.7.4 (la auditoría de la 2.7.2 ya terminó). El binario está en `binarios\FENIX-Beta2.7.4\fw-mchf.bin` (MD5 `52f8e998ae9fda55f098dcd28a0cced8`), y también en el Escritorio, en `FENIX-Beta2\Beta2.7.4\`.

## Cable y conexión

- Usa un cable **estéreo TRS de 3,5 mm, macho a macho, recto**: punta = DATA, anillo = TUNE, cuerpo = masa. No vale uno mono ni uno TRRS de 4 contactos.
- Conecta la antena de la mcHF al conector **XCVR** del T1 y la antena al conector **ANT** del T1.

**Orden obligatorio:**
1. Ve a **Menú → Elecraft T1 → Modo Jack KEY = Elecraft T1**.
2. Después, enchufa el cable.

Si lo haces al revés, la radio puede tomar la línea del T1 como el manipulador pulsado.

## Menú "Elecraft T1"

| Opción | Qué hace |
|---|---|
| Modo Jack KEY | Elige entre manipulador CW y T1. También sigue disponible en EA2OY Settings |
| Potencia TUNE | Potencia de la portadora al sintonizar con F4 (0,5 a 2 W) |
| Seguir banda | Al cambiar de banda, la radio despierta al T1 sin transmitir y le envía la banda, y el T1 carga lo que guardó para esa banda |
| Enviar banda | Lo mismo que "Seguir banda", pero a mano. Muestra "Esperando...", después "OK 20m" o "Sin respuesta" |
| Bypass T1 | Envía el código 12 (L y C a cero). El T1 queda en bypass hasta el siguiente envío de banda |
| Respuestas | Cuántas veces ha pedido el T1 la banda y la radio ha contestado |

## Prueba (los pasos 1 a 4 se hacen sin transmitir)

1. Configura el jack en modo T1 y enchufa el cable. Pon la radio en una frecuencia de 20 m.
2. Pulsa brevemente el botón PWR/TUNE **del propio T1**. El T1 se despierta y pide la banda. "Respuestas" debería pasar de 0 a 1.
   - Si sigue en 0, la radio no ve la petición del T1. Apunta lo que aparezca entre paréntesis ("mal").
3. Pulsa de nuevo PWR/TUNE en el T1 y **mantén BYP/INFO** un segundo. El T1 parpadea en Morse con el LED amarillo y la letra B lleva la banda: **B6** es 20 m. **B0** significa que no ha recibido ninguna banda.
   - Si la radio contesta pero el T1 dice B0, el T1 no reconoce los 3,3 V de la mcHF como nivel alto. Dímelo y lo resolvemos.
4. Usa "Enviar banda" desde el menú y vuelve a mirar INFO.
5. **Solo con antena o carga ficticia**, prueba **F4**. La radio mantiene TUNE 0,6 s, espera la respuesta y transmite una portadora a la potencia elegida hasta que la ROE queda estable 2 s o pasan 10 s.

## Cosas que todavía no se han comprobado

- Si el T1 reconoce como nivel alto los 3,3 V de la mcHF (el T1 funciona a 5 V).
- Si un toque corto (0,2 s) en TUNE hace que el T1 pida la banda. De eso depende "Seguir banda". Si no funciona, desactívalo.
- Cada respuesta al T1 produce un chasquido muy corto en el audio. Es normal: durante unos 22 ms la radio atiende solo al T1 para cumplir los tiempos.
