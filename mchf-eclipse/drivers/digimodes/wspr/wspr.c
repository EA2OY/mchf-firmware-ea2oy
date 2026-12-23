/* EA2OY fork - WSPR-2 encoder, 48 kHz 4-FSK TX generator & band-hopping scheduler. GPLv3. */
#include "wspr.h"
#include <string.h>

/* Official 162-bit WSPR-2 synchronization vector (K1JT). */
static const uint8_t wspr_sync[WSPR_SYMBOL_COUNT] = {
    1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0,
    1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0,
    0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 1, 1,
    0, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1, 1, 0, 1, 0,
    1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1,
    1, 0, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1,
    0, 0, 1, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1,
    1, 1, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 0,
    0, 0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0
};

static const int8_t wspr_valid_dbm[19] = {
    0, 3, 7, 10, 13, 17, 20, 23, 27, 30, 33, 37, 40, 43, 47, 50, 53, 57, 60
};

/* 257-entry quarter-wave sine table in [0..pi/2] (single-precision float, zero double). */
static const float wspr_qsin[257] = {
    0.000000000e+00f, 6.135884649e-03f, 1.227153829e-02f, 1.840672991e-02f,
    2.454122852e-02f, 3.067480318e-02f, 3.680722294e-02f, 4.293825693e-02f,
    4.906767433e-02f, 5.519524435e-02f, 6.132073630e-02f, 6.744391956e-02f,
    7.356456360e-02f, 7.968243797e-02f, 8.579731234e-02f, 9.190895650e-02f,
    9.801714033e-02f, 1.041216339e-01f, 1.102222073e-01f, 1.163186309e-01f,
    1.224106752e-01f, 1.284981108e-01f, 1.345807085e-01f, 1.406582393e-01f,
    1.467304745e-01f, 1.527971853e-01f, 1.588581433e-01f, 1.649131205e-01f,
    1.709618888e-01f, 1.770042204e-01f, 1.830398880e-01f, 1.890686641e-01f,
    1.950903220e-01f, 2.011046348e-01f, 2.071113762e-01f, 2.131103199e-01f,
    2.191012402e-01f, 2.250839114e-01f, 2.310581083e-01f, 2.370236060e-01f,
    2.429801799e-01f, 2.489276057e-01f, 2.548656596e-01f, 2.607941179e-01f,
    2.667127575e-01f, 2.726213554e-01f, 2.785196894e-01f, 2.844075372e-01f,
    2.902846773e-01f, 2.961508882e-01f, 3.020059493e-01f, 3.078496400e-01f,
    3.136817404e-01f, 3.195020308e-01f, 3.253102922e-01f, 3.311063058e-01f,
    3.368898534e-01f, 3.426607173e-01f, 3.484186802e-01f, 3.541635254e-01f,
    3.598950365e-01f, 3.656129978e-01f, 3.713171940e-01f, 3.770074102e-01f,
    3.826834324e-01f, 3.883450467e-01f, 3.939920401e-01f, 3.996241998e-01f,
    4.052413140e-01f, 4.108431711e-01f, 4.164295601e-01f, 4.220002708e-01f,
    4.275550934e-01f, 4.330938189e-01f, 4.386162385e-01f, 4.441221446e-01f,
    4.496113297e-01f, 4.550835871e-01f, 4.605387110e-01f, 4.659764958e-01f,
    4.713967368e-01f, 4.767992301e-01f, 4.821837721e-01f, 4.875501601e-01f,
    4.928981922e-01f, 4.982276670e-01f, 5.035383837e-01f, 5.088301425e-01f,
    5.141027442e-01f, 5.193559902e-01f, 5.245896827e-01f, 5.298036247e-01f,
    5.349976199e-01f, 5.401714727e-01f, 5.453249884e-01f, 5.504579729e-01f,
    5.555702330e-01f, 5.606615762e-01f, 5.657318108e-01f, 5.707807459e-01f,
    5.758081914e-01f, 5.808139581e-01f, 5.857978575e-01f, 5.907597019e-01f,
    5.956993045e-01f, 6.006164794e-01f, 6.055110414e-01f, 6.103828063e-01f,
    6.152315906e-01f, 6.200572118e-01f, 6.248594881e-01f, 6.296382389e-01f,
    6.343932842e-01f, 6.391244449e-01f, 6.438315429e-01f, 6.485144010e-01f,
    6.531728430e-01f, 6.578066933e-01f, 6.624157776e-01f, 6.669999223e-01f,
    6.715589548e-01f, 6.760927036e-01f, 6.806009978e-01f, 6.850836678e-01f,
    6.895405447e-01f, 6.939714609e-01f, 6.983762494e-01f, 7.027547445e-01f,
    7.071067812e-01f, 7.114321957e-01f, 7.157308253e-01f, 7.200025080e-01f,
    7.242470830e-01f, 7.284643904e-01f, 7.326542717e-01f, 7.368165689e-01f,
    7.409511254e-01f, 7.450577854e-01f, 7.491363945e-01f, 7.531867990e-01f,
    7.572088465e-01f, 7.612023855e-01f, 7.651672656e-01f, 7.691033376e-01f,
    7.730104534e-01f, 7.768884657e-01f, 7.807372286e-01f, 7.845565972e-01f,
    7.883464276e-01f, 7.921065773e-01f, 7.958369046e-01f, 7.995372691e-01f,
    8.032075315e-01f, 8.068475535e-01f, 8.104571983e-01f, 8.140363297e-01f,
    8.175848132e-01f, 8.211025150e-01f, 8.245893028e-01f, 8.280450453e-01f,
    8.314696123e-01f, 8.348628750e-01f, 8.382247056e-01f, 8.415549774e-01f,
    8.448535652e-01f, 8.481203448e-01f, 8.513551931e-01f, 8.545579884e-01f,
    8.577286100e-01f, 8.608669386e-01f, 8.639728561e-01f, 8.670462455e-01f,
    8.700869911e-01f, 8.730949784e-01f, 8.760700942e-01f, 8.790122264e-01f,
    8.819212643e-01f, 8.847970984e-01f, 8.876396204e-01f, 8.904487232e-01f,
    8.932243012e-01f, 8.959662498e-01f, 8.986744657e-01f, 9.013488470e-01f,
    9.039892931e-01f, 9.065957045e-01f, 9.091679831e-01f, 9.117060320e-01f,
    9.142097557e-01f, 9.166790599e-01f, 9.191138517e-01f, 9.215140393e-01f,
    9.238795325e-01f, 9.262102421e-01f, 9.285060805e-01f, 9.307669611e-01f,
    9.329927988e-01f, 9.351835099e-01f, 9.373390119e-01f, 9.394592236e-01f,
    9.415440652e-01f, 9.435934582e-01f, 9.456073254e-01f, 9.475855910e-01f,
    9.495281806e-01f, 9.514350210e-01f, 9.533060404e-01f, 9.551411683e-01f,
    9.569403357e-01f, 9.587034749e-01f, 9.604305194e-01f, 9.621214043e-01f,
    9.637760658e-01f, 9.653944417e-01f, 9.669764710e-01f, 9.685220943e-01f,
    9.700312532e-01f, 9.715038910e-01f, 9.729399522e-01f, 9.743393828e-01f,
    9.757021300e-01f, 9.770281427e-01f, 9.783173707e-01f, 9.795697657e-01f,
    9.807852804e-01f, 9.819638691e-01f, 9.831054874e-01f, 9.842100924e-01f,
    9.852776424e-01f, 9.863080972e-01f, 9.873014182e-01f, 9.882575677e-01f,
    9.891765100e-01f, 9.900582103e-01f, 9.909026354e-01f, 9.917097537e-01f,
    9.924795346e-01f, 9.932119492e-01f, 9.939069700e-01f, 9.945645707e-01f,
    9.951847267e-01f, 9.957674145e-01f, 9.963126122e-01f, 9.968202993e-01f,
    9.972904567e-01f, 9.977230666e-01f, 9.981181129e-01f, 9.984755806e-01f,
    9.987954562e-01f, 9.990777278e-01f, 9.993223846e-01f, 9.995294175e-01f,
    9.996988187e-01f, 9.998305818e-01f, 9.999247018e-01f, 9.999811753e-01f,
    1.000000000e+00f
};

