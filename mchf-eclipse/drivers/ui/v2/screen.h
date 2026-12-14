/* EA2OY fork - screen manager for UI v2. GPLv3. */
#ifndef SCREEN_H
#define SCREEN_H
#include <stdint.h>
#include <stdbool.h>
typedef struct Screen {
    const char* name;
    void (*enter)(void);
    void (*exit)(void);
    void (*draw_full)(void);
    void (*update)(void);                       /* called from main loop, redraw only what changed */
    bool (*on_key)(uint8_t key, bool hold);     /* key = BUTTON_xx_PRESSED from uhsdr_keypad.h */
    void (*on_enc)(uint8_t enc, int delta);     /* enc = ENC1/ENC2/ENC3/ENCFREQ from ui_rotary.h */
} Screen;
typedef bool (*ScreenTouchFn)(int x, int y, bool hold);
void          Screen_Switch(const Screen* s);
const Screen* Screen_Current(void);
void          Screen_Update(void);
bool          Screen_OnKey(uint8_t key, bool hold);
void          Screen_OnEnc(uint8_t enc, int delta);
void          Screen_SetTouchHandler(const Screen* s, ScreenTouchFn fn);
bool          Screen_OnTouch(int x, int y, bool hold);
#endif
