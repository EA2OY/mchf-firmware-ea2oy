/* EA2OY fork - WAV header + conversion of a recording to 12 kHz mono. Pure code, no radio. GPLv3. */
#ifndef VOICE_WAV_H
#define VOICE_WAV_H
#include <stdbool.h>
#include <stdint.h>

#define VW_RATE      12000u
#define VW_HALF      6                      /* the low pass spans +-6 samples of the slower of both rates */
#define VW_RES       32                     /* table points per sample */
#define VW_HIST      128u                   /* input samples kept, power of two; +-6 at 48 kHz are 49 */

typedef struct {
    uint32_t rate, data_off, data_len;
    uint16_t channels, bits;
} vw_info_t;

typedef enum { VW_OK = 0, VW_MORE, VW_BAD } vw_res_t;

#define VW_HEADER    44u
/* header of a 12 kHz mono 16 bit file */
void VoiceWav_Header(uint8_t h[VW_HEADER], uint32_t data_len);

/* Parses the first bytes of the file. VW_MORE: the "data" chunk starts after them, see *next_off
 * (offset of the next chunk header; call again with fresh = false and that part of the file). */
vw_res_t VoiceWav_Parse(const uint8_t* p, uint32_t n, uint32_t file_off, bool fresh, vw_info_t* w, uint32_t* next_off);

typedef struct {
    float    tab[VW_HALF * VW_RES + 2];
    float    hist[VW_HIST];
    uint32_t rate;
    uint32_t in_n;                          /* input samples pushed */
    int32_t  wait;                          /* time from the newest input sample to the next output, in units of
                                             * 1/12000 input samples (exact: no drift in long recordings) */
    float    scale;                         /* table points per input sample */
    int      half;                          /* reach of the filter in input samples */
    float    gain;
} vw_resamp_t;

void VoiceWav_ResampInit(vw_resamp_t* r, uint32_t rate);
/* Pushes one input sample; writes 0..2 output samples to out and returns how many. */
int  VoiceWav_Push(vw_resamp_t* r, float s, int16_t out[2]);
#endif
