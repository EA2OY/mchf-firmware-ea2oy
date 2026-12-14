/* EA2OY fork - CW / QRSS / FSKCW beacon encoder & timing generator. GPLv3. */
#include "beacon.h"
#include <string.h>

typedef struct {
    char        ch;
    const char* pat;
} MorseEntry;

static const MorseEntry morse_table[] = {
    { 'A', ".-" },    { 'B', "-..." },  { 'C', "-.-." },  { 'D', "-.." },
    { 'E', "." },     { 'F', "..-." },  { 'G', "--." },   { 'H', "...." },
    { 'I', ".." },    { 'J', ".---" },  { 'K', "-.-" },   { 'L', ".-.." },
    { 'M', "--" },    { 'N', "-." },    { 'O', "---" },   { 'P', ".--." },
    { 'Q', "--.-" },  { 'R', ".-." },   { 'S', "..." },   { 'T', "-" },
    { 'U', "..-" },   { 'V', "...-" },  { 'W', ".--" },   { 'X', "-..-" },
    { 'Y', "-.--" },  { 'Z', "--.." },
    { '0', "-----" }, { '1', ".----" }, { '2', "..---" }, { '3', "...--" },
    { '4', "....-" }, { '5', "....." }, { '6', "-...." }, { '7', "--..." },
    { '8', "---.." }, { '9', "----." },
    { '/', "-..-." }, { '?', "..--.." },{ '.', ".-.-.-" },{ ',', "--..--" },
    { '-', "-....-" },{ '+', ".-.-." }, { '=', "-...-" }, { '@', ".--.-." }
};

/* 257-entry quarter-wave sine table (single-precision float). */
static const float bcn_qsin[257] = {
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

#define BCN_RAMP_SAMPLES 240u  /* 5 ms envelope edge at 48 kHz */

static struct {
    bool     active;
    BeaconCfg cfg;
    uint32_t unit_ms;
    uint8_t  char_idx;
    uint8_t  elem_idx;
    const char* cur_pat;
    bool     key_down;
    bool     in_wait;         /* waiting for repeat_sec period */
    uint32_t seg_rem_ms;
    uint32_t cycle_ms;        /* elapsed ms since start of current message */
    uint32_t phase;
    uint32_t sample_in_ms;    /* 0..47 sub-ms counter for 48 kHz ISR */
    float    env;             /* 0..1 OOK envelope */
} bcn;

static char to_upper(char c)
{
    if (c >= 'a' && c <= 'z') {
        return (char)(c - ('a' - 'A'));
    }
    return c;
}

static float sin_phase32(uint32_t phase)
{
    uint32_t quad = phase >> 30;
    uint32_t rem  = phase & 0x3FFFFFFFu;
    uint32_t idx  = rem >> 22;
    float    frac = (float)(rem & 0x3FFFFFu) * (1.0f / 4194304.0f);
    float s;
    if ((quad & 1u) == 0u) {
        s = bcn_qsin[idx] + frac * (bcn_qsin[idx + 1u] - bcn_qsin[idx]);
    } else {
        uint32_t ridx = 256u - idx;
        s = bcn_qsin[ridx] + frac * (bcn_qsin[ridx - 1u] - bcn_qsin[ridx]);
    }
    return (quad >= 2u) ? -s : s;
}

const char* Beacon_MorsePattern(char ch)
{
    ch = to_upper(ch);
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(morse_table) / sizeof(morse_table[0])); i++) {
        if (morse_table[i].ch == ch) {
            return morse_table[i].pat;
        }
    }
    return NULL;
}

void Beacon_InitDefaults(BeaconCfg* cfg)
{
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof *cfg);
    cfg->mode         = BEACON_MODE_CW;
    strcpy(cfg->text, "VVV DE EA2OY/B");
    cfg->wpm          = 12u;
    cfg->qrss_dot_ms  = 3000u;
    cfg->fsk_shift_hz = 5.0f;
    cfg->audio_hz     = 700u;
    cfg->repeat_sec   = 0u;
    cfg->tx_level     = 16000;
}

static uint32_t compute_unit_ms(const BeaconCfg* cfg)
{
    if (cfg->mode == BEACON_MODE_CW) {
        uint8_t wpm = cfg->wpm;
        if (wpm < 5u)  { wpm = 5u; }
        if (wpm > 40u) { wpm = 40u; }
        return 1200u / (uint32_t)wpm;
    }
    uint16_t d = cfg->qrss_dot_ms;
    if (d < 100u) { d = 100u; }
    return (uint32_t)d;
}