static const uint32_t wspr_std_freqs[WSPR_STD_BAND_COUNT] = {
    1836600u,   /* 160m */
    3568600u,   /* 80m  */
    5287200u,   /* 60m  */
    7038600u,   /* 40m  */
    10138700u,  /* 30m  */
    14095600u,  /* 20m  */
    18104600u,  /* 17m  */
    21094600u,  /* 15m  */
    24924600u,  /* 12m  */
    28124600u,  /* 10m  */
    50293000u   /* 6m   */
};

static const char* const wspr_std_names[WSPR_STD_BAND_COUNT] = {
    "160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m"
};

/* ---------------------------------------------------------------- helpers */

static char to_upper(char c)
{
    if (c >= 'a' && c <= 'z') {
        return (char)(c - ('a' - 'A'));
    }
    return c;
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_alpha(char c) { return c >= 'A' && c <= 'Z'; }

static int char_code(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'A' && c <= 'Z') { return 10 + (c - 'A'); }
    if (c == ' ')             { return 36; }
    return -1;
}

static uint8_t parity32(uint32_t x)
{
    x ^= x >> 16;
    x ^= x >> 8;
    x ^= x >> 4;
    x &= 0x0Fu;
    return (uint8_t)((0x6996u >> x) & 1u);
}

static uint8_t bitrev8(uint8_t v)
{
    v = (uint8_t)(((v & 0xAAu) >> 1) | ((v & 0x55u) << 1));
    v = (uint8_t)(((v & 0xCCu) >> 2) | ((v & 0x33u) << 2));
    return (uint8_t)((v >> 4) | (v << 4));
}

