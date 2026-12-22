/* EA2OY fork - SSTV TX screen (mode picker + USB BMP explorer + explicit Send).
 * GPLv3. See sstv_tx_screen.c for the TX-safety contract. */
#ifndef SSTV_TX_SCREEN_H
#define SSTV_TX_SCREEN_H
#include "screen.h"

extern const Screen SstvTx_Screen;

/* Register the touchscreen handler (called from UiV2_Init, like the other
 * v2 screens). */
void SstvTx_RegisterTouch(void);

#endif
