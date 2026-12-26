/* EA2OY fork - FT8/FT4 RX engine: streaming waterfall, sliced candidate search and LDPC decode.
 * Based on kgoba/ft8_lib (MIT), see ft8lib/VENDOR.md.  GPLv3.
 *
 * Everything here runs in the cooperative main loop (Ftx_Step) except Ftx_IsrRx12k which only copies
 * samples into a 16 bit ring. All memory comes from the caller (Ftx_StartEx), no malloc. */
#include "ftx_internal.h"
#include "ft8lib/encode.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

ftx_ctx_t* g_ftx = 0;

/* configuration that survives Ftx_Start (compile time defaults, see ftx_internal.h) */
static int s_time_osr_ft8 = FTX_TIME_OSR_FT8;
static int s_freq_osr_ft8 = FTX_FREQ_OSR_FT8;
static int s_time_osr_ft4 = FTX_TIME_OSR_FT4;
static int s_freq_osr_ft4 = FTX_FREQ_OSR_FT4;
static int s_time_osr_ft2 = FTX_TIME_OSR_FT2;
static int s_freq_osr_ft2 = FTX_FREQ_OSR_FT2;
static float s_rx_scale = 32767.0f;
static bool s_fine = false;
static char s_my[16], s_dx[16];      /* known text for the second pass */
static bool s_known_new = true;
static uint32_t (*s_time_us_cb)(void) = 0;

enum { PH_CAPTURE = 0, PH_SEARCH = 1, PH_DECODE = 2 };
enum { DEC_START = 0, DEC_RUN = 1, DEC_FINISH = 2 };

/* ------------------------------------------------------------------------------------------ */
/* time source                                                                                 */
/* ------------------------------------------------------------------------------------------ */

#if defined(__arm__) && !defined(FTX_NO_DWT)
#define DWT_CTRL   (*(volatile uint32_t*)0xE0001000u)
#define DWT_CYCCNT (*(volatile uint32_t*)0xE0001004u)
#define DEMCR      (*(volatile uint32_t*)0xE000EDFCu)
static inline uint32_t tick_now(void)
{
    return s_time_us_cb ? s_time_us_cb() : DWT_CYCCNT;
}
static inline uint32_t ticks_per_us(void)
{
    return s_time_us_cb ? 1u : FTX_CPU_MHZ;
}
static void time_init(void)
{
    DEMCR |= (1u << 24);
    DWT_CTRL |= 1u;
}
#else
static inline uint32_t tick_now(void)
{
    return s_time_us_cb ? s_time_us_cb() : 0u;
}
static inline uint32_t ticks_per_us(void)
{
    return 1u;
}
static void time_init(void)
{
}
#endif

void Ftx_SetTimeSource(uint32_t (*now_us)(void))
{
    s_time_us_cb = now_us;
    if (g_ftx)
    {
        g_ftx->tpu = (int)ticks_per_us();
    }
}

/* ------------------------------------------------------------------------------------------ */
/* configuration / memory                                                                      */
/* ------------------------------------------------------------------------------------------ */

void Ftx_SetOsr(int time_osr, int freq_osr)
{
    if (time_osr < 1 || freq_osr < 1)
        return;
    s_time_osr_ft8 = s_time_osr_ft4 = s_time_osr_ft2 = time_osr;
    s_freq_osr_ft8 = s_freq_osr_ft4 = s_freq_osr_ft2 = freq_osr;
}

void Ftx_SetFine(bool on)
{
    s_fine = on;
}

void Ftx_SetKnown(const char* mycall, const char* dxcall)
{
    if (!mycall)
        mycall = "";
    if (!dxcall)
        dxcall = "";
    if (strncmp(s_my, mycall, sizeof(s_my) - 1u) || strncmp(s_dx, dxcall, sizeof(s_dx) - 1u))
    {
        strncpy(s_my, mycall, sizeof(s_my) - 1u);
        strncpy(s_dx, dxcall, sizeof(s_dx) - 1u);
        s_known_new = true;
    }
}

void Ftx_SetRxScale(float counts_per_unit)
{
    s_rx_scale = counts_per_unit;
    if (g_ftx)
        g_ftx->rx_scale = counts_per_unit;
}

typedef struct
{
    monitor_config_t mc;
    size_t wf, scratch, table;
    uint32_t ring_samples;
    uint32_t dw_bytes;
} ftx_plan_t;