/* Interpolated sine lookup over 32-bit phase [0 .. 2^32). */
static float sin_phase32(uint32_t phase)
{
    uint32_t quad = phase >> 30;
    uint32_t rem  = phase & 0x3FFFFFFFu;
    uint32_t idx  = rem >> 22;                       /* 0..255 */
    float    frac = (float)(rem & 0x3FFFFFu) * (1.0f / 4194304.0f);
    float s;
    if ((quad & 1u) == 0u) {
        s = wspr_qsin[idx] + frac * (wspr_qsin[idx + 1u] - wspr_qsin[idx]);
    } else {
        uint32_t ridx = 256u - idx;
        s = wspr_qsin[ridx] + frac * (wspr_qsin[ridx - 1u] - wspr_qsin[ridx]);
    }
    return (quad >= 2u) ? -s : s;
}

static float ramp_env(uint32_t pos, uint32_t len)
{
    if (len == 0u || pos >= len) {
        return 1.0f;
    }
    float p = ((float)pos * 256.0f) / (float)len;
    uint32_t idx = (uint32_t)p;
    if (idx >= 256u) {
        return 1.0f;
    }
    float frac = p - (float)idx;
    float s = wspr_qsin[idx] + frac * (wspr_qsin[idx + 1u] - wspr_qsin[idx]);
    return s * s;
}

/* ---------------------------------------------------------------- WSPR-2 encoder */

int Wspr_SnapDbm(int dbm)
{
    if (dbm <= 0) {
        return 0;
    }
    if (dbm >= 60) {
        return 60;
    }
    int best = wspr_valid_dbm[0];
    int best_err = 1000;
    for (int i = 0; i < 19; i++) {
        int v = wspr_valid_dbm[i];
        int err = dbm >= v ? (dbm - v) : (v - dbm);
        if (err <= best_err) {
            best_err = err;
            best = v;
        }
    }
    return best;
}

