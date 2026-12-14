/* EA2OY fork - FT8/FT4 modem (wraps kgoba/ft8_lib, MIT). GPLv3. */
#ifndef FTX_H
#define FTX_H
#include <stdint.h>
#include <stdbool.h>

typedef enum { FTX_FT8 = 0, FTX_FT4 } ftx_proto_t;

typedef struct {
    uint32_t slot_utc_s;   /* UTC second at slot start */
    int8_t   snr;          /* dB */
    int16_t  dt_10ms;      /* time offset in 10 ms units */
    uint16_t freq_hz;      /* audio frequency */
    char     text[36];     /* decoded message, NUL terminated */
    uint8_t  flags;
} ftx_decode_t;

/* work_mem: caller-provided buffer (spectrum overlay + static block), no malloc. */
void    Ftx_Start(ftx_proto_t p, void* work_mem, uint32_t work_bytes);
void    Ftx_Stop(void);
void    Ftx_IsrRx12k(const float* s, int n);    /* ISR, 12 kHz audio, typically n = 8 */
bool    Ftx_Step(uint32_t budget_us);            /* main loop slice; true when a slot decode finished */
int     Ftx_Decodes(ftx_decode_t* out, int max);
bool    Ftx_QueueTx(const char* msg, uint16_t audio_hz, uint8_t parity);
int16_t Ftx_IsrTxSample48k(void);               /* ISR, TX audio at 48 kHz */

#endif
