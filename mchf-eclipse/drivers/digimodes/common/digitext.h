/* EA2OY fork - ISR-safe text ring for decoders; drained by the UI in the main loop. GPLv3. */
#ifndef DIGITEXT_H
#define DIGITEXT_H
void DigiText_Put(char c);            /* safe from ISR */
int  DigiText_Get(char* buf, int max);/* main loop */
void DigiText_Clear(void);
#endif
