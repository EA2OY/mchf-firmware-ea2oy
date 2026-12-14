/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: t; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
**                                                                                 **
**                               mcHF QRP Transceiver                              **
**                             K Atanassov - M0NKA 2014                            **
**                                                                                 **
**---------------------------------------------------------------------------------**
**                                                                                 **
**  File name:                                                                     **
**  Description:                                                                   **
**  Last Modified:                                                                 **
**  Licence:		GNU GPLv3                                                      **
************************************************************************************/

// Common
#include "dbg.h"
#include "uhsdr_board_config.h"
#include "uhsdr_board.h"
#include "profiling.h"
#include "uhsdr_hw_i2s.h"

#include "audio_driver.h"
#include "instr.h"
#include "timesync.h"
#include "iq96.h"
#include <stdlib.h>
#ifdef bool
#undef bool
#endif

#ifdef UI_BRD_MCHF
#include "i2s.h"
#endif

#ifdef UI_BRD_OVI40
#include "sai.h"
#endif


typedef struct
{
    IqSample_t out[2*IQ_BLOCK_SIZE];
    IqSample_t in[2*IQ_BLOCK_SIZE];
} dma_iq_buffer_t;

typedef struct
{
    AudioSample_t out[2*AUDIO_BLOCK_SIZE];
    AudioSample_t in[2*AUDIO_BLOCK_SIZE];
} dma_audio_buffer_t;


// we do something tricky here:
// if we have a single codec both buffers are in fact the same, so we use a union
// if we have two codecs we use a struct hence two separate buffers

typedef
#if CODEC_NUM == 1
    union
#else
    struct
#endif
    {
        dma_iq_buffer_t iq_buf;
        dma_audio_buffer_t audio_buf;
    } I2S_DmaBuffers_t;

static __UHSDR_DMAMEM I2S_DmaBuffers_t dma;

/* FENIX: 96 kHz mode. The codec/I2S DMA runs on dma96 (64 frames per half-block, interrupt stays at
 * 1500 Hz); 'dma' above is then only a staging area with the 48 kHz blocks the DSP chain expects,
 * keeping the same union layout (single codec: audio and IQ share the buffers). */
typedef struct
{
    IqSample_t out[2*IQ96_BLOCK_IN];
    IqSample_t in[2*IQ96_BLOCK_IN];
} dma96_buffer_t;

typedef struct
{
    dma96_buffer_t dma;          // must be in normal SRAM (DMA cannot reach CCM): malloc'ed
    Iq96Decim      dec_l, dec_r;
    Iq96Interp     int_l, int_r;
} Iq96Ctx_t;

static Iq96Ctx_t* s96;           // allocated only when 96 kHz mode is selected (48 kHz costs no RAM)

uint8_t UhsdrHwI2s_Alloc96k(void)
{
    if (s96 == NULL)
    {
        s96 = (Iq96Ctx_t*)malloc(sizeof(Iq96Ctx_t));
        if (s96 != NULL)
        {
            memset(s96, 0, sizeof(*s96));
        }
    }
    return s96 != NULL ? 1 : 0;
}

void UhsdrHwI2s_Codec_ClearTxDmaBuffer()
{
    memset((void*)&dma.iq_buf.out, 0, sizeof(dma.iq_buf.out));
    if (Iq96_Active())
    {
        memset((void*)&s96->dma.out, 0, sizeof(s96->dma.out));
        Iq96_InterpInit(&s96->int_l);
        Iq96_InterpInit(&s96->int_r);
    }
}

static inline iq_data_t Iq96_ToSample(float v)
{
    // saturate: interpolation overshoot must clip cleanly, never wrap around
    if (v >  2147483520.0f) { v =  2147483520.0f; }
    if (v < -2147483520.0f) { v = -2147483520.0f; }
#if defined(USE_32_IQ_BITS)
    return (iq_data_t)I2S_correctHalfWord((int32_t)v);
#else
    return (iq_data_t)(int32_t)v;
#endif
}

static inline float Iq96_FromSample(iq_data_t s)
{
#if defined(USE_32_IQ_BITS)
    return (float)I2S_correctHalfWord((int32_t)s);
#else
    return (float)s;
#endif
}

/* 96 kHz half-block: decimate the input into the 48 kHz staging buffer, feed the scope with the
 * full-rate data, run the normal DSP callback, interpolate its output back to 96 kHz. */
