#ifndef STUB_AD_H
#define STUB_AD_H
#include <stdbool.h>
#define IQ_SAMPLE_RATE   48000u
#define MIC_GAIN_RESCALE 2
typedef struct { struct { bool squelched; } fm_conf; } stub_ads_t;
extern stub_ads_t ads;
#endif