static void start_char(uint8_t idx)
{
    while (bcn.cfg.text[idx] != '\0') {
        char ch = bcn.cfg.text[idx];
        if (ch == ' ') {
            /* Word space: 7 units total (if preceded by a char, 3 already waited -> +4, else 7). */
            uint32_t units = (idx > 0u && bcn.cfg.text[idx - 1u] != ' ') ? 4u : 7u;
            bcn.char_idx   = idx;
            bcn.elem_idx   = 0u;
            bcn.cur_pat    = NULL;
            bcn.key_down   = false;
            bcn.seg_rem_ms = units * bcn.unit_ms;
            return;
        }
        const char* pat = Beacon_MorsePattern(ch);
        if (pat && pat[0]) {
            bcn.char_idx   = idx;
            bcn.elem_idx   = 0u;
            bcn.cur_pat    = pat;
            bcn.key_down   = true;
            uint32_t units = (pat[0] == '-') ? 3u : 1u;
            bcn.seg_rem_ms = units * bcn.unit_ms;
            return;
        }
        idx++;
    }

    /* End of message: 7-unit inter-message pause (3-unit inter-char already applied -> +4, or 7). */
    bcn.char_idx = idx;
    bcn.cur_pat  = NULL;
    bcn.key_down = false;
    if (bcn.cfg.repeat_sec > 0u) {
        uint32_t target_ms = (uint32_t)bcn.cfg.repeat_sec * 1000u;
        if (target_ms > bcn.cycle_ms) {
            bcn.in_wait    = true;
            bcn.seg_rem_ms = target_ms - bcn.cycle_ms;
            return;
        }
    }
    bcn.in_wait    = true;
    bcn.seg_rem_ms = 7u * bcn.unit_ms;
}

static void advance_segment(void)
{
    if (bcn.in_wait) {
        /* Restart message from the beginning. */
        bcn.in_wait  = false;
        bcn.cycle_ms = 0u;
        start_char(0u);
        return;
    }

    if (bcn.cur_pat == NULL) {
        /* Finished a word space -> move to next char. */
        start_char((uint8_t)(bcn.char_idx + 1u));
        return;
    }

    if (bcn.key_down) {
        /* Just finished a dit/dah mark. Enter space after element. */
        bcn.key_down = false;
        if (bcn.cur_pat[bcn.elem_idx + 1u] != '\0') {
            /* Intra-character space: 1 unit. */
            bcn.elem_idx++;
            bcn.seg_rem_ms = bcn.unit_ms;
        } else {
            /* End of character: 3 units (or wait if last char in message). */
            bcn.elem_idx++;
            if (bcn.cfg.text[bcn.char_idx + 1u] == '\0') {
                start_char((uint8_t)(bcn.char_idx + 1u));
            } else {
                bcn.seg_rem_ms = 3u * bcn.unit_ms;
            }
        }
    } else {
        if (bcn.cur_pat[bcn.elem_idx] != '\0') {
            /* Next element in same character. */
            bcn.key_down   = true;
            uint32_t units = (bcn.cur_pat[bcn.elem_idx] == '-') ? 3u : 1u;
            bcn.seg_rem_ms = units * bcn.unit_ms;
        } else {
            /* Finished inter-character space -> next character. */
            start_char((uint8_t)(bcn.char_idx + 1u));
        }
    }
}

bool Beacon_Start(const BeaconCfg* cfg)
{
    if (!cfg || cfg->text[0] == '\0') {
        return false;
    }
    bool has_valid = false;
    for (int i = 0; cfg->text[i] != '\0' && i < (int)BEACON_MAX_TEXT; i++) {
        if (Beacon_MorsePattern(cfg->text[i]) != NULL) {
            has_valid = true;
            break;
        }
    }
    if (!has_valid) {
        return false;
    }

    memset(&bcn, 0, sizeof bcn);
    bcn.cfg = *cfg;
    bcn.cfg.text[BEACON_MAX_TEXT - 1u] = '\0';
    if (bcn.cfg.audio_hz < 200u)       { bcn.cfg.audio_hz = 200u; }
    else if (bcn.cfg.audio_hz > 2500u) { bcn.cfg.audio_hz = 2500u; }
    if (bcn.cfg.fsk_shift_hz < 0.5f)   { bcn.cfg.fsk_shift_hz = 0.5f; }
    if (bcn.cfg.tx_level == 0)         { bcn.cfg.tx_level = 16000; }
    if (bcn.cfg.tx_level < 0)          { bcn.cfg.tx_level = (int16_t)(-bcn.cfg.tx_level); }

    bcn.unit_ms = compute_unit_ms(&bcn.cfg);
    bcn.active  = true;
    start_char(0u);
    return true;
}