static void Iq96_HandleBlock(uint16_t which, AudioSample_t* audio, IqSample_t* iq, AudioSample_t* audioDst, uint16_t offset)
{
    const uint16_t off96 = which == 0 ? IQ96_BLOCK_IN : 0;
    float a[IQ96_BLOCK_IN], b[IQ96_BLOCK_IN], o[IQ96_BLOCK_OUT];

    IqSample_t* src = &s96->dma.in[off96];
    for (uint32_t i = 0; i < IQ96_BLOCK_IN; i++)
    {
        a[i] = Iq96_FromSample(src[i].l);
        b[i] = Iq96_FromSample(src[i].r);
    }

    IqSample_t* stage_in = &dma.iq_buf.in[offset];
    if (g_dbg_isr_armed && ts.txrx_mode == TRX_MODE_RX) { Dbg_IsrIq96(a, b, IQ96_BLOCK_IN); }
    Iq96_Decimate(&s96->dec_l, a, o);
    for (uint32_t i = 0; i < IQ96_BLOCK_OUT; i++) { stage_in[i].l = Iq96_ToSample(o[i]); }
    Iq96_Decimate(&s96->dec_r, b, o);
    for (uint32_t i = 0; i < IQ96_BLOCK_OUT; i++) { stage_in[i].r = Iq96_ToSample(o[i]); }

    if (ts.txrx_mode == TRX_MODE_RX)
    {
        AudioDriver_SpectrumFeed96k(a, b, IQ96_BLOCK_IN);   // scales + IQ-corrects in place
        if (g_dbg_isr_armed) { Dbg_IsrIq48(stage_in, IQ96_BLOCK_OUT); }
    }

    AudioDriver_I2SCallback(audio, iq, audioDst, IQ_BLOCK_SIZE);
    if (g_dbg_isr_armed) { Dbg_IsrAudioOut(audioDst, IQ_BLOCK_SIZE); }

    IqSample_t* stage_out = &dma.iq_buf.out[offset];
    IqSample_t* dst = &s96->dma.out[off96];
    for (uint32_t i = 0; i < IQ96_BLOCK_OUT; i++) { o[i] = Iq96_FromSample(stage_out[i].l); }
    Iq96_Interpolate(&s96->int_l, o, a);
    for (uint32_t i = 0; i < IQ96_BLOCK_OUT; i++) { o[i] = Iq96_FromSample(stage_out[i].r); }
    Iq96_Interpolate(&s96->int_r, o, b);
    for (uint32_t i = 0; i < IQ96_BLOCK_IN; i++)
    {
        dst[i].l = Iq96_ToSample(a[i]);
        dst[i].r = Iq96_ToSample(b[i]);
    }
}

// #define PROFILE_APP
static void MchfHw_Codec_HandleBlock(uint16_t which)
{
#ifdef PROFILE_EVENTS
    // we stop during interrupt
    // at the end we start again
#ifdef PROFILE_APP
    profileCycleCount_stop();
#else
    profileTimedEventStart(ProfileAudioInterrupt);
#endif
#endif

#ifdef EXEC_PROFILING
    // Profiling pin (high level)
    GPIOE->BSRRL = GPIO_Pin_10;
#endif

    Instr_IsrEnter();
    ts.audio_int_counter++;   // generating a time base for encoder handling
    Timesync_IsrFrames(IQ_BLOCK_SIZE);

    // Transfer complete interrupt
    // Point to 2nd half of buffers
    const size_t sz = IQ_BLOCK_SIZE;
    const uint16_t offset = which == 0?sz:0;

    AudioSample_t *audio;
    IqSample_t    *iq;

    if (ts.txrx_mode != TRX_MODE_TX)
    {
        iq = &dma.iq_buf.in[offset];
        audio = &dma.audio_buf.out[offset];
    }
    else
    {
        audio = &dma.audio_buf.in[offset];
        iq = &dma.iq_buf.out[offset];
    }

    AudioSample_t *audioDst = &dma.audio_buf.out[offset];

    // Handle
    if (Iq96_Active())
    {
        Iq96_HandleBlock(which, audio, iq, audioDst, offset);
    }
    else
    {
        if (g_dbg_isr_armed && ts.txrx_mode != TRX_MODE_TX) { Dbg_IsrIq48(iq, sz); }
        AudioDriver_I2SCallback(audio, iq, audioDst, sz);
        if (g_dbg_isr_armed) { Dbg_IsrAudioOut(audioDst, sz); }
    }
    Instr_IsrExit();

#ifdef EXEC_PROFILING
    // Profiling pin (low level)
    GPIOE->BSRRH = GPIO_Pin_10;
#endif
#ifdef PROFILE_EVENTS
    // we stopped during interrupt
    // now we start again
#ifdef PROFILE_APP
    profileCycleCount_start();
#else
    profileTimedEventStop(ProfileAudioInterrupt);
#endif
#endif
}

#ifdef UI_BRD_MCHF
/**
 * @brief HAL Handler for Codec DMA Interrupt
 */
void HAL_I2S_RxCpltCallback(I2S_HandleTypeDef *hi2s)
{
    MchfHw_Codec_HandleBlock(0);
}

/**
 * @brief HAL Handler for Codec DMA Interrupt
 */
