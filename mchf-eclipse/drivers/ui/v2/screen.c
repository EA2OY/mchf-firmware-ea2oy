/* EA2OY fork - screen manager for UI v2. GPLv3. */
#include "screen.h"
#include <stddef.h>

#define SCREEN_TOUCH_SLOTS 26   /* FENIX: 14 screens register a handler; with 8 the main screen got none */

static const Screen* current_screen;

static struct {
    const Screen* screen;
    ScreenTouchFn fn;
} touch_handlers[SCREEN_TOUCH_SLOTS];

void Screen_Switch(const Screen* s)
{
    if (s == current_screen) {
        return;
    }
    if (current_screen && current_screen->exit) {
        current_screen->exit();
    }
    current_screen = s;
    if (current_screen) {
        if (current_screen->enter) {
            current_screen->enter();
        }
        if (current_screen->draw_full) {
            current_screen->draw_full();
        }
    }
}

const Screen* Screen_Current(void)
{
    return current_screen;
}

void Screen_Update(void)
{
    if (current_screen && current_screen->update) {
        current_screen->update();
    }
}

bool Screen_OnKey(uint8_t key, bool hold)
{
    if (current_screen && current_screen->on_key) {
        return current_screen->on_key(key, hold);
    }
    return false;
}

void Screen_OnEnc(uint8_t enc, int delta)
{
    if (current_screen && current_screen->on_enc) {
        current_screen->on_enc(enc, delta);
    }
}

void Screen_SetTouchHandler(const Screen* s, ScreenTouchFn fn)
{
    if (!s) {
        return;
    }
    int free_idx = -1;
    for (int i = 0; i < SCREEN_TOUCH_SLOTS; i++) {
        if (touch_handlers[i].screen == s) {
            if (fn) {
                touch_handlers[i].fn = fn;
            } else {
                touch_handlers[i].screen = NULL;
                touch_handlers[i].fn = NULL;
            }
            return;
        }
        if (touch_handlers[i].screen == NULL && free_idx < 0) {
            free_idx = i;
        }
    }
    if (fn && free_idx >= 0) {
        touch_handlers[free_idx].screen = s;
        touch_handlers[free_idx].fn = fn;
    }
}

bool Screen_OnTouch(int x, int y, bool hold)
{
    if (!current_screen) {
        return false;
    }
    for (int i = 0; i < SCREEN_TOUCH_SLOTS; i++) {
        if (touch_handlers[i].screen == current_screen && touch_handlers[i].fn) {
            return touch_handlers[i].fn(x, y, hold);
        }
    }
    return false;
}