static bool make_plan(ftx_proto_t p, ftx_plan_t* pl)
{
    pl->mc.f_min = FTX_F_MIN_HZ;
    pl->mc.f_max = FTX_F_MAX_HZ;
    pl->mc.sample_rate = FTX_RX_FS;
    pl->mc.time_osr = (p == FTX_FT2) ? s_time_osr_ft2 : (p == FTX_FT4) ? s_time_osr_ft4 : s_time_osr_ft8;
    pl->mc.freq_osr = (p == FTX_FT2) ? s_freq_osr_ft2 : (p == FTX_FT4) ? s_freq_osr_ft4 : s_freq_osr_ft8;
    pl->mc.pack4 = (p == FTX_FT8) && s_fine;
    if (pl->mc.pack4)
    {
        pl->mc.time_osr = 2;
        pl->mc.freq_osr = 1;
    }
    /* FT2 reuses the FT4 decode path (4-GFSK, Costas 4x4, LDPC 174/91, 87 data symbols);
       only the timing differs (symbol period 0.024 s, slot 3.75 s). */
    pl->mc.protocol = (p == FTX_FT8) ? FTX_PROTOCOL_FT8 : FTX_PROTOCOL_FT4;
    /* [EA2OY] FT2 timing override for the waterfall (monitor derives FT8/FT4 timing from
       the protocol otherwise; pl is not zero-initialized, so set both fields always) */
    pl->mc.symbol_period = (p == FTX_FT2) ? FT2_SYMBOL_PERIOD : 0.0f;
    pl->mc.slot_time = (p == FTX_FT2) ? FTX_CAPTURE_S_FT2 : (p == FTX_FT4) ? FTX_CAPTURE_S_FT4 : FTX_CAPTURE_S_FT8;
    if (!monitor_mem_size(&pl->mc, &pl->wf, &pl->scratch, &pl->table))
        return false;
    const float sp = (p == FTX_FT2) ? FT2_SYMBOL_PERIOD : (p == FTX_FT4) ? FT4_SYMBOL_PERIOD : FT8_SYMBOL_PERIOD;
    const uint32_t nfft = (uint32_t)((int)(FTX_RX_FS * sp) * pl->mc.freq_osr);
    uint32_t r = 256;
    while (r < 2 * nfft)
        r <<= 1;
    pl->ring_samples = r;
    pl->dw_bytes = (uint32_t)sizeof(ftx_decode_work_t);
    if (pl->scratch < pl->dw_bytes)
        pl->scratch = pl->dw_bytes;
    return true;
}

#define ALIGN8(x) (((x) + 7u) & ~7u)

/* items of the allocation plan */
typedef struct
{
    uint32_t size;
    void** target;
} item_t;

uint32_t Ftx_MemNeeded(ftx_proto_t p, uint32_t* waterfall_bytes)
{
    ftx_plan_t pl;
    if (!make_plan(p, &pl))
        return 0;
    if (waterfall_bytes)
        *waterfall_bytes = (uint32_t)pl.wf;
    uint32_t total = ALIGN8((uint32_t)sizeof(ftx_ctx_t)) + ALIGN8((uint32_t)pl.wf) + ALIGN8(pl.ring_samples * 2u) + ALIGN8((uint32_t)pl.scratch) + ALIGN8((uint32_t)pl.table);
    total += ALIGN8(FTX_MAX_CANDIDATES * (uint32_t)sizeof(ftx_candidate_t));
    total += 2u * ALIGN8(FTX_MAX_DECODES * (uint32_t)sizeof(ftx_decode_t));
    total += ALIGN8(FTX_MAX_DECODES * (uint32_t)sizeof(ftx_dedup_t));
    total += ALIGN8(FTX_HASH_ENTRIES * (uint32_t)sizeof(ftx_hash_entry_t));
    return total;
}

typedef struct
{
    uint8_t* p;
    uint32_t left;
} region_t;

static void* region_take(region_t* r, uint32_t n)
{
    n = ALIGN8(n);
    uintptr_t a = ((uintptr_t)r->p + 7u) & ~(uintptr_t)7u;
    uint32_t skip = (uint32_t)(a - (uintptr_t)r->p);
    if (r->left < n + skip)
        return 0;
    void* res = (void*)a;
    r->p = (uint8_t*)a + n;
    r->left -= n + skip;
    return res;
}

/* best fit: take from the region that leaves the least space */
static void* take_best(region_t* r, int nr, uint32_t n)
{
    int best = -1;
    uint32_t best_left = 0xFFFFFFFFu;
    for (int i = 0; i < nr; ++i)
    {
        if (!r[i].p)
            continue;
        uintptr_t a = ((uintptr_t)r[i].p + 7u) & ~(uintptr_t)7u;
        uint32_t skip = (uint32_t)(a - (uintptr_t)r[i].p);
        uint32_t need = ALIGN8(n) + skip;
        if (r[i].left >= need && r[i].left - need < best_left)
        {
            best = i;
            best_left = r[i].left - need;
        }
    }
    return best < 0 ? 0 : region_take(&r[best], n);
}