void HAL_I2S_RxHalfCpltCallback(I2S_HandleTypeDef *hi2s)
{
    MchfHw_Codec_HandleBlock(1);
}
#endif

#ifdef UI_BRD_OVI40
void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *hi2s)
{
    if (hi2s == &hsai_BlockA2)
    {
        MchfHw_Codec_HandleBlock(0);
    }
}




void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef *hi2s)
{
    if (hi2s == &hsai_BlockA2)
    {
        MchfHw_Codec_HandleBlock(1);
    }
}
#endif

#if defined(UI_BRD_OVI40)
static void UhsdrHWI2s_Sai32Bits(SAI_HandleTypeDef* hsai)
{
    hsai->hdmarx->Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    hsai->hdmarx->Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
    HAL_DMA_Init(hsai->hdmarx);

    HAL_SAI_InitProtocol(hsai, SAI_I2S_STANDARD, SAI_PROTOCOL_DATASIZE_32BIT, 2);
}
#endif

static void UhsdrHwI2s_SetBitWidth()
{
#if defined(UI_BRD_MCHF)
    // FENIX: hardware sample rate (the codec is set to the same rate by Codec_Reset)
    hi2s3.Init.AudioFreq = Iq96_Active() ? I2S_AUDIOFREQ_96K : I2S_AUDIOFREQ_48K;
    #if !defined(USE_32_IQ_BITS)
    HAL_I2S_Init(&hi2s3);
    #endif
#endif
#if defined(USE_32_IQ_BITS)
    #if defined(UI_BRD_MCHF)
    hi2s3.Init.DataFormat = I2S_DATAFORMAT_32B;
    HAL_I2S_Init(&hi2s3);

    #endif
    #if defined(UI_BRD_OVI40)
    UhsdrHWI2s_Sai32Bits(&hsai_BlockA2);
    UhsdrHWI2s_Sai32Bits(&hsai_BlockB2);
    #endif
#endif

#if defined(USE_32_AUDIO_BITS)
    #if defined(UI_BRD_OVI40)
    UhsdrHWI2s_Sai32Bits(&hsai_BlockA1);
    UhsdrHWI2s_Sai32Bits(&hsai_BlockB1);
    #endif
#endif
}



void UhsdrHwI2s_Codec_StartDMA()
{
    UhsdrHwI2s_SetBitWidth();

#ifdef UI_BRD_MCHF
    if (Iq96_Active())
    {
        Iq96_DecimInit(&s96->dec_l);
        Iq96_DecimInit(&s96->dec_r);
        Iq96_InterpInit(&s96->int_l);
        Iq96_InterpInit(&s96->int_r);
        memset((void*)&s96->dma, 0, sizeof(s96->dma));
        HAL_I2SEx_TransmitReceive_DMA(&hi2s3,(uint16_t*)s96->dma.out,(uint16_t*)s96->dma.in,sizeof(s96->dma.in)/sizeof(s96->dma.in[0].l));
    }
    else
    {
        HAL_I2SEx_TransmitReceive_DMA(&hi2s3,(uint16_t*)dma.iq_buf.out,(uint16_t*)dma.iq_buf.in,sizeof(dma.iq_buf.in)/sizeof(dma.iq_buf.in[0].l));
    }
#endif
#ifdef UI_BRD_OVI40
    // we clean the buffers since we don't know if we are in a "cleaned" memory segement
    memset((void*)&dma.audio_buf,0,sizeof(dma.audio_buf));
    memset((void*)&dma.iq_buf,0,sizeof(dma.iq_buf));

    HAL_SAI_Receive_DMA(&hsai_BlockA1,(uint8_t*)dma.audio_buf.in,sizeof(dma.audio_buf.in)/sizeof(dma.audio_buf.in[0].l));
    HAL_SAI_Transmit_DMA(&hsai_BlockB1,(uint8_t*)dma.audio_buf.out,sizeof(dma.audio_buf.out)/sizeof(dma.audio_buf.out[0].l));

    HAL_SAI_Receive_DMA(&hsai_BlockA2,(uint8_t*)dma.iq_buf.in,sizeof(dma.iq_buf.in)/sizeof(dma.iq_buf.in[0].l));
    HAL_SAI_Transmit_DMA(&hsai_BlockB2,(uint8_t*)dma.iq_buf.out,sizeof(dma.iq_buf.out)/sizeof(dma.iq_buf.out[0].l));

#endif
}


void UhsdrHwI2s_Codec_StopDMA(void)
{
#ifdef UI_BRD_MCHF
    HAL_I2S_DMAStop(&hi2s3);
#endif
#ifdef UI_BRD_OVI40
    HAL_SAI_DMAStop(&hsai_BlockA1);
    HAL_SAI_DMAStop(&hsai_BlockB1);
    HAL_SAI_DMAStop(&hsai_BlockA2);
    HAL_SAI_DMAStop(&hsai_BlockB2);
#endif
}
