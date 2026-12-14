/* EA2OY fork - reuse of the spectrum (sd) arrays as working memory for full-screen modes. GPLv3. */
#ifndef OVERLAY_H
#define OVERLAY_H
#include <stdint.h>
enum { OVL_NONE = 0, OVL_FTX, OVL_SSTV, OVL_WEFAX, OVL_TOOLS };
/* Stops spectrum feeding/drawing (fft_iq_len=0, waits !reading_ringbuffer) and returns the array area. */
void* Overlay_Acquire(uint8_t owner, uint32_t* bytes_out);
/* Releases and re-initialises the spectrum (UiSpectrum_Init). */
void  Overlay_Release(uint8_t owner);
/* Non-zero while an overlay owner holds the spectrum arrays. */
uint8_t Overlay_IsActive(void);
uint8_t Overlay_Owner(void);
/* Static SRAM block (~40 KB, NOT in .ccm) for FT8/FT4 waterfall/work region. */
void* Overlay_GetFtxSram(uint32_t* bytes_out);
#endif