bool Ftx_StartEx(ftx_proto_t p, void* mem1, uint32_t bytes1, void* mem2, uint32_t bytes2)
{
    g_ftx = 0;
    ftx_plan_t pl;
    if (!make_plan(p, &pl))
        return false;

    region_t reg[2];
    reg[0].p = (uint8_t*)mem1;
    reg[0].left = mem1 ? bytes1 : 0;
    reg[1].p = (uint8_t*)mem2;
    reg[1].left = mem2 ? bytes2 : 0;

    /* biggest first */
    uint8_t* wf = (uint8_t*)take_best(reg, 2, (uint32_t)pl.wf);
    int16_t* ring = (int16_t*)take_best(reg, 2, pl.ring_samples * 2u);
    float* scratch = (float*)take_best(reg, 2, (uint32_t)pl.scratch);
    ftx_hash_entry_t* hash = (ftx_hash_entry_t*)take_best(reg, 2, FTX_HASH_ENTRIES * (uint32_t)sizeof(ftx_hash_entry_t));
    ftx_decode_t* res0 = (ftx_decode_t*)take_best(reg, 2, FTX_MAX_DECODES * (uint32_t)sizeof(ftx_decode_t));
    ftx_decode_t* res1 = (ftx_decode_t*)take_best(reg, 2, FTX_MAX_DECODES * (uint32_t)sizeof(ftx_decode_t));
    float* table = (float*)take_best(reg, 2, (uint32_t)pl.table);
    ftx_candidate_t* cands = (ftx_candidate_t*)take_best(reg, 2, FTX_MAX_CANDIDATES * (uint32_t)sizeof(ftx_candidate_t));
    ftx_dedup_t* dedup = (ftx_dedup_t*)take_best(reg, 2, FTX_MAX_DECODES * (uint32_t)sizeof(ftx_dedup_t));
    ftx_ctx_t* c = (ftx_ctx_t*)take_best(reg, 2, (uint32_t)sizeof(ftx_ctx_t));
    if (!wf || !ring || !scratch || !hash || !res0 || !res1 || !table || !cands || !dedup || !c)
        return false;

    memset(c, 0, sizeof(*c));
    c->proto = (uint8_t)p;
    c->lib_proto = pl.mc.protocol;
    c->time_osr = (uint8_t)pl.mc.time_osr;
    c->freq_osr = (uint8_t)pl.mc.freq_osr;
    c->fine = s_fine ? 1u : 0u;
    c->slot_used = 1u;
    s_known_new = true;
    c->rx_scale = s_rx_scale;
    c->ring = ring;
    c->ring_mask = pl.ring_samples - 1u;
    memset(ring, 0, pl.ring_samples * 2u);
    c->cands = cands;
    c->res_work = res0;
    c->res_pub = res1;
    c->dedup = dedup;
    c->hash = hash;
    c->dw = (ftx_decode_work_t*)scratch;
    c->slot_ms = (p == FTX_FT2) ? FTX_SLOT_MS_FT2 : (p == FTX_FT4) ? FTX_SLOT_MS_FT4 : FTX_SLOT_MS_FT8;
    c->tx_level = FTX_TX_LEVEL_DEFAULT;
    time_init();
    c->tpu = (int)ticks_per_us();

    if (!monitor_init(&c->mon, &pl.mc, wf, scratch, table))
        return false;
    c->block_size = c->mon.block_size;
    c->sub_size = c->mon.subblock_size;
    c->nfft = c->mon.nfft;
    c->wf_bytes = (int)pl.wf;
    ftx_hash_reset(c);
    ftx_tx_init(c);

    c->st.proto = (uint8_t)p;
    c->st.time_osr = c->time_osr;
    c->st.freq_osr = c->freq_osr;
    c->st.fine = c->fine;
    c->st.blocks_total = (uint16_t)c->mon.wf.max_blocks;
    c->st.waterfall_bytes = (uint32_t)pl.wf;
    c->st.mem_used = (bytes1 - reg[0].left) + (mem2 ? (bytes2 - reg[1].left) : 0u);
    c->state = FTX_ST_IDLE;
    c->st.state = FTX_ST_IDLE;
    g_ftx = c;
    return true;
}

void Ftx_Start(ftx_proto_t p, void* work_mem, uint32_t work_bytes)
{
    (void)Ftx_StartEx(p, work_mem, work_bytes, 0, 0);
}

void Ftx_Stop(void)
{
    ftx_ctx_t* c = g_ftx;
    if (c)
    {
        c->state = FTX_ST_STOPPED;
        c->st.state = FTX_ST_STOPPED;
        c->tx_state = 0;
    }
    g_ftx = 0;
}

/* ------------------------------------------------------------------------------------------ */
/* ISR side                                                                                    */
/* ------------------------------------------------------------------------------------------ */

