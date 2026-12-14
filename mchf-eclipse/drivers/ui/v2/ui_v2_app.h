/* EA2OY fork - UI v2 central coordinator, Apps Launcher, SSTV/WEFAX, WSPR/Beacon, Timesync UI. GPLv3. */
#ifndef UI_V2_APP_H
#define UI_V2_APP_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const Screen AppsLauncher_Screen;
extern const Screen SstvWefax_Screen;
extern const Screen WsprBeacon_Screen;
extern const Screen TimesyncWizard_Screen;

void UiV2_Init(void);
void UiV2_Update(void);
bool UiV2_OnKey(uint8_t key, bool hold);
bool UiV2_OnEnc(uint8_t enc, int delta);
bool UiV2_OnTouch(int x, int y, bool hold);

bool UiV2_IsActive(void);
bool UiV2_OwnsFtxStep(void);
bool UiV2_OwnsDecoderStep(void);

void UiV2_OpenMenu(void);
void UiV2_OpenQuickMenu(void);
void UiV2_OpenApps(void);
void UiV2_ReturnToMain(void);

void UiV2_SetCallGrid(const char* callsign, const char* grid);

#ifdef __cplusplus
}
#endif

#endif /* UI_V2_APP_H */
