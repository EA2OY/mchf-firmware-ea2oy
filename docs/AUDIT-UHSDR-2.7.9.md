# AUDITORÍA — código compartido FÉNIX vs UHSDR 2.12.2 (Beta 2.7.9)

**Fecha:** 2026-12-23 · **Alcance:** análisis estático del código que FÉNIX comparte con
upstream, verificado uno a uno contra el código real antes de tocar nada.
**Comparación:** base `dcbebe5f` (UHSDR 2.12.2) vs rama `ea2oy`. 395 ficheros cambiados;
~31 compartidos y modificados (la UI v2 y los digimodes son nuevos de FÉNIX, no comparables).
**Método:** subagente de solo-lectura (informe bruto) + revisión propia línea a línea de los
ficheros compartidos modificados. Cada hallazgo se verificó contra el código real; los
ambiguos (intencional vs bug) se resolvieron leyendo el histórico git del cambio.
*Nota: el informe bruto del subagente se guardó truncado; este documento reconstruye y
verifica cada hallazgo — es el registro autoritativo de la auditoría.*

---

## Hallazgos del subagente y resolución

### F1 — El clamp de potencia en banda genérica usaba el dial de RX → ARREGLADO `9860385f`
- La exención CB (`radio_management.c`) saltaba el clamp de 5/50 mW de banda genérica si
  `df.tune_new` estaba dentro de CB. En split, el TX puede estar fuera de CB mientras el
  dial de RX está dentro → el clamp se saltaba para la frecuencia que realmente se transmite.
- **Arreglo:** la exención ahora comprueba `RadioManagement_GetTXDialFrequency()`
  (consciente de split: devuelve `df.tune_new` sin split y en TX; el dial del VFO TX en
  split). Comportamiento sin split idéntico.

### F2 — `UiV2Radio_SetFreqHz` pre-fijaba `band_effective` → ARREGLADO `8d30a7f1`
- Cadena verificada: `SetFreqHz` → `FrequencyUpdateLOandDisplay` → `UpdateFrequency`
  (rama v2) → `DisplayBandForFreq` → la condición `band != ts.band_effective ||
  IsGenericBand(band)` resultaba falsa (porque `band_effective` ya se había pre-fijado a
  `b`) → se saltaba `HandlePowerLevelChange` → `SetPowerLevel` → el factor de potencia PA
  **no se recalculaba** al cruzar una banda ham desde la UI v2 (quedaba rancio).
- **Arreglo:** fuera el pre-ajuste de `ts.band_effective` (se conserva `ts.band = b`).
  `DisplayBand()` es no-op bajo v2 (`if (UiV2_IsActive()) return;`), así que solo se
  restaura la revalidación de potencia; el caso de banda genérica no se ve afectado.

### F3 — `IsDigiTxMode()` globalmente cierto con SWR/T1 + flags de feed → POR DISEÑO
- `IsDigiTxMode()` es cierto también con SWR/T1 activos y flags de feed
  (FTx/WSPR/BEACON/SSTV), más amplio que la exclusión solo-por-modo del original.
- **Resolución:** por diseño. Los flags rastrean estado vivo (`Sstv_TxFeedActive`,
  `Ftx_TxActive`, `Wspr_TxActive`, `Beacon_Active`, modo SWR/T1) y no pueden quedar
  rancios: cada herramienta controla su propio TX y los limpia al terminar. Sin cambio.

### F4 — HardFault: `mov r1, r5` → `mov r1, lr` → INTENCIONAL + MEJORADO `12f58771`
- El commit FÉNIX `7ee322a5` (debug USB + caja negra) volcaba lr en vez de r5.
- **Resolución:** intencional — `Bb_SaveFault(frame, exc_lr)` guarda EXC_RETURN en su
  campo propio `f->exc_lr`. Revertir a ciegas habría hecho perder exc_lr a la caja negra.
- **Mejora:** se recuperan AMBOS registros: el r5 real vía r2 (libre; su PC apilado es
  redundante porque la función lee `frame[6]`) + EXC_RETURN etiquetado como valor propio
  (id 6) en el volcado serie.

### F5 — El accessor del waterfall v2 tenía 256 px clavados → ARREGLADO `8d30a7f1`
- `UiV2Radio_GetWaterfall()` devolvía ancho/stride 256 fijos; `ui_spectrum.c` indexa las
  filas del buffer por `slayout.wfall.w`.