void Ftx_IsrRx12k(const float* s, int n)
{
    ftx_ctx_t* c = g_ftx;
    if (!c)
        return;
    uint32_t pos = c->isr_total;
    const uint32_t mask = c->ring_mask;
    int16_t* ring = c->ring;
    const float k = c->rx_scale;
    for (int i = 0; i < n; ++i)
    {
        float v = s[i] * k;
        if (v > 32767.0f)
            v = 32767.0f;
        else if (v < -32767.0f)
            v = -32767.0f;
        ring[pos & mask] = (int16_t)v;
        ++pos;
    }
    c->isr_total = pos;
}

void Ftx_SlotStart(uint32_t slot_utc_s)
{
    ftx_ctx_t* c = g_ftx;
    if (!c)
        return;
    c->pend_utc = slot_utc_s;
    c->pend_pos = c->isr_total;
    c->pend_flag = 1;
    c->slot_parity = Ftx_SlotParity((ftx_proto_t)c->proto, slot_utc_s);
    c->slot_used = 0u;
    /* TX parity: a slot of the armed parity starts now */
    if (c->tx_state == 1 && c->slot_parity == c->tx_parity)
    {
        c->tx_state = 2;
    }
}

/* ------------------------------------------------------------------------------------------ */
/* result handling                                                                             */
/* ------------------------------------------------------------------------------------------ */

static float db_to_pow(float db)
{
    return expf(db * 0.230258509f);
}

/* Signal report: dB in 2500 Hz, the WSJT-X convention.
 * Signal = power in the transmitted tone and its two neighbours (a Hann bin triplet holds the same energy
 *          whatever the offset from the bin centre), averaged over the symbols, noise removed.
 * Noise  = lower quartile of the waterfall around the signal, converted to a mean. The quartile ignores the
 *          other stations, and unlike "the tone 4 bins above" it does not contain the signal's own leakage,
 *          which used to cap every strong report near 0 dB.
 * The offsets turn a bin into 2500 Hz (they depend on the bin width, so on the protocol) and were trimmed
 * with synthetic signals of known level: tests/p5/eval_snr.py. */
#ifndef FTX_SNR_OFFSET_FT8
#define FTX_SNR_OFFSET_FT8  (-26.0f)
#endif
#ifndef FTX_SNR_OFFSET_FT4
#define FTX_SNR_OFFSET_FT4  (-20.8f)
#endif
#ifndef FTX_SNR_OFFSET_FT2
#define FTX_SNR_OFFSET_FT2  (-17.8f)
#endif
#define FTX_SNR_HALF_SPAN   48            /* bins each side used for the noise floor */
#define FTX_SNR_Q25_TO_MEAN 3.4761f       /* 1 / -ln(0.75): quartile to mean of an exponential law */

/* mean noise power per bin around [bin_lo, bin_hi) */
static float noise_floor(const ftx_waterfall_t* wf, int bin_lo, int bin_hi)
{
    uint16_t hist[256];
    memset(hist, 0, sizeof(hist));
    int lo = bin_lo - FTX_SNR_HALF_SPAN, hi = bin_hi + FTX_SNR_HALF_SPAN;
    if (lo < 0)
        lo = 0;
    if (hi > wf->num_bins)
        hi = wf->num_bins;
    uint32_t n = 0;
    for (int b = wf->first_block; b < wf->num_blocks; ++b)
    {
        const int row = ftx_wf_row(wf, b, 0, 0);
        for (int i = lo; i < hi; ++i)
            ++hist[ftx_wf_get(wf, row, i)];
        n += (uint32_t)(hi - lo);
    }
    if (wf->row_mean)
    {
        /* 4 dB cells: each one stands for the 8 levels around it */
        uint32_t w = 0;
        uint16_t old[WF_PACK_STEP] = { 0 };
        for (int i = -WF_PACK_STEP / 2; i < 256; ++i)
        {
            const int in = i + WF_PACK_STEP / 2;
            const uint16_t v = (in < 256) ? hist[in] : 0u;
            w += v;
            w -= old[in & (WF_PACK_STEP - 1)];
            old[in & (WF_PACK_STEP - 1)] = v;
            if (i >= 0)
                hist[i] = (uint16_t)((w + WF_PACK_STEP / 2) / WF_PACK_STEP);
        }
    }
    uint32_t acc = 0;
    int q = 0;
    while (q < 255 && (acc += hist[q]) < (n + 3u) / 4u)
        ++q;
    return db_to_pow((float)q * 0.5f - 120.0f) * FTX_SNR_Q25_TO_MEAN;
}

