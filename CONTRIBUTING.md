# Colaborar en FÉNIX

*English below.*

FÉNIX es un fork de [UHSDR](https://github.com/df8oe/UHSDR) mantenido por EA2OY. Los fallos de FÉNIX se cuentan **aquí**, no en el proyecto original.

## Probar en la radio

Es lo que más ayuda. Flashea la [última beta](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/latest) y [cuenta qué funciona y qué no](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose). **No transmitas nunca sin antena o carga artificial.**

## Enviar código

1. Haz un fork y crea una rama desde `ea2oy`.
2. Compila según el [manual técnico](docs/MANUAL-Tecnico.md), apartado 4. El compilador del proyecto es arm-none-eabi-gcc 8.3.1 y la compilación debe acabar sin avisos.
3. Haz un cambio por commit y explica el porqué.
4. Abre el pull request contra `ea2oy` y di qué has probado: en PC, en la radio o nada.

La licencia es [GPL v3](LICENSE).

---

# Contributing to FÉNIX

FÉNIX is a fork of [UHSDR](https://github.com/df8oe/UHSDR) maintained by EA2OY. Please report FÉNIX faults **here**, not to the original project.

- **Testing on a real radio helps most.** Flash the [latest beta](https://github.com/EA2OY/mchf-firmware-ea2oy/releases/latest) and [tell me what works and what does not](https://github.com/EA2OY/mchf-firmware-ea2oy/issues/new/choose). Never transmit without an antenna or dummy load.
- **Code:** branch from `ea2oy`, build with arm-none-eabi-gcc 8.3.1 with no warnings ([technical manual](docs/MANUAL-Tecnico.md), section 4, in Spanish), one change per commit, and open the pull request against `ea2oy` saying what you tested.

Licence: [GPL v3](LICENSE).
