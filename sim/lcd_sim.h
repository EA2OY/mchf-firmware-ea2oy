/* EA2OY fork - PC simulator of the LCD (320x240 RGB565, no real hardware). GPLv3. */
#ifndef LCD_SIM_H
#define LCD_SIM_H
#include <stdint.h>
#define SIM_W 320
#define SIM_H 240
void  Sim_Clear(uint16_t c);
const uint16_t* Sim_Framebuffer(void);
int   Sim_WritePPM(const char* path);    /* 0 on success */
/* number of pixels the gfx layer pushed since Sim_ResetStats (for flicker/efficiency checks) */
unsigned long Sim_PixelsWritten(void);
void  Sim_ResetStats(void);
#endif