static int estimate_snr(ftx_ctx_t* c, const ftx_candidate_t* cand, const ftx_message_t* msg)
{
    const ftx_waterfall_t* wf = &c->mon.wf;
    uint8_t tones[105];
    const int ft4 = (c->lib_proto == FTX_PROTOCOL_FT4);
    const int nn = ft4 ? FT4_NN : FT8_NN;
    if (ft4)
        ft4_encode(msg->payload, tones);
    else
        ft8_encode(msg->payload, tones);

    const float noise = noise_floor(wf, cand->freq_offset, cand->freq_offset + (ft4 ? 4 : 8));
    float sum = 0.0f;
    int cnt = 0;
    for (int k = ft4 ? 1 : 0; k < (ft4 ? nn - 1 : nn); ++k)
    {
        int block = cand->time_offset + k;
        if (block < wf->first_block || block >= wf->num_blocks)
            continue;
        const int row = ftx_wf_row(wf, block, cand->time_sub, cand->freq_sub);
        const int bin = cand->freq_offset + tones[k];
        for (int i = bin - 1; i <= bin + 1; ++i)
        {
            if (i >= 0 && i < wf->num_bins)
                sum += db_to_pow((float)ftx_wf_get(wf, row, i) * 0.5f - 120.0f) - noise;
        }
        ++cnt;
    }
    if (cnt < 8 || noise <= 0.0f)
        return -24;
    float ratio = sum / ((float)cnt * noise);
    if (ratio < 0.001f)
        ratio = 0.001f;
    float snr = 10.0f * log10f(ratio)
              + ((c->proto == FTX_FT2) ? FTX_SNR_OFFSET_FT2 : ft4 ? FTX_SNR_OFFSET_FT4 : FTX_SNR_OFFSET_FT8);
    if (snr < -24.0f)
        snr = -24.0f;
    if (snr > 40.0f)
        snr = 40.0f;
    return (int)(snr < 0.0f ? snr - 0.5f : snr + 0.5f);
}

static void record_result(ftx_ctx_t* c, const ftx_candidate_t* cand, const ftx_message_t* msg)
{
    if (c->n_work >= FTX_MAX_DECODES)
        return;
    /* duplicate check (same payload) */
    for (int i = 0; i < c->n_work; ++i)
    {
        if (c->dedup[i].hash == msg->hash && 0 == memcmp(c->dedup[i].payload, msg->payload, sizeof(msg->payload)))
            return;
    }

    ftx_decode_t* r = &c->res_work[c->n_work];
    ftx_message_offsets_t offsets;
    char text[FTX_MAX_MESSAGE_LENGTH];
    ftx_message_rc_t rc = ftx_message_decode(msg, (ftx_callsign_hash_interface_t*)&ftx_hash_if, text, &offsets);
    if (rc != FTX_MESSAGE_RC_OK)
    {
        /* keep the (CRC valid) message out of the list but remember it as seen */
        memcpy(c->dedup[c->n_work].payload, msg->payload, sizeof(msg->payload));
        c->dedup[c->n_work].hash = msg->hash;
        text[0] = '\0';
        return;
    }
    memcpy(c->dedup[c->n_work].payload, msg->payload, sizeof(msg->payload));
    c->dedup[c->n_work].hash = msg->hash;

    memset(r, 0, sizeof(*r));
    r->slot_utc_s = c->slot_utc;
    strncpy(r->text, text, sizeof(r->text) - 1);
    r->text[sizeof(r->text) - 1] = '\0';
    r->flags = (strchr(r->text, '<') != 0) ? FTX_DEC_FLAG_HASHED_CALL : 0;

    const float sp = c->mon.symbol_period;
    const ftx_waterfall_t* wf = &c->mon.wf;
    float freq = ((float)c->mon.min_bin + (float)cand->freq_offset + (float)cand->freq_sub / (float)wf->freq_osr) / sp;
    /* symbol 0 starts (nfft + block_size) / 2 samples before the end-centre of the analysis window */
    float start_samples = (float)(cand->time_offset * c->block_size + (cand->time_sub + 1) * c->sub_size) - 0.5f * (float)(c->nfft + c->block_size);
    float dt = start_samples / (float)FTX_RX_FS - 0.5f;
    r->freq_hz = (uint16_t)(freq + 0.5f);
    int dtc = (int)(dt * 100.0f + (dt < 0.0f ? -0.5f : 0.5f));
    if (dtc > 32767)
        dtc = 32767;
    if (dtc < -32768)
        dtc = -32768;
    r->dt_10ms = (int16_t)dtc;
    r->snr = (int8_t)estimate_snr(c, cand, msg);
    ++c->n_work;
}