bool Wspr_PackMessage(const char* callsign, const char* grid4, int dbm, uint8_t packed7[7])
{
    if (!callsign || !grid4 || !packed7) {
        return false;
    }

    /* Strip surrounding spaces and uppercase callsign. */
    char raw[8];
    int nlen = 0;
    while (*callsign == ' ') {
        callsign++;
    }
    while (*callsign && *callsign != ' ' && nlen < 7) {
        raw[nlen++] = to_upper(*callsign++);
    }
    while (*callsign == ' ') {
        callsign++;
    }
    if (*callsign != '\0' || nlen < 3 || nlen > 6) {
        return false;
    }
    raw[nlen] = '\0';

    /* Normalize to 6 chars with the required digit at index 2. */
    char c[6] = { ' ', ' ', ' ', ' ', ' ', ' ' };
    if (nlen >= 3 && is_digit(raw[2])) {
        for (int i = 0; i < nlen; i++) {
            c[i] = raw[i];
        }
    } else if (is_digit(raw[1]) && nlen <= 5) {
        for (int i = 0; i < nlen; i++) {
            c[i + 1] = raw[i];
        }
    } else {
        return false;
    }

    int c0 = char_code(c[0]);
    int c1 = char_code(c[1]);
    int c2 = char_code(c[2]);
    if (c0 < 0 || c1 < 0 || c1 > 35 || c2 < 0 || c2 > 9) {
        return false;
    }
    for (int i = 3; i < 6; i++) {
        if (!is_alpha(c[i]) && c[i] != ' ') {
            return false;
        }
    }
    int c3 = char_code(c[3]) - 10;
    int c4 = char_code(c[4]) - 10;
    int c5 = char_code(c[5]) - 10;

    uint32_t n = (uint32_t)c0;
    n = n * 36u + (uint32_t)c1;
    n = n * 10u + (uint32_t)c2;
    n = n * 27u + (uint32_t)c3;
    n = n * 27u + (uint32_t)c4;
    n = n * 27u + (uint32_t)c5;

    /* Validate 4-char Maidenhead locator (accepts 6-char too, uses first 4). */
    char g0 = to_upper(grid4[0]);
    char g1 = to_upper(grid4[1]);
    char g2 = grid4[2];
    char g3 = grid4[3];
    if (g0 < 'A' || g0 > 'R' || g1 < 'A' || g1 > 'R' ||
        !is_digit(g2) || !is_digit(g3)) {
        return false;
    }

    uint32_t lon_bin = (uint32_t)(179 - 10 * (g0 - 'A') - (g2 - '0'));
    uint32_t lat_bin = (uint32_t)(10 * (g1 - 'A') + (g3 - '0'));
    uint32_t p = (uint32_t)Wspr_SnapDbm(dbm);
    uint32_t m = (lon_bin * 180u + lat_bin) * 128u + p + 64u;

    packed7[0] = (uint8_t)((n >> 20) & 0xFFu);
    packed7[1] = (uint8_t)((n >> 12) & 0xFFu);
    packed7[2] = (uint8_t)((n >> 4)  & 0xFFu);
    packed7[3] = (uint8_t)(((n & 0x0Fu) << 4) | ((m >> 18) & 0x0Fu));
    packed7[4] = (uint8_t)((m >> 10) & 0xFFu);
    packed7[5] = (uint8_t)((m >> 2)  & 0xFFu);
    packed7[6] = (uint8_t)((m & 0x03u) << 6);
    return true;
}

bool Wspr_Encode(const char* callsign, const char* grid4, int dbm,
                 uint8_t symbols[WSPR_SYMBOL_COUNT])
{
    if (!symbols) {
        return false;
    }
    uint8_t msg[11];
    memset(msg, 0, sizeof msg);
    if (!Wspr_PackMessage(callsign, grid4, dbm, msg)) {
        return false;
    }

    /* K=32 rate-1/2 convolutional encoder (81 input bits -> 162 channel bits). */
    uint8_t conv[WSPR_SYMBOL_COUNT];
    uint32_t reg = 0u;
    for (uint32_t i = 0u; i < 81u; i++) {
        uint32_t bit = (uint32_t)((msg[i >> 3] >> (7u - (i & 7u))) & 1u);
        reg = (reg << 1) | bit;
        conv[2u * i]      = parity32(reg & 0xF2D05351u);
        conv[2u * i + 1u] = parity32(reg & 0xE4613C47u);
    }

    /* Bit-reversal interleaver + merge with 162-bit sync vector. */
    uint8_t inter[WSPR_SYMBOL_COUNT];
    uint32_t p = 0u;
    for (uint32_t i = 0u; i < 256u; i++) {
        uint8_t j = bitrev8((uint8_t)i);
        if (j < WSPR_SYMBOL_COUNT) {
            inter[j] = conv[p++];
        }
    }

    for (uint32_t i = 0u; i < WSPR_SYMBOL_COUNT; i++) {
        symbols[i] = (uint8_t)(wspr_sync[i] + 2u * inter[i]);
    }
    return true;
}

