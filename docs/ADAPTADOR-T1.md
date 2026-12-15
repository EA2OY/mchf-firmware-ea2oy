# Adaptador mcHF ↔ Elecraft T1 (FÉNIX Beta 2.7.7)

## Por qué hace falta

La entrada TUNE del T1 (el anillo de su jack) está referida a los 9 V de su pila. Cualquier cosa que la lleve claramente por debajo de esa tensión es, para el T1, su botón TUNE pulsado. Eso incluye una patilla de 3,3 V o una placa sin alimentar. Por eso el T1 se bloquea en cuanto se conecta directamente a la mcHF, aunque la radio esté apagada.

El T1 necesita un interruptor **de verdad abierto** en reposo. Eso es un transistor en drenador abierto, como en los adaptadores de Elecraft.

## Esquema

```
 jack KEY mcHF                                        jack T1
 (clavija TRS)                                        (clavija TRS)

 PUNTA (DATA, PE1) ───────────────────────────────── PUNTA (DATA)

                         D ───────────────────────── ANILLO (TUNE)
 ANILLO (PE0) ──────┬─ G   MOSFET N
                    │    S ──┐
                   10k       │
                    │        │
 CUERPO (masa) ─────┴────────┴────────────────────── CUERPO (masa)
```

**Componentes:**
- **MOSFET N** pequeño. Recomendado el **BSS138** (umbral de 0,8 a 1,5 V; se acciona bien con 3,3 V). También valen el 2N7000 o el BS170: con 3,3 V conducen lo poco que hace falta, porque el T1 solo pide unos microamperios.
- **Resistencia de 10 kΩ** entre puerta y masa. Mantiene el transistor abierto con la radio apagada, durante el arranque y en modo CW. La resistencia de subida interna de la mcHF (unos 40 kΩ) solo deja unos 0,66 V en la puerta, que no basta para que conduzca.
- La **punta va directa**, de punta a punta.
- Las **masas**, unidas: los cuerpos de las dos clavijas y la fuente del MOSFET.

Se puede montar dentro de una cajita o de un cable con dos clavijas TRS macho. Usa cable apantallado.

## Configuración en la radio

En el menú **Elecraft T1**, por este orden:
1. **TUNE por transistor = Sí.**
2. **Modo Jack KEY = Elecraft T1.**
3. **Resist. DATA = Bajada.** Es el valor de fábrica.
4. Conecta el adaptador.

Con el adaptador puesto, la radio pone el anillo **alto** para "pulsar" TUNE. Si se pone el jack en modo CW, no pasa nada: la resistencia de 10 kΩ mantiene el transistor abierto.

## Prueba (sin transmitir)

1. Con el adaptador conectado y la radio apagada, **el T1 tiene que responder a sus propios botones**. Si no responde, revisa el montaje.
2. Con la radio encendida, ejecuta **"Enviar banda"**. El T1 debe encender el LED verde y pedir la banda:
   - "OK 20m" en el menú: correcto.
   - "Sin respuesta": mira "Linea DATA/TUNE" y "Ultimo pulso DATA" y prueba "Resist. DATA = Subida".
3. Mantén BYP/INFO en el T1: debe decir **B6** en 20 m.
4. Pon "Seguir banda" en "Toque" y cambia de banda. El T1 debería despertarse solo. Si no lo hace, pon "Pulsado".
5. Prueba **F4** solo con antena o con carga ficticia.

## Pendiente de comprobar

- Si el T1 reconoce los 3,3 V de DATA como nivel alto. Lo dirá INFO: B0 significa que no le ha llegado la banda. Si no los reconoce, la punta también necesitaría un adaptador.