/* A dozen rows of the waterfall are enough for a mean */
static void measure_levels(ftx_ctx_t* c)
{
    const ftx_waterfall_t* wf = &c->mon.wf;
    const int blocks = wf->num_blocks - wf->first_block;
    const int step = blocks > 12 ? blocks / 12 : 1;
    const float hz = 1.0f / c->mon.symbol_period;
    memset(c->level, 0, sizeof(c->level));
    int bin = 0;
    for (int cell = 0; cell < 54; ++cell)
    {
        uint32_t sum = 0, n = 0;
        for (; bin < wf->num_bins && (float)(c->mon.min_bin + bin) * hz < (float)(cell + 1) * 50.0f; ++bin)
        {
            for (int b = wf->first_block; b < wf->num_blocks; b += step)
            {
                sum += (uint32_t)ftx_wf_get(wf, ftx_wf_row(wf, b, 0, 0), bin);
                ++n;
            }
        }
        if (n)
            c->level[cell] = (uint8_t)(sum / n);
        else if (cell > 0 && bin < wf->num_bins && c->mon.min_bin * hz < cell * 50.0f)
            c->level[cell] = c->level[cell - 1];      /* FT2: a bin is almost as wide as a cell */
    }
}

void Ftx_Levels(uint8_t out[54])
{
    if (g_ftx)
        memcpy(out, g_ftx->level, 54);
    else
        memset(out, 0, 54);
}

static void finish_slot(ftx_ctx_t* c)
{
    measure_levels(c);
    memcpy(c->res_pub, c->res_work, sizeof(ftx_decode_t) * (size_t)c->n_work);
    c->n_pub = c->n_work;
    ftx_hash_cleanup(c, 10);
    c->st.decoded = (uint16_t)c->n_work;
    ++c->st.slots_done;
    c->st.decode_ms = (uint16_t)((c->isr_total - c->cap_end) / (FTX_RX_FS / 1000));
    c->state = FTX_ST_IDLE;
}

int Ftx_Decodes(ftx_decode_t* out, int max)
{
    ftx_ctx_t* c = g_ftx;
    if (!c || !out || max <= 0)
        return 0;
    int n = c->n_pub < max ? c->n_pub : max;
    memcpy(out, c->res_pub, sizeof(ftx_decode_t) * (size_t)n);
    return n;
}

/* ------------------------------------------------------------------------------------------ */
/* work units                                                                                  */
/* ------------------------------------------------------------------------------------------ */

static void begin_capture(ftx_ctx_t* c)
{
    uint32_t now_off = c->pend_pos - c->pend_pos; /* placeholder to keep types obvious */
    (void)now_off;
    if (s_dx[0])
        Ftx_HashAdd(s_dx);        /* so that messages that only carry its hash show it */
    c->slot_utc = c->pend_utc;
    c->slot_mark = c->pend_pos;
    /* samples of the slot already received -> start at the next block boundary */
    uint32_t elapsed = c->isr_total - c->slot_mark;
    uint32_t first = (elapsed + (uint32_t)c->block_size - 1u) / (uint32_t)c->block_size;
    if (elapsed <= (uint32_t)c->sub_size)
        first = 0;
    c->valid_from = c->slot_mark + first * (uint32_t)c->block_size;
    monitor_reset(&c->mon, (int)first);
    c->n_work = 0;
    c->n_cands = 0;
    c->cand_idx = 0;
    c->st.slot_utc_s = c->slot_utc;
    c->st.first_block = (uint16_t)first;
    c->st.blocks_done = (uint16_t)first;
    c->st.candidates = 0;
    c->st.cand_done = 0;
    c->st.decoded = 0;
    c->st.us_capture = c->st.us_search = c->st.us_decode = 0;
    c->state = FTX_ST_CAPTURE;
    if ((int)first >= c->mon.wf.max_blocks)
        c->state = FTX_ST_IDLE;
}

/* text with the known bits of the message: the first n and the message type */
static void add_known(ftx_ctx_t* c, const char* text, int n)
{
    uint8_t payload[FTX_PAYLOAD_LENGTH_BYTES];
    if (c->n_ap >= FTX_AP_MAX || !Ftx_PackMessage(text, payload) || ((payload[9] >> 3) & 7) != 1)
        return;                   /* not a standard message (long callsigns): its bits say something else */
    memset(&c->ap[c->n_ap], 0, sizeof(c->ap[0]));
    memcpy(c->ap[c->n_ap].bits, payload, 10);
    for (int i = 0; i < 77; ++i)
    {
        if (i < n || i >= 74)
            c->ap[c->n_ap].mask[i >> 3] |= (uint8_t)(0x80u >> (i & 7));
    }
    ++c->n_ap;
}

