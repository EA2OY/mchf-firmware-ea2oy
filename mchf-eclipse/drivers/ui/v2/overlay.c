/* EA2OY fork - spectrum (sd) array overlay & static SRAM block for full-screen modes. GPLv3. */
#include "uhsdr_board.h"
#include "ui_spectrum.h"
#include "overlay.h"
#include <stddef.h>
#include <string.h>

#define OVERLAY_SD_BYTES \
    ((uint32_t)(sizeof(((SpectrumDisplay*)0)->FFT_RingBuffer) \
              + sizeof(((SpectrumDisplay*)0)->FFT_Samples) \
              + sizeof(((SpectrumDisplay*)0)->FFT_MagData) \
              + sizeof(((SpectrumDisplay*)0)->FFT_AVGData) \
              + sizeof(((SpectrumDisplay*)0)->waterfall)))

#define OVERLAY_FTX_SRAM_BYTES (40u * 1024u)

/* Verify the 5 large arrays of sd are strictly contiguous and Slayout lies outside. */
_Static_assert((offsetof(SpectrumDisplay, waterfall)
                + sizeof(((SpectrumDisplay*)0)->waterfall)
                - offsetof(SpectrumDisplay, FFT_RingBuffer)) == OVERLAY_SD_BYTES,
               "sd overlay arrays must stay contiguous");
_Static_assert(offsetof(SpectrumDisplay, Slayout)
               >= (offsetof(SpectrumDisplay, FFT_RingBuffer) + OVERLAY_SD_BYTES),
               "sd.Slayout must stay outside overlay region");

/* Second region for FT8/FT4 (waterfall/work mem) in regular SRAM, NOT in .ccm. */
static uint8_t s_ftx_sram_block[OVERLAY_FTX_SRAM_BYTES] __attribute__((aligned(8), used));
static volatile uint8_t s_overlay_owner = OVL_NONE;

void* Overlay_Acquire(uint8_t owner, uint32_t* bytes_out)
{
    if (owner == OVL_NONE || (s_overlay_owner != OVL_NONE && s_overlay_owner != owner))
    {
        if (bytes_out)
        {
            *bytes_out = 0u;
        }
        return NULL;
    }

    if (s_overlay_owner == OVL_NONE)
    {
        s_overlay_owner = owner;
        sd.fft_iq_len = 0u;
        __DSB();
        while (sd.reading_ringbuffer)
        {
            __NOP();
        }
        sd.enabled = 0u;
        sd.state = 0u;
        sd.RedrawType = 0u;
    }

    if (bytes_out)
    {
        *bytes_out = OVERLAY_SD_BYTES;
    }
    return (void*)sd.FFT_RingBuffer;
}

void Overlay_Release(uint8_t owner)
{
    if (owner == OVL_NONE || s_overlay_owner != owner)
    {
        return;
    }

    memset((void*)sd.FFT_RingBuffer, 0, OVERLAY_SD_BYTES);
    s_overlay_owner = OVL_NONE;
    __DSB();
    UiSpectrum_Init();
}

uint8_t Overlay_IsActive(void)
{
    return (s_overlay_owner != OVL_NONE) ? 1u : 0u;
}

uint8_t Overlay_Owner(void)
{
    return s_overlay_owner;
}

void* Overlay_GetFtxSram(uint32_t* bytes_out)
{
    if (bytes_out)
    {
        *bytes_out = (uint32_t)sizeof(s_ftx_sram_block);
    }
    return (void*)s_ftx_sram_block;
}