/* ---------------------------------------------------------------- 48 kHz 4-FSK TX */

#define WSPR_RAMP_SAMPLES      480u    /* 10 ms raised-cosine key-up/down */
#define WSPR_ABORT_SAMPLES     240u    /* 5 ms abort ramp-down */
/* Exact phase increment per tone step: (12000/8192) * 2^32 / 48000 = 2^17 = 131072. */
#define WSPR_DPHI_TONE_STEP    131072u

enum {
    WSPR_TX_IDLE = 0,
    WSPR_TX_RUNNING,
    WSPR_TX_RAMPDOWN
};

static struct {
    uint8_t  state;
    uint8_t  symbols[WSPR_SYMBOL_COUNT];
    uint16_t audio_hz;
    int16_t  level;
    uint32_t delay_samples;
    uint32_t sym_idx;
    uint32_t sym_pos;
    uint32_t total_sample;
    uint32_t phase;
    uint32_t dphi_base;
    uint32_t abort_left;
    volatile uint8_t abort_req;
} tx;

void Wspr_TxInit(void)
{
    memset(&tx, 0, sizeof tx);
    tx.audio_hz = WSPR_DEFAULT_AUDIO_HZ;
    tx.level    = 16000;
}

void Wspr_TxSetLevel(int16_t peak)
{
    if (peak < 0) {
        peak = (int16_t)(-peak);
    }
    tx.level = peak;
}

bool Wspr_TxStart(const char* callsign, const char* grid4, int dbm,
                  uint16_t audio_hz, uint32_t delay_ms)
{
    if (tx.state != WSPR_TX_IDLE) {
        return false;
    }
    uint8_t syms[WSPR_SYMBOL_COUNT];
    if (!Wspr_Encode(callsign, grid4, dbm, syms)) {
        return false;
    }
    if (audio_hz < 200u) {
        audio_hz = 200u;
    } else if (audio_hz > 2500u) {
        audio_hz = 2500u;
    }
    if (tx.level == 0) {
        tx.level = 16000;
    }

    memcpy(tx.symbols, syms, sizeof syms);
    tx.audio_hz      = audio_hz;
    tx.delay_samples = delay_ms * (WSPR_TX_FS / 1000u);
    tx.sym_idx       = 0u;
    tx.sym_pos       = 0u;
    tx.total_sample  = 0u;
    tx.phase         = 0u;
    tx.abort_req     = 0u;
    tx.abort_left    = 0u;

    /* Tone 0 frequency = center_hz - 1.5 * spacing */
    float f0 = (float)audio_hz - 1.5f * WSPR_TONE_SPACING_HZ;
    tx.dphi_base = (uint32_t)(f0 * (4294967296.0f / (float)WSPR_TX_FS) + 0.5f);
    tx.state = WSPR_TX_RUNNING;
    return true;
}

void Wspr_TxAbort(void)
{
    if (tx.state == WSPR_TX_RUNNING) {
        tx.abort_req = 1u;
    }
}

void Wspr_TxKill(void)
{
    tx.state      = WSPR_TX_IDLE;
    tx.abort_req  = 0u;
    tx.abort_left = 0u;
}

bool Wspr_TxActive(void)
{
    return tx.state != WSPR_TX_IDLE;
}

uint16_t Wspr_TxAudioHz(void) { return tx.audio_hz; }

uint8_t Wspr_TxCurrentSymbol(void)
{
    return tx.sym_idx < WSPR_SYMBOL_COUNT ? (uint8_t)tx.sym_idx : (uint8_t)(WSPR_SYMBOL_COUNT - 1u);
}

uint8_t Wspr_TxProgressPct(void)
{
    if (tx.state == WSPR_TX_IDLE) {
        return 0u;
    }
    uint32_t pct = (tx.sym_idx * 100u) / WSPR_SYMBOL_COUNT;
    return pct > 100u ? 100u : (uint8_t)pct;
}

