# Prueba del Elecraft T1 por el jack KEY: FÉNIX Beta 2.7.6

Para el agente que hizo las auditorías USB. Se trata de averiguar por qué el T1 no contesta a la radio.

**Situación:**
- La radio nunca recibe la petición de banda del T1: la línea DATA no se mueve.
- Con el cable puesto, el T1 **no responde a sus propios botones**. El manual del T1 dice que si no se enciende hay que quitar el cable remoto, así que sospechamos que la radio carga o alimenta sus líneas.

## 0. Reglas

**Siguen prohibidas todas las formas de transmitir** (sección 1 de `AUDITORIA-AGENTE.md`): `tx`, F4, TUNE de la radio, el analizador de ROE, PTT, CAT y la tecla de sintonía. La radio sigue sin antena.

**Excepción nueva, autorizada por el propietario: los comandos `t1`.** Solo mueven las líneas de control del jack: un pulso en TUNE, la respuesta con la banda y las resistencias internas. **La radio no transmite con ellos.** El T1 puede quedar unos 3 s esperando RF; no le llega ninguna y se apaga solo.

Comandos permitidos (necesitan `unlock control`):

| Comando | Qué hace |
|---|---|
| `t1` | Estado: resistencias, niveles de DATA/TUNE, flancos, último pulso, peticiones y respuestas |
| `t1 log` / `t1 log clear` | Lista de los últimos 64 flancos de DATA y TUNE con su tiempo en µs |
| `t1 pulse <ms>` | Tira TUNE a masa durante `<ms>` (de 20 a 3000) |
| `t1 send` | Pulso de 600 ms y respuesta con la banda actual cuando el T1 la pida |
| `t1 pull down\|up\|none` | Resistencia interna de DATA (punta) |
| `t1 tunepull up\|none` | Resistencia interna de TUNE (anillo) |

Prohibidos además: `cfg save` y `set`. Los cambios de resistencia no se guardan hasta que el propietario guarde la configuración.

## 1. Preparación (la hace el propietario)

1. Flashear `binarios\FENIX-Beta2.7.6\fw-mchf.bin` (MD5 `85a5672b09128268d16502c8725849d4`).
2. **Antes de conectar**, con el cable desenchufado de la radio y el T1 apagado, medir con el polímetro en el jack del T1:
   - tensión entre punta y cuerpo;
   - tensión entre anillo y cuerpo.
   Anotar las dos. **Si el anillo pasa de 5 V, no usar `t1 tunepull none`.**
3. Menú → Elecraft T1 → Modo Jack KEY = Elecraft T1. Después, enchufar el cable.

El agente **pide al propietario** lo que solo se ve en el T1: qué LED se enciende, si responde a sus botones y lo que diga INFO. Apúntalo en cada prueba.

## 2. Pruebas

Guárdalo todo en `auditoria\<AAAA-MM-DD_HHMM>_t1\`. Antes de cada prueba, ejecuta `t1 log clear`. Después de cada prueba, espera 4 s y ejecuta `t1 log` y `t1`.

| # | Ajuste | Acción | Qué preguntar al propietario |
|---|---|---|---|
| P1 | `pull down`, `tunepull up` (ajustes de fábrica) | `t1` en reposo y después `t1 pulse 600` | ¿Se enciende el T1? ¿Qué LED? ¿Responde a sus botones? |
| P2 | `pull down`, `tunepull up` | El propietario pulsa el botón PWR/TUNE del T1 | ¿Se enciende? ¿Hay flancos en el log? |
| P3 | `tunepull none` (solo si el anillo medía 5 V o menos) | Repetir P1 y P2 | Lo mismo |
| P4 | `pull up` (con el `tunepull` que mejor haya ido) | `t1 pulse 600`, luego `t1 send` | ¿Aparece en DATA un pulso de unos 50 ms (alto o bajo)? ¿Sube "Respuestas"? |
| P5 | `pull none` | Repetir P4 | Lo mismo |
| P6 | El ajuste en el que haya habido respuesta | `t1 send` y, después, INFO en el T1 (el propietario mantiene BYP/INFO) | ¿Qué B dice INFO? (B6 = 20 m) |
| P7 | Igual que P6 | `t1 pulse 200` (toque) | ¿El T1 se despierta? ¿Pide la banda? (de esto depende "Seguir banda") |

**Al terminar**, vuelve a `pull down` y `tunepull up`, salvo que el propietario prefiera quedarse con el ajuste que funcionó.

## 3. Qué devolver

Crea `RESULTADOS-AUDITORIA-T1.md` con:
1. las tensiones medidas por el propietario;
2. una tabla P1–P7 con el ajuste, la acción, lo que vio el propietario, el `t1` final y el log de flancos (tiempos y niveles, literal);
3. tu interpretación: qué forma tiene la petición del T1 (nivel en reposo, polaridad, duración) y qué ajuste funcionó;
4. la confirmación de que la radio no transmitió.