static void make_known(ftx_ctx_t* c)
{
    char t[40];
    s_known_new = false;
    c->n_ap = 0;
    if (s_my[0] && s_dx[0])
    {
        snprintf(t, sizeof(t), "%s %s RR73", s_my, s_dx);
        add_known(c, t, 58);
    }
    if (s_my[0])
    {
        snprintf(t, sizeof(t), "%s K1ABC FN42", s_my);
        add_known(c, t, 29);
    }
    add_known(c, "CQ K1ABC FN42", 29);
}

static void start_search(ftx_ctx_t* c)
{
    c->cap_end = c->isr_total;
    c->st.cut = 0u;
    if (c->mon.wf.num_blocks - c->mon.wf.first_block < c->mon.wf.max_blocks / 2)
    {
        /* our own transmission, or much too late: no message fits, and trying would delay the next slot */
        c->n_pub = 0;
        c->state = FTX_ST_IDLE;
        return;
    }
    if (c->fine && s_known_new)
        make_known(c);
    memset(c->cand_ok, 0, sizeof(c->cand_ok));
    c->ap_now = -1;
    ftx_search_init(&c->search, &c->mon.wf, FTX_MAX_CANDIDATES, c->cands, FTX_MIN_SCORE);
    c->state = FTX_ST_SEARCH;
}

/* returns false when nothing could be done (waiting for audio) */
static bool unit_capture(ftx_ctx_t* c)
{
    const int blk = c->mon.wf.num_blocks;
    if (blk >= c->mon.wf.max_blocks)
    {
        start_search(c);
        return true;
    }
    const uint32_t end = c->slot_mark + (uint32_t)blk * (uint32_t)c->block_size + (uint32_t)(c->mon.sub_idx + 1) * (uint32_t)c->sub_size;
    if ((int32_t)(c->isr_total - end) < 0)
        return false; /* audio not there yet */

    uint32_t need_from = end - (uint32_t)c->nfft;
    if ((int32_t)(need_from - c->valid_from) < 0)
        need_from = c->valid_from;
    if ((uint32_t)(c->isr_total - need_from) > c->ring_mask + 1u)
    {
        /* the ring was overwritten before we got to it: drop this slot */
        ++c->st.overruns;
        c->state = FTX_ST_IDLE;
        return true;
    }
    monitor_process_ring(&c->mon, c->ring, c->ring_mask, end, c->valid_from);
    c->st.blocks_done = (uint16_t)c->mon.wf.num_blocks;
    if (c->mon.wf.num_blocks >= c->mon.wf.max_blocks)
    {
        start_search(c);
    }
    return true;
}

static bool unit_search(ftx_ctx_t* c)
{
    if (ftx_search_step(&c->search, &c->mon.wf, 16))
    {
        c->n_cands = ftx_search_finish(&c->search);
        c->st.candidates = (uint16_t)c->n_cands;
        c->cand_idx = 0;
        c->dec_phase = DEC_START;
        c->state = FTX_ST_DECODE;
    }
    return true;
}

/* the other candidates at the same place are the same signal */
static void mark_done(ftx_ctx_t* c, const ftx_candidate_t* a)
{
    const int t = a->time_offset * c->time_osr + a->time_sub, f = a->freq_offset * c->freq_osr + a->freq_sub;
    for (int i = 0; i < c->n_cands; ++i)
    {
        const ftx_candidate_t* b = &c->cands[i];
        const int dt = b->time_offset * c->time_osr + b->time_sub - t, df = b->freq_offset * c->freq_osr + b->freq_sub - f;
        if (dt >= -c->time_osr && dt <= c->time_osr && df >= -c->freq_osr && df <= c->freq_osr)
            c->cand_ok[i >> 3] |= (uint8_t)(1u << (i & 7));
    }
}

/* returns true when the slot is complete */
static bool unit_decode(ftx_ctx_t* c)
{
    if (c->dec_phase == DEC_START)
    {
        while (c->ap_now >= 0 && c->cand_idx < c->n_cands && ((c->cand_ok[c->cand_idx >> 3] >> (c->cand_idx & 7)) & 1))
            ++c->cand_idx;
        if (c->cand_idx >= c->n_cands)
        {
            if (!c->fine || ++c->ap_now >= (int)c->n_ap)
            {
                finish_slot(c);
                return true;
            }
            c->cand_idx = 0;      /* once more with something known: the most precise first */
            return false;
        }
        if (c->ap_now < 0)
        {
            ftx_decode_start(c->dw, &c->mon.wf, &c->cands[c->cand_idx]);
            c->dw->bp.give_up = c->fine;
        }
        else
            ftx_decode_start_ap(c->dw, &c->mon.wf, &c->cands[c->cand_idx], c->ap[c->ap_now].bits, c->ap[c->ap_now].mask);
        c->dec_phase = DEC_RUN;
    }
    else if (c->dec_phase == DEC_RUN)
    {
        if (ftx_decode_run(c->dw, FTX_LDPC_ITERATIONS, 1))
            c->dec_phase = DEC_FINISH;
    }
    else
    {
        ftx_message_t msg;
        ftx_decode_status_t status;
        if (ftx_decode_finish(c->dw, &c->mon.wf, &msg, &status) &&
            (c->ap_now < 0 || ftx_decode_agrees(c->dw, c->ap[c->ap_now].mask)))
        {
            mark_done(c, &c->cands[c->cand_idx]);
            record_result(c, &c->cands[c->cand_idx], &msg);
        }
        ++c->cand_idx;
        c->st.cand_done = (uint16_t)c->cand_idx;
        c->st.decoded = (uint16_t)c->n_work;
        c->dec_phase = DEC_START;
    }
    return false;
}