void Beacon_Stop(void)
{
    bcn.active   = false;
    bcn.key_down = false;
    bcn.env      = 0.0f;
}

bool Beacon_Active(void)         { return bcn.active; }
bool Beacon_IsKeyDown(void)      { return bcn.active && bcn.key_down; }
uint32_t Beacon_UnitMs(void)     { return bcn.unit_ms; }

bool Beacon_IsCarrierOn(void)
{
    if (!bcn.active) {
        return false;
    }
    if (bcn.cfg.mode == BEACON_MODE_FSKCW) {
        return !(bcn.in_wait && bcn.cfg.repeat_sec > 0u);
    }
    return bcn.key_down;
}

float Beacon_CurrentFreqHz(void)
{
    float f = (float)bcn.cfg.audio_hz;
    if (bcn.active && bcn.cfg.mode == BEACON_MODE_FSKCW && bcn.key_down) {
        f += bcn.cfg.fsk_shift_hz;
    }
    return f;
}

uint32_t Beacon_MessageUnits(const BeaconCfg* cfg)
{
    if (!cfg) {
        return 0u;
    }
    uint32_t units = 0u;
    bool prev_char_valid = false;
    for (int i = 0; cfg->text[i] != '\0' && i < (int)BEACON_MAX_TEXT; i++) {
        char ch = cfg->text[i];
        if (ch == ' ') {
            if (prev_char_valid) {
                units += 7u;
                prev_char_valid = false;
            } else {
                units += 7u;
            }
            continue;
        }
        const char* pat = Beacon_MorsePattern(ch);
        if (!pat) {
            continue;
        }
        if (prev_char_valid) {
            units += 3u;
        }
        for (int j = 0; pat[j] != '\0'; j++) {
            if (j > 0) {
                units += 1u;
            }
            units += (pat[j] == '-') ? 3u : 1u;
        }
        prev_char_valid = true;
    }
    return units + (prev_char_valid ? 7u : 0u);
}

void Beacon_TickMs(uint32_t dt_ms)
{
    if (!bcn.active) {
        return;
    }
    while (dt_ms > 0u) {
        uint32_t step = (dt_ms < bcn.seg_rem_ms) ? dt_ms : bcn.seg_rem_ms;
        bcn.seg_rem_ms -= step;
        bcn.cycle_ms   += step;
        dt_ms          -= step;
        if (bcn.seg_rem_ms == 0u) {
            advance_segment();
        }
    }
}

int16_t Beacon_IsrTxSample48k(void)
{
    if (!bcn.active) {
        return 0;
    }
    if (++bcn.sample_in_ms >= (BEACON_TX_FS / 1000u)) {
        bcn.sample_in_ms = 0u;
        Beacon_TickMs(1u);
    }

    float target_env = Beacon_IsCarrierOn() ? 1.0f : 0.0f;
    float step = 1.0f / (float)BCN_RAMP_SAMPLES;
    if (bcn.env < target_env) {
        bcn.env += step;
        if (bcn.env > 1.0f) { bcn.env = 1.0f; }
    } else if (bcn.env > target_env) {
        bcn.env -= step;
        if (bcn.env < 0.0f) { bcn.env = 0.0f; }
    }

    if (bcn.env <= 0.0f) {
        return 0;
    }

    float freq = Beacon_CurrentFreqHz();
    uint32_t dphi = (uint32_t)(freq * (4294967296.0f / (float)BEACON_TX_FS) + 0.5f);
    float s = sin_phase32(bcn.phase);
    bcn.phase += dphi;

    float out = s * bcn.env * (float)bcn.cfg.tx_level;
    if (out > 32767.0f)       { out = 32767.0f; }
    else if (out < -32767.0f) { out = -32767.0f; }
    return (int16_t)out;
}
