/* EA2OY fork - text editor with the encoders: short names and prepared texts. GPLv3. */
#ifndef TEXT_EDIT_H
#define TEXT_EDIT_H
#include <stdbool.h>
#include "screen.h"
#include "usb_kbd.h"

#define TEXT_EDIT_MAX  60
#define TEXT_EDIT_NAME 12      /* up to here one row of big boxes; longer texts, rows of 20 and more signs */

/* Opens the editor. On GUARDAR calls done(text) (trailing blanks removed) and goes to return_to. done returns
 * false if the text is not valid: the editor stays open. slash_only: letters, digits and "/" only, no blanks. */
void TextEdit_Open(const char* title, const char* text, int max_len, bool slash_only,
                   bool (*done)(const char* text), const Screen* return_to);
void TextEdit_RegisterTouch(void);

/* USB keyboard. OnUsbKey: false if the editor is not on the screen. TypeKey: the part any row of boxes shares:
 * writes, deletes and moves in buf (no blanks allowed: the caller filters k->ch). *fresh: the text is still the
 * one that was there, and the first character typed replaces it all */
bool TextEdit_OnUsbKey(const usbkbd_key_t* k);
bool TextEdit_TypeKey(char* buf, int len, int* cur, bool* fresh, const usbkbd_key_t* k, char ch);
#endif
