/* EA2OY fork - UI v2 band selector (touch grid) replacing the native band virtual keypad, which cannot
 * receive touches while UI v2 owns the screen. No radio access: caller supplies the items. GPLv3. */
#ifndef BAND_SEL_H
#define BAND_SEL_H
#include <stdint.h>
#include <stdbool.h>

#define BANDSEL_MAX_ITEMS 18   /* EA2OY: 17 native bands + the CB virtual band */

typedef struct BandSelItem {
    char    name[8];
    uint8_t id;          /* native band_mode */
    uint8_t enabled;
} BandSelItem;

/* Grid region: x 3..318, y 79..200 (covers scope + bandplan + upper waterfall). */
void BandSel_Open(const BandSelItem* items, int n, int current_id);
void BandSel_Close(void);
bool BandSel_IsOpen(void);
void BandSel_Draw(void);
/* Returns the selected band id (>= 0), BANDSEL_CLOSED when closed without selection,
 * BANDSEL_NONE when the touch was consumed without effect. */
#define BANDSEL_NONE   (-1)
#define BANDSEL_CLOSED (-2)
int  BandSel_OnTouch(int x, int y);

#endif
