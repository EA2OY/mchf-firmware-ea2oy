/* EA2OY P8 test signal encoders (SSTV + WEFAX) and synthetic image. Original code, GPLv3. */
#ifndef ENC_H
#define ENC_H
#include <stddef.h>
#include <stdint.h>

typedef struct { int w, h; uint8_t* rgb; } img_t;   /* rgb: w*h*3 */

typedef struct {
    float*  s;
    size_t  n, cap;
    double  phase;
    double  t_end;      /* sender time already scheduled, seconds */
    double  dt;         /* sender seconds per receiver sample (clock error) */
    double  amp;
} enc_t;

void   enc_init(enc_t* e, double ppm, double amp);
void   enc_tone(enc_t* e, double hz, double ms);
void   enc_silence(enc_t* e, double ms);

img_t  img_synth(int w, int h);
void   img_free(img_t* im);

/* mode index follows Sstv_Mode_t (0..7); returns number of image rows (lines) in *rows */
void   enc_sstv(enc_t* e, int mode, const img_t* im, int with_vis);
void   enc_sstv_vis_only(enc_t* e, int mode);   /* VIS only, followed by 3 plain lines */
void   sstv_native_size(int mode, int* w, int* h);
double sstv_nominal_seconds(int mode);

/* WEFAX 120 LPM IOC 576, image is 1809 px wide; tone_ms = start/stop tone duration */
void   enc_wefax(enc_t* e, const img_t* im, int lpm, int phasing_lines, double tone_ms);
#endif