- **Verificación:** en el mcHF 320×240 el ancho real es 256 (área 260 − 2×2 de padding),
  así que no había fallo funcional en este hardware; solo portabilidad (otros layouts).
- **Arreglo:** el accessor ahora reporta `sd.Slayout->wfall.w` (fallback 256 antes de
  inicializar el layout). El renderer v2 ya se adapta (`ww = wfall_w` en `screen_main.c`).

## Sospechas del subagente — verificadas, sin cambio

- **Volcado CAT** (`cat_driver.c`, stream de `LogCat_Next` mientras `cat_log_active`):
  pacing adecuado — gated por `CatDriver_InterfaceBufferHasData()==0` + reintento de
  `InterfaceBufferPutData` si el buffer está lleno; el volcado lo inicia el PC (que no
  emite comandos CAT mientras lee). La preocupación por el ring USB TX es preexistente
  (igual que en el CAT normal). **Sin cambio.**
- **TUNE en modos digitales → portadora CW** (`tx_processor.c`): intencional — en TUNE se
  quiere una referencia estable para ajustar antena/PA, no la modulación digital.
  **Sin cambio.**
- **Re-revisión de `UiV2_BandStep`:** sin desviaciones restantes (confirma el arreglo de
  bandas `9f63b9b3`).

## Hallazgos propios durante la auditoría (además del subagente)

- **Ciclo de bandas BAND±** (reportado por el usuario en 2.7.8 → ARREGLADO `9f63b9b3`):
  orden de enumeración en vez de orden de frecuencia + bandas que el hardware no llega.
  Ahora: orden de frecuencia (`band_freq_order[]`) + lista fija HF+CB del mcHF v0.6
  (2200 m/630 m/6 m/4 m/2 m/70 cm/23 cm desactivadas; RX ~1,8–32 MHz, TX 160 m+3,5–30 MHz).
- **`band[-1]` fuera de bounds** en el guardado de `UiV2_BandStep`: cobertura general
  fuera de CB → `curr=-1` → escritura en `vfo[].band[-1]`. `band[]` es el primer miembro
  de `band_regs_s`, así que la escritura corrupta caía fuera de la estructura →
  ARREGLADO `c4b5d27c` (guarda `curr >= 0`).
- **SSTV fuera de `IsDigiTxMode()`/`IsTxAtZeroIF()`** → el TX de SSTV se caía a los ~30 ms
  (el temporizador de break del PTT devolvía a RX mientras la trama aún se renderizaba;
  el loopback en PC nunca ejercitaba `HandlePttOnOff`, por eso no se veía) →
  ARREGLADO `daed8b8b` (SSTV + `Sstv_TxFeedActive()` en ambas funciones; zero-IF y
  gain-trim como FT8).

## Revisión limpia (sin hallazgos)

`cat_driver.c` (aditivo: debug 0xDB, `FT817_SET_UTC`, log dump; modo por switch, sin
arrays indexados por enum), `tx_processor.c` (helper `TxProcessor_Digi48k` + casos por
modo correctos), `audio_driver.c` (switch RX 12 kHz completo; WSPR/BEACON correctamente
ausentes = solo TX), `uhsdr_hw_i2s.c` (buffer 96 kHz en SRAM normal porque el DMA no
alcanza CCM; saturación en `Iq96_ToSample`), `uhsdr_main.c` (arranque seguro 96 kHz con
marca PENDING en EEPROM serie + fallback automático a 48 kHz; T1 key-jack DIT/DAH; gating
de paddle), `ui_driver.c` núcleo (refactor splash; `UiAction_ChangeBandUpOrDown` y
`UiDriver_DoCrossCheck` sin cambios lógicos), `radio_management.c` aditivo (enums
apéndicos = orden de tabla; sin regresión en `IsDigiTxMode`).

## Estado

Binario de la auditoría: **Beta 2.7.9** — `fw-mchf.bin` 653016 B
**MD5 `8cfaf852af5314d6c688514a7df85819`**, tag `fenix-beta2.7.9` (solo correcciones;
acumula las funciones de 2.7.8). Pendiente: prueba **en radio** (usuario flashea/prueba).