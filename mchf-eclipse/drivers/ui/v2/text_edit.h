/* EA2OY fork - one-line text editor with the encoders, for short names. GPLv3. */
#ifndef TEXT_EDIT_H
#define TEXT_EDIT_H
#include <stdbool.h>
#include "screen.h"

#define TEXT_EDIT_MAX 12

/* Opens the editor. On GUARDAR calls done(text) (trailing blanks removed) and goes to return_to. done returns
 * false if the text is not valid: the editor stays open. slash_only: letters, digits and "/" only, no blanks. */
void TextEdit_Open(const char* title, const char* text, int max_len, bool slash_only,
                   bool (*done)(const char* text), const Screen* return_to);
void TextEdit_RegisterTouch(void);
#endif
