/* EA2OY fork - UI v2 central coordinator, Apps Launcher, SSTV/WEFAX, WSPR/Beacon, Timesync UI. GPLv3. */
#ifndef UI_V2_APP_H
#define UI_V2_APP_H

#include <stdint.h>
#include <stdbool.h>
#include "screen.h"
#include "usb_kbd.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const Screen AppsLauncher_Screen;
extern const Screen SstvWefax_Screen;
extern const Screen WsprBeacon_Screen;
extern const Screen TimesyncWizard_Screen;
extern const Screen LogUsb_Screen;
extern const Screen CallGridEditor_Screen;

void UiV2_Init(void);
void UiV2_Update(void);
bool UiV2_OnKey(uint8_t key, bool hold);
bool UiV2_OnEnc(uint8_t enc, int delta);
bool UiV2_OnTouch(int x, int y, bool hold);

bool UiV2_IsActive(void);
/* On-screen one-line/two-line message (overlay on the scope, ~3 s). Main-loop context only. */
void UiV2_Toast(const char* text);
bool UiV2_OwnsFtxStep(void);
/* stations in the QSO log, by band and mode (FT8, FT4, FT2, JTTY); Begin once, then Step in RX */
void UiV2_WorkedBegin(void);
bool UiV2_WorkedStep(void);
bool UiV2_IsWorked(const char* call, uint8_t band, uint8_t mode);
void UiV2_MarkWorked(const char* call, uint8_t band, uint8_t mode);
bool UiV2_OwnsDecoderStep(void);

void UiV2_OpenMenu(void);
void UiV2_OpenQuickMenu(void);
void UiV2_OpenApps(void);
void UiV2_OpenLogUsb(void);
void UiV2_OpenCallGridEditor(bool edit_grid, const Screen* return_to);
void UiV2_ReturnToMain(void);
void UiV2_BandNext(void);         /* the band of a screen was touched: the same as its BAND+ key */
void UiV2_OpenSstvRx(void);
bool UiV2_OnMainScreen(void);
void UiV2_OperatorHere(void);     /* any key, dial or touch */
bool UiV2_StopOwnTx(void);                           /* ends the T1 carrier of the main screen or the FT8 under a menu; false if neither */
bool UiV2_OnUsbKeyEditor(const usbkbd_key_t* k);     /* callsign and locator editor; false if not on the screen */

void        UiV2_SetCallGrid(const char* callsign, const char* grid);
const char* UiV2_GetCallsign(void);
const char* UiV2_GetGrid(void);
void        UiV2_ResetCallGridDefault(bool reset_call, bool reset_grid);
void        UiV2_LoadStationConfig(void);
void        UiV2_SaveStationConfig(void);
void        UiV2_SyncThemeFromTs(uint8_t theme_idx);
void        UiV2_SyncBatAlarmFromTs(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_V2_APP_H */