#define LATE_MS(p) ((p) == FTX_FT8 ? FTX_LATE_MS_FT8 : (p) == FTX_FT4 ? FTX_LATE_MS_FT4 : FTX_LATE_MS_FT2)

uint8_t Ftx_State(void)
{
    return g_ftx ? g_ftx->state : (uint8_t)FTX_ST_STOPPED;
}

bool Ftx_RxPending(void)
{
    const ftx_ctx_t* c = g_ftx;
    return c && c->pend_flag && c->state >= FTX_ST_CAPTURE;
}

bool Ftx_Step(uint32_t budget_us)
{
    ftx_ctx_t* c = g_ftx;
    if (!c || c->state == FTX_ST_STOPPED)
        return false;
    const uint32_t tpu = (uint32_t)c->tpu;
    const uint32_t t0 = tick_now();
    bool slot_done = false;
    int units = 0;
    ++c->st.steps;

    for (;;)
    {
        /* slot boundary event */
        if (c->pend_flag)
        {
            if (c->state == FTX_ST_CAPTURE)
            {
                /* slot ended before the waterfall was full: decode what we have */
                start_search(c);
            }
            else if (c->state == FTX_ST_IDLE)
            {
                c->pend_flag = 0;
                begin_capture(c);
            }
            else if (c->isr_total - c->pend_pos > (uint32_t)LATE_MS(c->proto) * (FTX_RX_FS / 1000))
            {
                /* SEARCH / DECODE and the new slot is running: no more time for the old one */
                finish_slot(c);
                c->st.cut = 1u;
                slot_done = true;
                break;
            }
        }

        int phase;
        switch (c->state)
        {
        case FTX_ST_CAPTURE:
            phase = PH_CAPTURE;
            break;
        case FTX_ST_SEARCH:
            phase = PH_SEARCH;
            break;
        case FTX_ST_DECODE:
            phase = PH_DECODE;
            break;
        default:
            goto out;
        }

        const uint32_t used = (tick_now() - t0) / tpu;
        if (units > 0 && (budget_us == 0u || used + c->unit_est[phase] > budget_us))
            break;

        const uint32_t u0 = tick_now();
        bool progressed = true;
        if (phase == PH_CAPTURE)
            progressed = unit_capture(c);
        else if (phase == PH_SEARCH)
            progressed = unit_search(c);
        else if (unit_decode(c))
            slot_done = true;
        const uint32_t du = (tick_now() - u0) / tpu;
        ++units;
        if (progressed)
        {
            if (du > c->unit_est[phase])
                c->unit_est[phase] = du;
            if (du > c->st.us_unit_max[phase])
                c->st.us_unit_max[phase] = du;
            if (phase == PH_CAPTURE)
                c->st.us_capture += du;
            else if (phase == PH_SEARCH)
                c->st.us_search += du;
            else
                c->st.us_decode += du;
        }
        if (!progressed || slot_done)
            break;
    }
out:
    {
        const uint32_t total = (tick_now() - t0) / tpu;
        if (total > c->st.step_max_us)
            c->st.step_max_us = total;
        c->st.state = c->state;
    }
    return slot_done;
}

void Ftx_GetStats(ftx_stats_t* st)
{
    ftx_ctx_t* c = g_ftx;
    if (!st)
        return;
    if (!c)
    {
        memset(st, 0, sizeof(*st));
        return;
    }
    *st = c->st;
    st->state = c->state;
}

uint8_t Ftx_Progress(void)
{
    ftx_ctx_t* c = g_ftx;
    if (!c)
        return 0;
    int total = c->mon.wf.max_blocks;
    switch (c->state)
    {
    case FTX_ST_CAPTURE:
        return (uint8_t)((c->mon.wf.num_blocks * 60) / total);
    case FTX_ST_SEARCH:
        return 60;
    case FTX_ST_DECODE:
        return (uint8_t)(60 + (c->n_cands ? (c->cand_idx * 40) / c->n_cands : 40));
    default:
        return c->st.slots_done ? 100 : 0;
    }
}