int16_t Wspr_IsrTxSample48k(void)
{
    uint8_t st = tx.state;
    if (st == WSPR_TX_IDLE) {
        return 0;
    }
    if (tx.abort_req && st == WSPR_TX_RUNNING) {
        tx.abort_req = 0u;
        if (tx.delay_samples > 0u) {
            tx.state = WSPR_TX_IDLE;
            return 0;
        }
        tx.abort_left = WSPR_ABORT_SAMPLES;
        tx.state = WSPR_TX_RAMPDOWN;
        st = WSPR_TX_RAMPDOWN;
    }

    if (st == WSPR_TX_RUNNING && tx.delay_samples > 0u) {
        --tx.delay_samples;
        return 0;
    }

    if (tx.sym_idx >= WSPR_SYMBOL_COUNT) {
        tx.state = WSPR_TX_IDLE;
        return 0;
    }

    uint32_t sym = tx.symbols[tx.sym_idx] & 3u;
    uint32_t dphi = tx.dphi_base + sym * WSPR_DPHI_TONE_STEP;
    float s = sin_phase32(tx.phase);
    tx.phase += dphi;

    const uint32_t total_len = WSPR_SYMBOL_COUNT * WSPR_SYMBOL_SAMPLES;
    float env = 1.0f;
    if (tx.total_sample < WSPR_RAMP_SAMPLES) {
        env = ramp_env(tx.total_sample, WSPR_RAMP_SAMPLES);
    } else if ((total_len - 1u - tx.total_sample) < WSPR_RAMP_SAMPLES) {
        env = ramp_env(total_len - 1u - tx.total_sample, WSPR_RAMP_SAMPLES);
    }

    if (st == WSPR_TX_RAMPDOWN) {
        if (tx.abort_left == 0u) {
            tx.state = WSPR_TX_IDLE;
            return 0;
        }
        --tx.abort_left;
        env *= ramp_env(tx.abort_left, WSPR_ABORT_SAMPLES);
        if (tx.abort_left == 0u) {
            tx.state = WSPR_TX_IDLE;
        }
    }

    ++tx.total_sample;
    if (++tx.sym_pos >= WSPR_SYMBOL_SAMPLES) {
        tx.sym_pos = 0u;
        ++tx.sym_idx;
        if (tx.sym_idx >= WSPR_SYMBOL_COUNT && tx.state == WSPR_TX_RUNNING) {
            tx.state = WSPR_TX_IDLE;
        }
    }

    float out = s * env * (float)tx.level;
    if (out > 32767.0f) {
        out = 32767.0f;
    } else if (out < -32767.0f) {
        out = -32767.0f;
    }
    return (int16_t)out;
}

/* ---------------------------------------------------------------- band-hopping scheduler */

uint32_t Wspr_StandardDialFreq(WsprStdBand band)
{
    if ((uint32_t)band >= WSPR_STD_BAND_COUNT) {
        return 0u;
    }
    return wspr_std_freqs[band];
}

const char* Wspr_StandardBandName(WsprStdBand band)
{
    if ((uint32_t)band >= WSPR_STD_BAND_COUNT) {
        return "?";
    }
    return wspr_std_names[band];
}

void Wspr_SchedInit(WsprSched* sc, const char* callsign, const char* grid4)
{
    if (!sc) {
        return;
    }
    memset(sc, 0, sizeof *sc);
    if (callsign) {
        strncpy(sc->callsign, callsign, sizeof(sc->callsign) - 1u);
    }
    if (grid4) {
        strncpy(sc->grid4, grid4, sizeof(sc->grid4) - 1u);
    }
    sc->rng_state = 0xA55A1234u;
}

bool Wspr_SchedAddHop(WsprSched* sc, uint32_t dial_freq_hz,
                      uint16_t audio_hz, int8_t dbm, uint8_t tx_pct)
{
    if (!sc || sc->nhops >= WSPR_MAX_HOPS || dial_freq_hz == 0u) {
        return false;
    }
    if (tx_pct > 100u) {
        tx_pct = 100u;
    }
    sc->hops[sc->nhops++] = (WsprHopEntry){
        .dial_freq_hz = dial_freq_hz,
        .audio_hz     = audio_hz ? audio_hz : WSPR_DEFAULT_AUDIO_HZ,
        .dbm          = (int8_t)Wspr_SnapDbm(dbm),
        .tx_pct       = tx_pct,
        .enabled      = true
    };
    return true;
}

