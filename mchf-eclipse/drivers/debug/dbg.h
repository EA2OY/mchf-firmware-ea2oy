/* FENIX (EA2OY fork) - USB debug mode (text protocol on the CAT USB serial port).
 * Design and command list: FENIX-DEBUG.md in the project root. GPLv3. */
#ifndef FENIX_DBG_H
#define FENIX_DBG_H
#include <stdint.h>

#define FENIX_FW_VERSION   "Beta 2.7.11"
#define FENIX_DBG_PROTO    1

/* main loop */
void    Dbg_EarlyBoot(void);          /* very early: safe-boot flag from the previous run */
uint8_t Dbg_SafeBoot(void);           /* 1 = this boot runs with experimental features off */
void    Dbg_Poll(void);               /* once per main loop iteration (cheap when idle) */
uint8_t Dbg_Active(void);

/* CAT integration (cat_driver.c) */
void    Dbg_Enter(void);              /* CAT opcode 0xDB "FNX" or a typed "hello" */
uint8_t Dbg_CatOwnsPort(void);        /* 1 = debug session reads the CAT input buffer */

/* USB IRQ: emergency "!!" lines, answered from the interrupt even if the main loop hangs.
 * Returns 1 when the packet was consumed. */
uint8_t Dbg_UsbRxIsr(const uint8_t* buf, uint32_t len);

/* audio ISR hooks (uhsdr_hw_i2s.c); cheap when nothing is armed */
struct IqSampleTag;
void    Dbg_IsrIq48(void* iq_samples, uint32_t n);          /* IqSample_t[n], RX input at 48 kHz (generator + capture) */
void    Dbg_IsrIq96(const float* l, const float* r, uint32_t n);
void    Dbg_IsrAudioOut(const void* audio_samples, uint32_t n); /* AudioSample_t[n] */
extern volatile uint8_t g_dbg_isr_armed;                   /* any ISR hook active */

/* LCD spy (ui_lcd_hy28.c) for screenshots */
extern volatile uint8_t g_dbg_lcd_spy;
void    Dbg_LcdSpyWindow(uint16_t x, uint16_t w, uint16_t y, uint16_t h);
void    Dbg_LcdSpyPixels(const uint16_t* px, uint32_t len);
void    Dbg_LcdSpyColor(uint16_t c, uint32_t len);

#endif