void Wspr_SchedClearHops(WsprSched* sc)
{
    if (!sc) {
        return;
    }
    sc->nhops = 0u;
    sc->cur_hop = 0u;
}

void Wspr_SchedEnable(WsprSched* sc, bool enable)
{
    if (!sc) {
        return;
    }
    if (sc->enabled && !enable && Wspr_TxActive()) {
        Wspr_TxAbort();
    }
    sc->enabled = enable;
    if (!enable) {
        sc->has_slot = false;
        sc->slot_tx_planned = false;
        sc->slot_tx_started = false;
    }
}

static bool decide_tx_duty(WsprSched* sc, uint8_t pct)
{
    if (pct == 0u) {
        return false;
    }
    if (pct >= 100u) {
        return true;
    }
    /* Deterministic accumulator + slight LFSR jitter for even TX distribution. */
    sc->rng_state = sc->rng_state * 1664525u + 1013904223u;
    sc->duty_acc = (uint16_t)(sc->duty_acc + pct);
    if (sc->duty_acc >= 100u) {
        sc->duty_acc = (uint16_t)(sc->duty_acc - 100u);
        return true;
    }
    return false;
}

WsprSchedAction Wspr_SchedTick(WsprSched* sc, uint64_t utc_ms,
                               uint32_t* out_dial_freq_hz,
                               uint16_t* out_audio_hz,
                               int8_t*   out_dbm)
{
    if (!sc || !sc->enabled || sc->nhops == 0u) {
        return WSPR_SCHED_NONE;
    }

    uint64_t slot_idx = utc_ms / WSPR_SLOT_MS;
    uint32_t phase_ms = (uint32_t)(utc_ms % WSPR_SLOT_MS);

    /* Detect TX natural completion. */
    if (sc->slot_tx_started && !Wspr_TxActive()) {
        sc->slot_tx_started = false;
        return WSPR_SCHED_STOP_TX;
    }

    /* New even-minute slot boundary: advance to next enabled band hop. */
    if (!sc->has_slot || slot_idx != sc->last_slot) {
        if (sc->has_slot) {
            uint8_t next = (uint8_t)((sc->cur_hop + 1u) % sc->nhops);
            for (uint8_t k = 0u; k < sc->nhops; k++) {
                if (sc->hops[next].enabled) {
                    sc->cur_hop = next;
                    break;
                }
                next = (uint8_t)((next + 1u) % sc->nhops);
            }
        } else {
            for (uint8_t k = 0u; k < sc->nhops; k++) {
                if (sc->hops[k].enabled) {
                    sc->cur_hop = k;
                    break;
                }
            }
        }
        sc->has_slot = true;
        sc->last_slot = slot_idx;
        sc->slot_tx_started = false;

        const WsprHopEntry* h = &sc->hops[sc->cur_hop];
        sc->slot_tx_planned = h->enabled && (phase_ms < 2500u) && decide_tx_duty(sc, h->tx_pct);
        if (out_dial_freq_hz) { *out_dial_freq_hz = h->dial_freq_hz; }
        if (out_audio_hz)     { *out_audio_hz = h->audio_hz; }
        if (out_dbm)          { *out_dbm = h->dbm; }
        return WSPR_SCHED_TUNE_BAND;
    }

    const WsprHopEntry* h = &sc->hops[sc->cur_hop];
    if (sc->slot_tx_planned && !sc->slot_tx_started &&
        phase_ms >= WSPR_TX_DELAY_MS && phase_ms < 2500u) {
        if (Wspr_TxStart(sc->callsign, sc->grid4, h->dbm, h->audio_hz, 0u)) {
            sc->slot_tx_started = true;
            if (out_dial_freq_hz) { *out_dial_freq_hz = h->dial_freq_hz; }
            if (out_audio_hz)     { *out_audio_hz = h->audio_hz; }
            if (out_dbm)          { *out_dbm = h->dbm; }
            return WSPR_SCHED_START_TX;
        }
        sc->slot_tx_planned = false;
    }

    return WSPR_SCHED_NONE;
}
