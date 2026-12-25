/* FENIX (EA2OY fork) - USB debug mode: command table and implementations.
 * Adding a command = one function + one line in k_cmds[]. Adding a variable = one line in k_vars[].
 * GPLv3. */
#include "uhsdr_board.h"
#include "dbg.h"
#include "dbg_internal.h"
#include "blackbox.h"
#include "ui_driver.h"
#include "radio_management.h"
#include "ui_configuration.h"
#include "audio_driver.h"
#include "ui_spectrum.h"
#include "ui_lcd_hy28.h"
#include "codec.h"
#include "iq96.h"
#include "log_storage.h"
#include "qso_log.h"
#include "log_cat.h"
#include "timesync.h"
#include "scope_clean.h"
#include "ui_v2_app.h"
#include "ui_v2_radio.h"
#include "screen.h"
#include "gfx.h"
#include "i2c.h"
#include "uhsdr_keypad.h"
#include "ui_rotary.h"
#include "audio_agc.h"
#include "instr.h"
#include "jtty.h"
#include "uhsdr_version.h"
#include "arm_math.h"
#include "arm_const_structs.h"
#include "usb_hub.h"
#include "log_fs.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>

extern const ConfigEntryDescriptor ConfigEntryInfo[];
extern volatile int32_t g_enc_inject[ENC_MAX];
void UiDriver_InjectKey(uint8_t id, uint8_t hold);
uint32_t Codec_DbgWriteReg(uint8_t reg, uint16_t val);
extern uint32_t _sdata, _edata, _sbss, _ebss, _sccmram, _eccmram;
extern char _estack, __StackLimit;

static int argi(DbgCall* c, int k) { return c->sub + k; }
static const char* arg(DbgCall* c, int k) { int i = c->sub + k; return i < c->argc ? c->argv[i] : NULL; }
static int nargs(DbgCall* c) { return c->argc - c->sub; }
static long num(const char* s) { return s ? strtol(s, NULL, 0) : 0; }

/* ================================================================ variables */
enum { T_U8, T_I8, T_U16, T_I16, T_U32, T_I32, T_F32, T_FN };
#define VT(x) _Generic((x), float: T_F32, double: T_F32, signed char: T_I8, char: T_I8, short: T_I16, int: T_I32, long: T_I32, \
                       unsigned char: T_U8, unsigned short: T_U16, unsigned int: T_U32, unsigned long: T_U32, _Bool: T_U8, \
                       default: (sizeof(x) == 1 ? T_U8 : sizeof(x) == 2 ? T_U16 : T_U32))
typedef struct { const char* name; void* p; uint8_t type; uint8_t ro; float (*fn)(void); } DbgVar;
#define V(nm, lv)  { nm, (void*)&(lv), VT(lv), 0, NULL }
#define VR(nm, lv) { nm, (void*)&(lv), VT(lv), 1, NULL }
#define VF(nm, f)  { nm, NULL, T_FN, 1, f }

static float f_dial(void)   { return (float)RadioManagement_GetRXDialFrequency(); }
static float f_isr(void)    { uint32_t v; Instr_GetLoad(&v, NULL, NULL, NULL, NULL); return (float)v; }
static float f_psv(void)    { uint32_t v; Instr_GetLoad(NULL, &v, NULL, NULL, NULL); return (float)v; }
static float f_loops(void)  { uint32_t v; Instr_GetLoad(NULL, NULL, &v, NULL, NULL); return (float)v; }
static float f_lmax(void)   { uint32_t v; Instr_GetLoad(NULL, NULL, NULL, &v, NULL); return (float)v; }
static float f_heapu(void)  { return (float)Instr_HeapUsed(); }
static float f_heapf(void)  { return (float)Instr_HeapFree(); }
static float f_gap(void)    { return (float)Instr_StackHeapGapMin(); }
static float f_stall(void)  { return (float)Bb_MainStallMs(); }
static float f_iq96(void)   { return (float)Iq96_Active(); }
static float f_uptime(void) { return (float)HAL_GetTick() / 1000.0f; }
static float f_band(void)   { return ts.band ? (float)ts.band->band_mode : -1.0f; }
static float f_tsync(void)  { return (float)Timesync_IsSynced(); }
static float f_logn(void)   { return (float)Log_Count(); }
static float f_safe(void)   { return (float)Dbg_SafeBoot(); }
static float f_tps(void)    { return (float)ts.tp->state; }
static float f_tpx(void)    { return (float)ts.tp->hr_x; }
static float f_tpy(void)    { return (float)ts.tp->hr_y; }

static const DbgVar k_vars[] = {
    VF("radio.dial_hz", f_dial),
    V("df.tune_new", df.tune_new),           VR("df.tune_old", df.tune_old),
    V("ts.dmod_mode", ts.dmod_mode),         VR("ts.txrx_mode", ts.txrx_mode),
    VR("ts.tune", ts.tune),                  V("ts.digital_mode", ts.digital_mode),
    V("ts.filter_path", ts.filter_path),
    V("ts.iq_freq_mode", ts.iq_freq_mode),   VR("ts.samp_rate", ts.samp_rate),
    V("ts.power_level", ts.power_level),     VF("ts.band", f_band),
    V("ts.dsp.active", ts.dsp.active),       V("ts.dsp.mode", ts.dsp.mode),
    V("ts.dsp.nr_strength", ts.dsp.nr_strength), V("ts.dsp.nb_setting", ts.dsp.nb_setting),
    V("ts.rf_codec_gain", ts.rf_codec_gain), V("agc.mode", agc_wdsp_conf.mode),
    V("ts.rx_gain_spkr", ts.rx_gain[0].value),
    V("ts.cw_sidetone_freq", ts.cw_sidetone_freq), V("ts.cw_keyer_speed", ts.cw_keyer_speed),
    V("ts.tx_meter_mode", ts.tx_meter_mode), V("ts.spectrum_db_scale", ts.spectrum_db_scale),
    V("ts.scope_speed", ts.scope_speed),     V("ts.waterfall.speed", ts.waterfall.speed),
    VR("ts.menu_mode", ts.menu_mode),        VR("ts.audio_int_counter", ts.audio_int_counter),
    VR("ts.codec_present", ts.codec_present),V("ts.expflags1", ts.expflags1),
    V("ts.ea2oy_iq96", ts.ea2oy_iq96),       V("ts.ea2oy_scope_clean", ts.ea2oy_scope_clean),
    V("ts.ea2oy_scope_center", ts.ea2oy_scope_center),
    V("ts.rx_adj_gain_i", ts.rx_adj_gain_var.i), V("ts.rx_adj_gain_q", ts.rx_adj_gain_var.q),
    V("ts.pa_bias", ts.pa_bias), V("ts.pa_cw_bias", ts.pa_cw_bias), VR("ts.tx_power_factor", ts.tx_power_factor),
    VR("sm.dbm", sm.dbm),                    VR("sm.s_count", sm.s_count),
    VR("swr.fwd_pwr", swrm.fwd_pwr),         VR("swr.rev_pwr", swrm.rev_pwr),
    VR("swr.vswr", swrm.vswr_dampened),
    VR("ads.adc_clip", ads.adc_clip),        VR("ads.decimated_freq", ads.decimated_freq),
    V("sd.magnify", sd.magnify),             VR("sd.hz_per_pixel", sd.hz_per_pixel),
    VR("sd.rx_carrier_pos", sd.rx_carrier_pos), VR("sd.wfall_size", sd.wfall_size),
    VR("sd.FFT_frequency", sd.FFT_frequency),
    VF("tp.state", f_tps), VF("tp.hr_x", f_tpx), VF("tp.hr_y", f_tpy),
    VF("cpu.isr_pm", f_isr), VF("cpu.psv_pm", f_psv), VF("cpu.loops_s", f_loops), VF("cpu.loop_max_us", f_lmax),
    VF("cpu.stall_ms", f_stall),
    VF("mem.heap_used", f_heapu), VF("mem.heap_free", f_heapf), VF("mem.gap_min", f_gap),
    VF("sys.uptime_s", f_uptime), VF("sys.iq96_active", f_iq96), VF("sys.safe_boot", f_safe),
    VF("timesync.synced", f_tsync), VF("log.count", f_logn),
};
#define NVARS ((int)(sizeof k_vars / sizeof k_vars[0]))

static int var_find(const char* n)
{
    for (int i = 0; i < NVARS; i++) { if (strcmp(n, k_vars[i].name) == 0) { return i; } }
    return -1;
}

static int pat_match(const char* pat, const char* s)
{
    if (pat == NULL || strcmp(pat, "*") == 0) { return 1; }
    size_t n = strlen(pat);
    if (n > 0 && pat[n - 1] == '*') { return strncmp(pat, s, n - 1) == 0; }
    return strcmp(pat, s) == 0;
}

static int var_fmt(const DbgVar* v, char* out, int cap)
{
    switch (v->type) {
    case T_U8:  return snprintf(out, (size_t)cap, "%u", *(volatile uint8_t*)v->p);
    case T_I8:  return snprintf(out, (size_t)cap, "%d", *(volatile int8_t*)v->p);
    case T_U16: return snprintf(out, (size_t)cap, "%u", *(volatile uint16_t*)v->p);
    case T_I16: return snprintf(out, (size_t)cap, "%d", *(volatile int16_t*)v->p);
    case T_U32: return snprintf(out, (size_t)cap, "%lu", (unsigned long)*(volatile uint32_t*)v->p);
    case T_I32: return snprintf(out, (size_t)cap, "%ld", (long)*(volatile int32_t*)v->p);
    case T_F32: return Dbg_FmtF(out, cap, *(volatile float*)v->p, 3);
    case T_FN:  { float f = v->fn(); if (f == (float)(int32_t)f) { return snprintf(out, (size_t)cap, "%ld", (long)f); }
                  return Dbg_FmtF(out, cap, f, 3); }
    }
    return 0;
}

static int var_set(const DbgVar* v, const char* s)
{
    if (v->ro || v->type == T_FN) { return 0; }
    switch (v->type) {
    case T_U8:  *(volatile uint8_t*)v->p  = (uint8_t)strtoul(s, NULL, 0); break;
    case T_I8:  *(volatile int8_t*)v->p   = (int8_t)strtol(s, NULL, 0); break;
    case T_U16: *(volatile uint16_t*)v->p = (uint16_t)strtoul(s, NULL, 0); break;
    case T_I16: *(volatile int16_t*)v->p  = (int16_t)strtol(s, NULL, 0); break;
    case T_U32: *(volatile uint32_t*)v->p = (uint32_t)strtoul(s, NULL, 0); break;
    case T_I32: *(volatile int32_t*)v->p  = (int32_t)strtol(s, NULL, 0); break;
    case T_F32: *(volatile float*)v->p    = strtof(s, NULL); break;
    }
    return 1;
}

static const char* k_tn[] = { "u8", "i8", "u16", "i16", "u32", "i32", "f32", "calc" };

static int c_vars(DbgCall* c)
{
    int i = c->u.it.idx;
    for (; i < NVARS && Dbg_Space() > 120u; i++) {
        if (pat_match(arg(c, 0), k_vars[i].name)) {
            Dbg_Printf("%s %s %s\n", k_vars[i].name, k_tn[k_vars[i].type], k_vars[i].ro ? "ro" : "rw");
        }
    }
    c->u.it.idx = i;
    return i < NVARS ? DBG_MORE : DBG_DONE;
}

static int c_get(DbgCall* c)
{
    const char* p = arg(c, 0);
    int i = c->u.it.idx, hits = c->u.it.count;
    for (; i < NVARS && Dbg_Space() > 120u; i++) {
        if (pat_match(p ? p : "*", k_vars[i].name)) {
            char v[24];
            var_fmt(&k_vars[i], v, sizeof v);
            Dbg_Printf("%s=%s\n", k_vars[i].name, v);
            hits++;
        }
    }
    c->u.it.idx = i; c->u.it.count = hits;
    if (i < NVARS) { return DBG_MORE; }
    return hits ? DBG_DONE : Dbg_Fail(4, "variable desconocida ('vars')");
}

static int c_set(DbgCall* c)
{
    if (nargs(c) < 2) { return Dbg_Fail(1, "uso: set <var> <valor>"); }
    int i = var_find(arg(c, 0));
    if (i < 0) { return Dbg_Fail(4, "variable desconocida"); }
    if (!var_set(&k_vars[i], arg(c, 1))) { return Dbg_Fail(5, "solo lectura"); }
    char v[24];
    var_fmt(&k_vars[i], v, sizeof v);
    Dbg_Printf("%s=%s\n", k_vars[i].name, v);
    return DBG_DONE;
}

static int c_watch(DbgCall* c)
{
    if (nargs(c) < 1 || strcmp(arg(c, 0), "off") == 0) { g_dbg.watch_n = 0u; return DBG_DONE; }
    char list[160];
    snprintf(list, sizeof list, "%s", arg(c, 0));
    int hz = nargs(c) >= 2 ? (int)num(arg(c, 1)) : 2;
    if (hz < 1) { hz = 1; }
    if (hz > 20) { hz = 20; }
    uint8_t n = 0u;
    for (char* t = strtok(list, ","); t && n < DBG_WATCH_MAX; t = strtok(NULL, ",")) {
        int i = var_find(t);
        if (i < 0) { return Dbg_Fail(4, "variable desconocida en la lista"); }
        g_dbg.watch_idx[n++] = (uint16_t)i;
    }
    g_dbg.watch_ms = 1000u / (uint32_t)hz;
    g_dbg.watch_next = HAL_GetTick();
    g_dbg.watch_n = n;
    return DBG_DONE;
}

void Dbg_WatchLine(void)
{
    char b[300];
    int k = snprintf(b, sizeof b, "!w t=%lu", (unsigned long)HAL_GetTick());
    for (int i = 0; i < g_dbg.watch_n && k < (int)sizeof b - 40; i++) {
        const DbgVar* v = &k_vars[g_dbg.watch_idx[i]];
        k += snprintf(b + k, sizeof b - (size_t)k, " %s=", v->name);
        k += var_fmt(v, b + k, (int)sizeof b - k);
    }
    b[k++] = '\n';
    Dbg_Write(b, (uint32_t)k);
}

/* ================================================================ session / system */
static int c_help(DbgCall* c);
static int c_t1(DbgCall* c)
{
    const char* sub = arg(c, 0);
    if (sub && strcmp(sub, "log") == 0) {
        if (arg(c, 1) && strcmp(arg(c, 1), "clear") == 0) { UiV2Radio_T1LogClear(); return DBG_DONE; }
        uint32_t k = c->u.it.idx, cyc0 = 0, cyc = 0, prev = 0;
        uint8_t tn = 0, lv = 0;
        const uint32_t mhz = SystemCoreClock / 1000000u;
        if (c->step == 0u) { Dbg_Printf("t1 log n=%lu (us desde la primera, linea, nivel tras el flanco)\n", (unsigned long)UiV2Radio_T1LogCount()); }
        (void)UiV2Radio_T1LogGet(0, &cyc0, NULL, NULL);
        for (int j = 0; j < 8 && UiV2Radio_T1LogGet(k, &cyc, &tn, &lv); j++, k++) {
            if (k > 0u) { (void)UiV2Radio_T1LogGet(k - 1u, &prev, NULL, NULL); } else { prev = cyc; }
            Dbg_Printf("%lu %s %u (+%lu)\n", (unsigned long)((cyc - cyc0) / mhz), tn ? "TUNE" : "DATA", lv,
                       (unsigned long)((cyc - prev) / mhz));
        }
        c->u.it.idx = (int)k;
        return UiV2Radio_T1LogGet(k, NULL, NULL, NULL) ? DBG_MORE : DBG_DONE;
    }
    if (sub && (strcmp(sub, "pulse") == 0 || strcmp(sub, "send") == 0 || strcmp(sub, "pull") == 0 || strcmp(sub, "tunepull") == 0)) {
        if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
        if (ts.ea2oy_key_jack == 0u) { return Dbg_Fail(1, "jack KEY en modo CW: activar 'Modo Jack KEY = Elecraft T1' en el menu"); }
        if (strcmp(sub, "pulse") == 0) {
            long ms = arg(c, 1) ? num(arg(c, 1)) : 600;
            if (!UiV2Radio_T1Pulse((uint32_t)ms)) { return Dbg_Fail(1, "uso: t1 pulse <20..3000 ms> (solo en RX)"); }
            return DBG_DONE;
        }
        if (strcmp(sub, "send") == 0) {
            if (!UiV2Radio_T1SendBand(0u)) { return Dbg_Fail(7, "no en RX"); }
            return DBG_DONE;
        }
        const char* v = arg(c, 1);
        if (strcmp(sub, "tunepull") == 0) {
            if (!v || (strcmp(v, "up") != 0 && strcmp(v, "none") != 0)) { return Dbg_Fail(1, "uso: t1 tunepull up|none"); }
            ts.ea2oy_t1_tunepull = (strcmp(v, "none") == 0) ? 1u : 0u;
            UiV2Radio_ApplyKeyJackMode();
            return DBG_DONE;
        }
        uint8_t p = v && strcmp(v, "up") == 0 ? 1u : v && strcmp(v, "none") == 0 ? 2u : v && strcmp(v, "down") == 0 ? 0u : 9u;
        if (p > 2u) { return Dbg_Fail(1, "uso: t1 pull down|up|none"); }
        ts.ea2oy_t1_datapull = p;
        UiV2Radio_ApplyKeyJackMode();
        return DBG_DONE;
    }
    uint8_t dh = 0, th = 0, band = 0;
    uint32_t ed = 0, hi = 0, lo = 0, req = 0, ans = 0, bad = 0;
    UiV2Radio_T1GetLine(&dh, &th, &ed, &hi, &lo);
    UiV2Radio_T1GetStats(&req, &ans, &bad, &band);
    Dbg_Printf("t1 pull=%u tunepull=%u tunefet=%u jack=%u follow=%u data=%u tune=%u edges=%lu last_high_us=%lu last_low_us=%lu req=%lu ans=%lu bad=%lu last_band=%u\n",
               ts.ea2oy_t1_datapull, ts.ea2oy_t1_tunepull, ts.ea2oy_t1_tunefet, ts.ea2oy_key_jack, ts.ea2oy_t1_follow, dh, th, (unsigned long)ed, (unsigned long)hi, (unsigned long)lo,
               (unsigned long)req, (unsigned long)ans, (unsigned long)bad, band);
    return DBG_DONE;
}
static int c_hello(DbgCall* c)
{
    (void)c;
    Dbg_Printf("fenix %s proto %d uhsdr %s built %s %s\n", FENIX_FW_VERSION, FENIX_DBG_PROTO, UHSDR_VERSION, __DATE__, __TIME__);
    Dbg_Printf("perm %s vars %d safe_boot %u\n", g_dbg.perm == 2 ? "danger" : g_dbg.perm == 1 ? "control" : "read", NVARS, Dbg_SafeBoot());
    return DBG_DONE;
}
static int c_exit(DbgCall* c) { (void)c; Dbg_Exit(); return DBG_DONE; }
static int c_unlock(DbgCall* c)
{
    const char* l = arg(c, 0);
    if (l && strcmp(l, "danger") == 0)  { g_dbg.perm = DBG_PERM_DANGER; }
    else if (l && strcmp(l, "control") == 0) { if (g_dbg.perm < DBG_PERM_CONTROL) { g_dbg.perm = DBG_PERM_CONTROL; } }
    else { return Dbg_Fail(1, "uso: unlock control|danger"); }
    Dbg_Printf("perm=%s\n", g_dbg.perm == 2 ? "danger" : "control");
    return DBG_DONE;
}
static int c_lock(DbgCall* c)   { (void)c; g_dbg.perm = DBG_PERM_READ; return DBG_DONE; }
static int c_echo(DbgCall* c)   { g_dbg.echo = (arg(c, 0) && strcmp(arg(c, 0), "on") == 0) ? 1u : 0u; return DBG_DONE; }
static int c_timeout(DbgCall* c){ g_dbg.timeout_s = (uint32_t)num(arg(c, 0)); return DBG_DONE; }

static int c_sys(DbgCall* c)
{
    (void)c;
    const uint32_t* uid = (const uint32_t*)UID_BASE;
    Dbg_Printf("fw=%s uhsdr=%s bootloader=%s\n", FENIX_FW_VERSION, UHSDR_VERSION, Board_BootloaderVersion());
    Dbg_Printf("uid=%08lX%08lX%08lX idcode=%08lX flash_kb=%u sysclk=%lu\n", (unsigned long)uid[0], (unsigned long)uid[1],
               (unsigned long)uid[2], (unsigned long)DBGMCU->IDCODE, *(const uint16_t*)FLASHSIZE_BASE, (unsigned long)SystemCoreClock);
    Dbg_Printf("uptime_s=%lu boots=%lu reset=%s csr=%08lX safe_boot=%u\n", (unsigned long)(HAL_GetTick() / 1000u),
               (unsigned long)Bb_BootCount(), Bb_ResetCauseText(), (unsigned long)Bb_ResetCause(), Dbg_SafeBoot());
    Dbg_Printf("display=%04X %ux%u spi=%u touch=%u eeprom_bytes=%lu codec=%u iq96=%u\n", mchf_display.DeviceCode,
               mchf_display.MAX_X, mchf_display.MAX_Y, mchf_display.use_spi ? 1u : 0u, ts.tp->present ? 1u : 0u,
               (unsigned long)LogStor_Size(), ts.codec_present ? 1u : 0u, Iq96_Active());
    return DBG_DONE;
}

static int c_perf(DbgCall* c)
{
    (void)c;
    uint32_t isr, psv, loops, lmax, lpeak;
    Instr_GetLoad(&isr, &psv, &loops, &lmax, &lpeak);
    Dbg_Printf("isr_pm=%lu psv_pm=%lu main_pm=%ld loops_s=%lu loop_max_us=%lu loop_peak_us=%lu stall_ms=%lu iq96=%u\n",
               (unsigned long)isr, (unsigned long)psv, 1000L - (long)isr - (long)psv, (unsigned long)loops,
               (unsigned long)lmax, (unsigned long)lpeak, (unsigned long)Bb_MainStallMs(), Iq96_Active());
    char line[96];
    for (int i = 0; i < Instr_LineCount(); i++) {
        if (Instr_FormatLine(i, line, sizeof line) > 0) { Dbg_Printf("  %s\n", line); }
    }
    return DBG_DONE;
}

static int cmp_u32(const void* a, const void* b)
{
    uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static int c_profile(DbgCall* c)
{
    enum { CAP = 1024 };
    if (c->step == 0u) {
        int s = nargs(c) >= 1 ? (int)num(arg(c, 0)) : 2;
        if (s < 1) { s = 1; }
        if (s > 60) { s = 60; }
        if (g_dbg.prof_buf == NULL) { g_dbg.prof_buf = (uint32_t*)malloc(CAP * sizeof(uint32_t)); }
        if (g_dbg.prof_buf == NULL) { return Dbg_Fail(6, "sin memoria"); }
        Bb_ProfileStart(g_dbg.prof_buf, CAP, (uint16_t)((s * 1500 + CAP - 1) / CAP));
        c->u.n.a = HAL_GetTick() + (uint32_t)s * 1000u + 200u;
        c->u.n.d = 0u;
        return DBG_MORE;
    }
    if (c->u.n.d == 0u && Bb_ProfileRunning() && (int32_t)(HAL_GetTick() - c->u.n.a) < 0) {
        return DBG_MORE;
    }
    if (c->u.n.d == 0u) {
        Bb_ProfileStop();
        c->u.n.b = Bb_ProfileCount();
        qsort(g_dbg.prof_buf, c->u.n.b, sizeof(uint32_t), cmp_u32);
        /* compact into (pc,count) pairs in place: pcs rounded to 4 bytes */
        uint32_t w = 0u;
        for (uint32_t i = 0; i < c->u.n.b;) {
            uint32_t pc = g_dbg.prof_buf[i] & ~1u, k = 0u;
            while (i < c->u.n.b && (g_dbg.prof_buf[i] & ~1u) == pc) { i++; k++; }
            g_dbg.prof_buf[w++] = pc; g_dbg.prof_buf[w++] = k;
        }
        c->u.n.c = w / 2u;
        Dbg_Printf("samples=%lu unique=%lu (pc count; resolve with fenix_dbg.py profile)\n", (unsigned long)c->u.n.b, (unsigned long)c->u.n.c);
        c->u.n.d = 1u;
        c->u.n.a = 0u;
        return DBG_MORE;
    }
    /* emit sorted by count, top 60 */
    for (int out = 0; out < 8 && c->u.n.a < 60u && c->u.n.a < c->u.n.c; out++, c->u.n.a++) {
        uint32_t best = 0u, bi = 0u;
        for (uint32_t i = 0; i < c->u.n.c; i++) { if (g_dbg.prof_buf[2 * i + 1] > best) { best = g_dbg.prof_buf[2 * i + 1]; bi = i; } }
        if (best == 0u) { c->u.n.a = 60u; break; }
        Dbg_Printf("%08lX %lu\n", (unsigned long)g_dbg.prof_buf[2 * bi], (unsigned long)best);
        g_dbg.prof_buf[2 * bi + 1] = 0u;
    }
    if (c->u.n.a < 60u && c->u.n.a < c->u.n.c) { return DBG_MORE; }
    free(g_dbg.prof_buf); g_dbg.prof_buf = NULL;
    return DBG_DONE;
}

static int c_mem(DbgCall* c)
{
    (void)c;
    Dbg_Printf("data=%lu bss=%lu ccm=%lu stack_reserved=%lu\n", (unsigned long)((uintptr_t)&_edata - (uintptr_t)&_sdata),
               (unsigned long)((uintptr_t)&_ebss - (uintptr_t)&_sbss), (unsigned long)((uintptr_t)&_eccmram - (uintptr_t)&_sccmram),
               (unsigned long)((uintptr_t)&_estack - (uintptr_t)&__StackLimit));
    Dbg_Printf("heap_used=%lu heap_free=%lu stack_max_used=%lu gap_min=%lu\n", (unsigned long)Instr_HeapUsed(),
               (unsigned long)Instr_HeapFree(), (unsigned long)Instr_StackMaxUsed(), (unsigned long)Instr_StackHeapGapMin());
    return DBG_DONE;
}

static int c_stat(DbgCall* c)
{
    (void)c;
    Dbg_Printf("rx_bytes=%lu tx_bytes=%lu drops=%lu cmds=%lu\n", (unsigned long)g_dbg.rx_bytes, (unsigned long)g_dbg.tx_bytes,
               (unsigned long)g_dbg.drops, (unsigned long)g_dbg.cmds_run);
    return DBG_DONE;
}

/* ================================================================ black box */
static void print_event(const BbEvent* e)
{
    Dbg_Printf("%lu %s a16=%u a=%ld\n", (unsigned long)e->t_ms, Bb_EventName(e->code), e->a16, (long)e->a);
}

static int c_trace(DbgCall* c)
{
    if (c->step == 0u) {
        int n = nargs(c) >= 1 ? (int)num(arg(c, 0)) : 32;
        if (n > Bb_EventCount()) { n = Bb_EventCount(); }
        c->u.it.idx = n - 1;
    }
    for (; c->u.it.idx >= 0 && Dbg_Space() > 100u; c->u.it.idx--) {
        BbEvent e;
        if (Bb_EventGet(c->u.it.idx, &e)) { print_event(&e); }
    }
    return c->u.it.idx >= 0 ? DBG_MORE : DBG_DONE;
}
static int c_trace_clear(DbgCall* c)  { (void)c; Bb_EventClear(); return DBG_DONE; }
static int c_trace_stream(DbgCall* c)
{
    g_dbg.trace_stream = (arg(c, 0) && strcmp(arg(c, 0), "on") == 0) ? 1u : 0u;
    BbEvent e;
    g_dbg.trace_seen = Bb_EventGet(0, &e) ? e.t_ms : 0u;
    return DBG_DONE;
}

void Dbg_TraceStreamStep(void)
{
    /* print events newer than the last one shown (by timestamp) */
    BbEvent e;
    int k = 0;
    while (k < Bb_EventCount() && Bb_EventGet(k, &e) && e.t_ms > g_dbg.trace_seen) { k++; }
    for (int i = k - 1; i >= 0; i--) {
        if (Bb_EventGet(i, &e)) { Dbg_Puts("!ev "); print_event(&e); g_dbg.trace_seen = e.t_ms; }
    }
}

static int c_log_show(DbgCall* c)
{
    if (c->step == 0u) { c->u.n.a = Bb_TextHead() > BB_TEXT ? Bb_TextHead() - BB_TEXT : 0u; }
    char b[200];
    int n = Bb_TextRead(&c->u.n.a, b, (int)sizeof b);
    if (n > 0) { Dbg_Write(b, (uint32_t)n); return DBG_MORE; }
    Dbg_Puts("\n");
    return DBG_DONE;
}
static int c_log_level(DbgCall* c)
{
    static const char* lv[] = { "off", "err", "warn", "info", "debug" };
    if (nargs(c) < 2) {
        for (int m = 0; m < BBM_COUNT; m++) { Dbg_Printf("%s=%s ", Bb_ModName((uint8_t)m), lv[Bb_LogLevel((uint8_t)m) % 5]); }
        Dbg_Puts("\n");
        return DBG_DONE;
    }
    int l = -1;
    for (int i = 0; i < 5; i++) { if (strcmp(arg(c, 1), lv[i]) == 0) { l = i; } }
    if (l < 0) { return Dbg_Fail(1, "nivel: off|err|warn|info|debug"); }
    if (strcmp(arg(c, 0), "all") == 0) { for (int m = 0; m < BBM_COUNT; m++) { Bb_SetLogLevel((uint8_t)m, (uint8_t)l); } }
    else { int m = Bb_ModFind(arg(c, 0)); if (m < 0) { return Dbg_Fail(4, "modulo desconocido"); } Bb_SetLogLevel((uint8_t)m, (uint8_t)l); }
    return DBG_DONE;
}
static int c_log_stream(DbgCall* c)
{
    g_dbg.log_stream = (arg(c, 0) && strcmp(arg(c, 0), "on") == 0) ? 1u : 0u;
    g_dbg.log_cursor = Bb_TextHead();
    return DBG_DONE;
}

static void print_fault(const BbFault* f)
{
    Dbg_Printf("fault boot=%lu t_ms=%lu pc=%08lX lr=%08lX xpsr=%08lX\n", (unsigned long)f->boot, (unsigned long)f->t_ms,
               (unsigned long)f->r[6], (unsigned long)f->r[5], (unsigned long)f->r[7]);
    Dbg_Printf("  r0=%08lX r1=%08lX r2=%08lX r3=%08lX r12=%08lX\n", (unsigned long)f->r[0], (unsigned long)f->r[1],
               (unsigned long)f->r[2], (unsigned long)f->r[3], (unsigned long)f->r[4]);
    Dbg_Printf("  cfsr=%08lX hfsr=%08lX mmfar=%08lX bfar=%08lX exc_lr=%08lX msp=%08lX crumb=%lX\n", (unsigned long)f->cfsr,
               (unsigned long)f->hfsr, (unsigned long)f->mmfar, (unsigned long)f->bfar, (unsigned long)f->exc_lr, (unsigned long)f->msp,
               (unsigned long)f->crumb);
    Dbg_Puts("  stack");
    for (int i = 0; i < 11; i++) { Dbg_Printf(" %08lX", (unsigned long)f->stack[i]); }
    Dbg_Puts("\n");
}
static void print_hang(const BbHang* h)
{
    if (h->stalled_ms == 0xFFFFFFFFu) { Dbg_Puts("hang source=watchdog (reset por IWDG; pcs = ultimas muestras antes del reinicio)\n"); }
    Dbg_Printf("hang boot=%lu t_ms=%lu stalled_ms=%lu isr_pm=%lu psv_pm=%lu crumb=%lX\n  pcs", (unsigned long)h->boot,
               (unsigned long)h->t_ms, (unsigned long)h->stalled_ms, (unsigned long)h->isr_pm, (unsigned long)h->psv_pm,
               (unsigned long)h->crumb);
    for (int i = 0; i < 22; i++) { Dbg_Printf(" %08lX", (unsigned long)h->pcs[i]); }
    Dbg_Puts("\n");
}
static int c_crash(DbgCall* c)
{
    (void)c;
    const BbFault* f = Bb_LastFault();
    const BbHang* h = Bb_LastHang();
    if (!f && !h) { Dbg_Puts("no records\n"); }
    if (f) { print_fault(f); }
    if (h) { print_hang(h); }
    Dbg_Printf("hang_reset=%u prev_run_crumb=%lX\n", Bb_HangReset(), (unsigned long)Bb_PrevCrumb());
    return DBG_DONE;
}
static int c_crash_clear(DbgCall* c) { (void)c; Bb_ClearRecords(); if (arg(c, 0) && strcmp(arg(c, 0), "all") == 0) { Bb_HistoryClear(); } return DBG_DONE; }
static int c_crash_hist(DbgCall* c)
{
    int i = (int)c->step;
    if (i >= BB_EE_SLOTS) { return DBG_DONE; }
    uint8_t rec[128];
    if (!Bb_HistoryRead(i, rec)) { if (i == 0) { Dbg_Puts("no history\n"); } return DBG_DONE; }
    uint32_t hdr[3];
    memcpy(hdr, rec, sizeof hdr);
    Dbg_Printf("#%d seq=%lu kind=%s\n", i, (unsigned long)hdr[2], hdr[1] == 1u ? "fault" : "hang");
    if (hdr[1] == 1u) { BbFault f; memcpy(&f, rec + 12, sizeof f < 116 ? sizeof f : 116); print_fault(&f); }
    else              { BbHang h;  memcpy(&h, rec + 12, sizeof h < 116 ? sizeof h : 116); print_hang(&h); }
    return DBG_MORE;
}
static int c_hang_reset(DbgCall* c) { Bb_SetHangReset(arg(c, 0) && strcmp(arg(c, 0), "on") == 0); return DBG_DONE; }
static int c_pc(DbgCall* c)
{
    (void)c;
    uint32_t pcs[BB_PCRING];
    int n = Bb_PcRing(pcs, BB_PCRING);
    for (int i = 0; i < n; i++) { Dbg_Printf("%08lX%s", (unsigned long)pcs[i], (i % 8 == 7) ? "\n" : " "); }
    Dbg_Puts("\n");
    return DBG_DONE;
}

/* ================================================================ radio control */
static int c_freq(DbgCall* c)
{
    if (nargs(c) < 1) { Dbg_Printf("freq=%lu dial=%lu\n", (unsigned long)df.tune_new, (unsigned long)RadioManagement_GetRXDialFrequency()); return DBG_DONE; }
    if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
    long f = num(arg(c, 0));
    if (f < 10000 || f > 200000000) { return Dbg_Fail(1, "frecuencia fuera de rango"); }
    UiV2Radio_SetFreqHz((uint32_t)f);
    return DBG_DONE;
}

static const struct { const char* n; uint8_t m; } k_modes[] = {
    { "usb", DEMOD_USB }, { "lsb", DEMOD_LSB }, { "cw", DEMOD_CW }, { "am", DEMOD_AM }, { "sam", DEMOD_SAM },
    { "fm", DEMOD_FM }, { "digi", DEMOD_DIGI },
};
static int c_mode(DbgCall* c)
{
    const char* m = arg(c, 0);
    if (!m) { Dbg_Printf("mode=%u\n", ts.dmod_mode); return DBG_DONE; }
    if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
    if (ts.txrx_mode != TRX_MODE_RX) { return Dbg_Fail(7, "en TX"); }
    if (strcmp(m, "next") == 0) { UiV2Radio_NextDemodMode(0u); return DBG_DONE; }
    for (unsigned i = 0; i < sizeof k_modes / sizeof k_modes[0]; i++) {
        if (strcmp(m, k_modes[i].n) == 0) { UiDriver_SetDemodMode(k_modes[i].m); return DBG_DONE; }
    }
    return Dbg_Fail(1, "modo: usb lsb cw am sam fm digi next");
}
static int c_band(DbgCall* c)
{
    const char* n = arg(c, 0);
    if (!n) {
        Dbg_Printf("band=%s\n", (ts.band && ts.band->name) ? ts.band->name : "?");
        return DBG_DONE;
    }
    if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
    if (ts.txrx_mode != TRX_MODE_RX) { return Dbg_Fail(7, "en TX"); }
    for (int i = 0; i < MAX_BAND_NUM; i++) {
        if (bandInfo[i] && bandInfo[i]->name && strcasecmp(bandInfo[i]->name, n) == 0) {
            if (!band_enabled[i]) { return Dbg_Fail(1, "banda desactivada en el menu"); }
            UiV2Radio_SelectBand(i);
            return DBG_DONE;
        }
    }
    return Dbg_Fail(1, "banda: 160m 80m 60m 40m 30m 20m 17m 15m 12m 10m 6m 4m 2m ... (como en pantalla)");
}
static int c_step(DbgCall* c)
{
    const char* d = arg(c, 0);
    if (!d) { return Dbg_Fail(1, "uso: step up|down"); }
    UiDriver_ChangeTuningStep(strcmp(d, "up") == 0 ? 1u : 0u);
    return DBG_DONE;
}

static const struct { const char* n; uint8_t id; } k_keys[] = {
    { "m1", BUTTON_M1_PRESSED }, { "m2", BUTTON_M2_PRESSED }, { "m3", BUTTON_M3_PRESSED },
    { "g1", BUTTON_G1_PRESSED }, { "g2", BUTTON_G2_PRESSED }, { "g3", BUTTON_G3_PRESSED }, { "g4", BUTTON_G4_PRESSED },
    { "bandm", BUTTON_BNDM_PRESSED }, { "bandp", BUTTON_BNDP_PRESSED }, { "stepm", BUTTON_STEPM_PRESSED },
    { "stepp", BUTTON_STEPP_PRESSED }, { "f1", BUTTON_F1_PRESSED }, { "f2", BUTTON_F2_PRESSED }, { "f3", BUTTON_F3_PRESSED },
    { "f4", BUTTON_F4_PRESSED }, { "f5", BUTTON_F5_PRESSED }, { "power", BUTTON_PWR_PRESSED },
};
static int c_key(DbgCall* c)
{
    const char* k = arg(c, 0);
    if (!k) {
        for (unsigned i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++) { Dbg_Printf("%s ", k_keys[i].n); }
        Dbg_Puts("\n");
        return DBG_DONE;
    }
    for (unsigned i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++) {
        if (strcmp(k, k_keys[i].n) == 0) {
            UiDriver_InjectKey(k_keys[i].id, (arg(c, 1) && strcmp(arg(c, 1), "hold") == 0) ? 1u : 0u);
            return DBG_DONE;
        }
    }
    return Dbg_Fail(1, "tecla desconocida ('key' sin argumentos)");
}
static int c_enc(DbgCall* c)
{
    const char* e = arg(c, 0);
    if (!e || nargs(c) < 2) { return Dbg_Fail(1, "uso: enc 1|2|3|f <pasos>"); }
    int id = (e[0] == 'f') ? ENCFREQ : (e[0] == '1') ? ENC1 : (e[0] == '2') ? ENC2 : (e[0] == '3') ? ENC3 : -1;
    if (id < 0) { return Dbg_Fail(1, "encoder: 1 2 3 f"); }
    g_enc_inject[id] += (int32_t)num(arg(c, 1));
    return DBG_DONE;
}
static int c_touch(DbgCall* c)
{
    if (nargs(c) < 2) {
        Dbg_Printf("state=%u raw=%u,%u hr=%d,%d present=%u cal=%ld,%ld,%ld,%ld,%ld,%ld\n", ts.tp->state, ts.tp->xraw, ts.tp->yraw,
                   ts.tp->hr_x, ts.tp->hr_y, ts.tp->present ? 1u : 0u, (long)ts.tp->cal[0], (long)ts.tp->cal[1],
                   (long)ts.tp->cal[2], (long)ts.tp->cal[3], (long)ts.tp->cal[4], (long)ts.tp->cal[5]);
        return DBG_DONE;
    }
    if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
    const int x = (int)num(arg(c, 0)), y = (int)num(arg(c, 1));
    const int hold = (arg(c, 2) && strcmp(arg(c, 2), "hold") == 0);
    Dbg_Printf("handled=%d\n", UiV2_OnTouch(x, y, hold) ? 1 : 0);
    return DBG_DONE;
}
static int c_ui(DbgCall* c)
{
    (void)c;
    const Screen* s = Screen_Current();
    Dbg_Printf("screen=%s v2=%u menu_mode=%u\n", s && s->name ? s->name : "?", UiV2_IsActive() ? 1u : 0u, ts.menu_mode ? 1u : 0u);
    return DBG_DONE;
}
static int c_jtty(DbgCall* c)
{
    (void)c;
    jtty_stats_t st;
    Jtty_GetStats(&st);
    Dbg_Printf("running=%u frames=%lu tried=%lu dropped=%lu max_step_us=%lu busy_ms=%lu mem2=%lu\n", Jtty_Running() ? 1u : 0u,
               (unsigned long)st.frames, (unsigned long)st.tried, (unsigned long)st.dropped, (unsigned long)st.max_us,
               (unsigned long)(st.busy_us / 1000u), (unsigned long)Jtty_Mem2Needed());
    return DBG_DONE;
}
static int c_toast(DbgCall* c) { if (arg(c, 0)) { UiV2_Toast(arg(c, 0)); } return DBG_DONE; }

/* ================================================================ configuration / EEPROM */
static int cfg_read(const ConfigEntryDescriptor* e, long* v)
{
    switch (e->typeId & ConfigEntry_TypeMask) {
    case ConfigEntry_UInt8:     *v = *(volatile uint8_t*)e->val_ptr; return 1;
    case ConfigEntry_UInt16:    *v = *(volatile uint16_t*)e->val_ptr; return 1;
    case ConfigEntry_Int16:     *v = *(volatile int16_t*)e->val_ptr; return 1;
    case ConfigEntry_UInt8x2:   *v = *(volatile uint16_t*)e->val_ptr; return 1;
    case ConfigEntry_UInt32_16:
    case ConfigEntry_Int32_16:
    case ConfigEntry_Int32:     *v = *(volatile int32_t*)e->val_ptr; return 1;
    }
    return 0;
}
static int cfg_write(const ConfigEntryDescriptor* e, long v)
{
    if ((e->typeId & ConfigEntry_TypeMask) != ConfigEntry_UInt8x2 && (v < e->val_min || v > e->val_max)) { return 0; }
    switch (e->typeId & ConfigEntry_TypeMask) {
    case ConfigEntry_UInt8:     *(volatile uint8_t*)e->val_ptr = (uint8_t)v; return 1;
    case ConfigEntry_UInt16:
    case ConfigEntry_UInt8x2:   *(volatile uint16_t*)e->val_ptr = (uint16_t)v; return 1;
    case ConfigEntry_Int16:     *(volatile int16_t*)e->val_ptr = (int16_t)v; return 1;
    case ConfigEntry_UInt32_16:
    case ConfigEntry_Int32_16:
    case ConfigEntry_Int32:     *(volatile int32_t*)e->val_ptr = (int32_t)v; return 1;
    }
    return 0;
}
/* cfg list / diff / export share one iterator; mode: 0 list, 1 diff, 2 export */
static int cfg_iter(DbgCall* c, int mode)
{
    int i = c->u.it.idx;
    for (; ConfigEntryInfo[i].typeId != ConfigEntry_Stop && Dbg_Space() > 120u; i++) {
        const ConfigEntryDescriptor* e = &ConfigEntryInfo[i];
        long v;
        if (!cfg_read(e, &v)) { continue; }
        if (mode == 1 && v == e->val_default) { continue; }
        if (mode == 2) { Dbg_Printf("%u=%ld\n", e->id, v); }
        else { Dbg_Printf("id=%u val=%ld def=%ld min=%ld max=%ld type=%u%s\n", e->id, v, (long)e->val_default, (long)e->val_min,
                          (long)e->val_max, (unsigned)(e->typeId & ConfigEntry_TypeMask), (e->typeId & Calib_Val) ? " calib" : ""); }
    }
    c->u.it.idx = i;
    return ConfigEntryInfo[i].typeId != ConfigEntry_Stop ? DBG_MORE : DBG_DONE;
}
static int c_cfg_list(DbgCall* c)   { return cfg_iter(c, 0); }
static int c_cfg_diff(DbgCall* c)   { return cfg_iter(c, 1); }
static int c_cfg_export(DbgCall* c) { if (c->step == 0u) { Dbg_Printf("# fenix cfg %s\n", FENIX_FW_VERSION); } return cfg_iter(c, 2); }
static int c_cfg_get(DbgCall* c)
{
    const ConfigEntryDescriptor* e = UiConfiguration_GetEntry((uint16_t)num(arg(c, 0)));
    long v;
    if (!e || !cfg_read(e, &v)) { return Dbg_Fail(4, "id desconocido"); }
    Dbg_Printf("%u=%ld\n", e->id, v);
    return DBG_DONE;
}
static int c_cfg_set(DbgCall* c)
{
    if (nargs(c) < 2) { return Dbg_Fail(1, "uso: cfg set <id> <valor>"); }
    const ConfigEntryDescriptor* e = UiConfiguration_GetEntry((uint16_t)num(arg(c, 0)));
    if (!e) { return Dbg_Fail(4, "id desconocido"); }
    if (!cfg_write(e, num(arg(c, 1)))) { return Dbg_Fail(8, "fuera de rango"); }
    return DBG_DONE;
}
static int c_cfg_save(DbgCall* c)
{
    (void)c;
    if (ts.txrx_mode != TRX_MODE_RX) { return Dbg_Fail(7, "en TX"); }
    Dbg_Printf("result=%u\n", UiConfiguration_SaveEepromValues());
    return DBG_DONE;
}

static int c_ee_map(DbgCall* c)
{
    (void)c;
    Dbg_Printf("eeprom_bytes=%lu page=%u\n", (unsigned long)LogStor_Size(), LogStor_PageSize());
    Dbg_Puts("0x0000 config (UHSDR values, 16-bit slots by id)\n0x1000 keyer macros\n0x1280 named memories (40 x 32 B)\n"
             "0x1800 timesync estimate\n0x1880 callsign and locator\n0x18C0 contest exchange\n0x18F0 iq96 boot mark\n"
             "0x1900 scope-clean profile (DCP1 + 512 + CRC)\n0x1C00 black box history (8 x 128 B)\n0x2000 QSO log (superblocks + ring)\n");
    return DBG_DONE;
}
static int c_ee_read(DbgCall* c)
{
    if (c->step == 0u) {
        c->u.n.a = (uint32_t)num(arg(c, 0));
        c->u.n.b = (uint32_t)num(arg(c, 1));
        if (c->u.n.b == 0u || c->u.n.b > 0x20000u) { return Dbg_Fail(1, "uso: ee read <addr> <len>"); }
        if (LogStor_Size() == 0u) { return Dbg_Fail(9, "sin EEPROM I2C"); }
        c->u.n.c = 0u;
    }
    uint8_t b[192];
    uint32_t n = c->u.n.b - c->u.n.c;
    if (n > sizeof b) { n = sizeof b; }
    if (!LogStor_Read(c->u.n.a + c->u.n.c, b, (uint16_t)n)) { return Dbg_Fail(9, "error de lectura"); }
    Dbg_BinLine(c->u.n.c, b, (int)n);
    c->u.n.c += n;
    if (c->u.n.c < c->u.n.b) { return DBG_MORE; }
    Dbg_Printf("=end %lu\n", (unsigned long)c->u.n.b);
    return DBG_DONE;
}
static int c_ee_write(DbgCall* c)
{
    if (nargs(c) < 2) { return Dbg_Fail(1, "uso: ee write <addr> <hex>"); }
    if (ts.txrx_mode != TRX_MODE_RX) { return Dbg_Fail(7, "en TX"); }
    const char* h = arg(c, 1);
    uint8_t b[64];
    int n = 0;
    while (h[0] && h[1] && n < (int)sizeof b) { char t[3] = { h[0], h[1], 0 }; b[n++] = (uint8_t)strtoul(t, NULL, 16); h += 2; }
    if (!LogStor_Write((uint32_t)num(arg(c, 0)), b, (uint16_t)n)) { return Dbg_Fail(9, "error de escritura"); }
    Dbg_Printf("written=%d\n", n);
    return DBG_DONE;
}
static int c_ee_check(DbgCall* c)
{
    (void)c;
    uint8_t rec[128];
    int hist = 0;
    while (hist < BB_EE_SLOTS && Bb_HistoryRead(hist, rec)) { hist++; }
    Dbg_Printf("scope_profile=%u spurs=%u qso_log=%u/%u log_err=%d blackbox_history=%d\n", ScopeClean_HasProfile(),
               ScopeClean_CalSpurs(), Log_Count(), Log_Capacity(), (int)Log_LastError(), hist);
    return DBG_DONE;
}

/* ================================================================ captures (ISR fed) */
enum { CAP_IQ = 0, CAP_IQ96, CAP_AUDIO, CAP_N };
static const char* const k_cap_names[CAP_N] = { "iq", "iq96", "audio" };
static volatile uint8_t  s_cap_state, s_cap_src;      /* 0 idle, 1 armed, 2 done */
static int16_t*          s_cap_buf;
static volatile uint32_t s_cap_n, s_cap_pos;
static volatile uint8_t  s_gen_on;
static float             s_gen_c, s_gen_s, s_gen_re = 1.0f, s_gen_im = 0.0f, s_gen_amp;

static void isr_armed_update(void) { g_dbg_isr_armed = (s_cap_state == 1u || s_gen_on) ? 1u : 0u; }

void Dbg_CapAbort(void)
{
    s_cap_state = 0u;
    isr_armed_update();
    __DSB();
    if (s_cap_buf) { free(s_cap_buf); s_cap_buf = NULL; }
}
void Dbg_CapPoll(void) { }

static inline int16_t to16(int32_t v, int shift) { v >>= shift; return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

void Dbg_IsrIq48(void* p, uint32_t n)
{
    IqSample_t* iq = (IqSample_t*)p;
    if (s_gen_on) {
        for (uint32_t i = 0; i < n; i++) {
            const float re = s_gen_re * s_gen_c - s_gen_im * s_gen_s;
            const float im = s_gen_re * s_gen_s + s_gen_im * s_gen_c;
            s_gen_re = re; s_gen_im = im;
            iq[i].l += (iq_data_t)(re * s_gen_amp);
            iq[i].r += (iq_data_t)(im * s_gen_amp);
        }
        const float m = 1.5f - 0.5f * (s_gen_re * s_gen_re + s_gen_im * s_gen_im);   /* keep |phasor| = 1 */
        s_gen_re *= m; s_gen_im *= m;
    }
    if (s_cap_state == 1u && s_cap_src == CAP_IQ) {
        const int sh = (int)(sizeof(iq_data_t) * 8u) - 16;
        for (uint32_t i = 0; i < n && s_cap_pos < s_cap_n; i++) {
            s_cap_buf[2u * s_cap_pos] = to16(iq[i].l, sh); s_cap_buf[2u * s_cap_pos + 1u] = to16(iq[i].r, sh); s_cap_pos++;
        }
        if (s_cap_pos >= s_cap_n) { s_cap_state = 2u; isr_armed_update(); }
    }
}
void Dbg_IsrIq96(const float* l, const float* r, uint32_t n)
{
    if (s_cap_state != 1u || s_cap_src != CAP_IQ96) { return; }
    for (uint32_t i = 0; i < n && s_cap_pos < s_cap_n; i++) {
        float a = l[i] * 32767.0f, b = r[i] * 32767.0f;
        s_cap_buf[2u * s_cap_pos] = (int16_t)(a > 32767.0f ? 32767.0f : a < -32768.0f ? -32768.0f : a);
        s_cap_buf[2u * s_cap_pos + 1u] = (int16_t)(b > 32767.0f ? 32767.0f : b < -32768.0f ? -32768.0f : b);
        s_cap_pos++;
    }
    if (s_cap_pos >= s_cap_n) { s_cap_state = 2u; isr_armed_update(); }
}
void Dbg_IsrAudioOut(const void* p, uint32_t n)
{
    if (s_cap_state != 1u || s_cap_src != CAP_AUDIO) { return; }
    const AudioSample_t* a = (const AudioSample_t*)p;
    const int sh = (int)(sizeof(audio_data_t) * 8u) - 16;
    for (uint32_t i = 0; i < n && s_cap_pos < s_cap_n; i++) {
        s_cap_buf[2u * s_cap_pos] = to16(a[i].l, sh); s_cap_buf[2u * s_cap_pos + 1u] = to16(a[i].r, sh); s_cap_pos++;
    }
    if (s_cap_pos >= s_cap_n) { s_cap_state = 2u; isr_armed_update(); }
}

static int c_cap_list(DbgCall* c)
{
    (void)c;
    Dbg_Puts("iq    48 kHz IQ input after decimation (s16 I,Q)\niq96  96 kHz raw IQ (only in 96k mode)\n"
             "audio audio output (s16 L,R)\nfft   current spectrum bins (text, 'cap fft')\nwfall waterfall ring ('cap wfall')\n");
    return DBG_DONE;
}
static int c_cap_start(DbgCall* c)
{
    const char* s = arg(c, 0);
    int src = -1;
    for (int i = 0; i < CAP_N; i++) { if (s && strcmp(s, k_cap_names[i]) == 0) { src = i; } }
    if (src < 0) { return Dbg_Fail(1, "uso: cap start iq|iq96|audio <muestras>"); }
    if (src == CAP_IQ96 && !Iq96_Active()) { return Dbg_Fail(10, "modo 96k inactivo"); }
    long n = nargs(c) >= 2 ? num(arg(c, 1)) : 2048;
    if (n < 64) { n = 64; }
    if (n > 4096) { n = 4096; }
    Dbg_CapAbort();
    s_cap_buf = (int16_t*)malloc((size_t)n * 4u);
    if (!s_cap_buf) { return Dbg_Fail(6, "sin memoria"); }
    s_cap_n = (uint32_t)n; s_cap_pos = 0u; s_cap_src = (uint8_t)src;
    __DSB();
    s_cap_state = 1u;
    isr_armed_update();
    Dbg_Printf("armed src=%s n=%ld\n", k_cap_names[src], n);
    return DBG_DONE;
}
static int c_cap_status(DbgCall* c)
{
    (void)c;
    Dbg_Printf("state=%s src=%s pos=%lu n=%lu\n", s_cap_state == 0u ? "idle" : s_cap_state == 1u ? "armed" : "done",
               k_cap_names[s_cap_src % CAP_N], (unsigned long)s_cap_pos, (unsigned long)s_cap_n);
    return DBG_DONE;
}
static int c_cap_get(DbgCall* c)
{
    if (c->step == 0u) {
        if (s_cap_state != 2u || !s_cap_buf) { return Dbg_Fail(11, "no hay captura terminada ('cap status')"); }
        const uint32_t rate = (s_cap_src == CAP_IQ96) ? 96000u : 48000u;
        Dbg_Printf("cap src=%s rate=%lu n=%lu fmt=s16le_x2 bytes=%lu\n", k_cap_names[s_cap_src], (unsigned long)rate,
                   (unsigned long)s_cap_n, (unsigned long)(s_cap_n * 4u));
        c->u.n.a = nargs(c) >= 1 ? (uint32_t)num(arg(c, 0)) : 0u;
    }
    const uint32_t total = s_cap_n * 4u;
    for (int k = 0; k < 3 && c->u.n.a < total && Dbg_Space() > 300u; k++) {
        uint32_t n = total - c->u.n.a;
        if (n > 192u) { n = 192u; }
        Dbg_BinLine(c->u.n.a, (const uint8_t*)s_cap_buf + c->u.n.a, (int)n);
        c->u.n.a += n;
    }
    if (c->u.n.a < total) { return DBG_MORE; }
    Dbg_Printf("=end %lu %08lX\n", (unsigned long)total, (unsigned long)Dbg_BinCrc32());
    return DBG_DONE;
}
static int c_cap_fft(DbgCall* c)
{
    int i = c->u.it.idx;
    const int len = sd.spec_len ? (int)sd.spec_len : 256;
    char fb[24];
    if (c->step == 0u) {
        Dbg_FmtF(fb, sizeof fb, sd.hz_per_pixel, 3);
        Dbg_Printf("fft len=%d magnify=%u hz_per_pixel=%s center_hz=%lu\n", len, sd.magnify, fb, (unsigned long)sd.FFT_frequency);
    }
    for (int k = 0; k < 16 && i < len; k++, i++) {
        Dbg_FmtF(fb, sizeof fb, sd.FFT_Samples[i], 2);
        Dbg_Printf("%s%s", fb, (i % 16 == 15) ? "\n" : " ");
    }
    c->u.it.idx = i;
    if (i < len) { return DBG_MORE; }
    Dbg_Puts("\n");
    return DBG_DONE;
}
static int c_cap_wfall(DbgCall* c)
{
    const uint32_t rows = sd.wfall_size ? sd.wfall_size : 1u, w = 256u, total = rows * w;
    if (c->step == 0u) { Dbg_Printf("wfall rows=%lu w=%lu head=%lu fmt=u8\n", (unsigned long)rows, (unsigned long)w, (unsigned long)sd.wfall_line); c->u.n.a = 0u; }
    for (int k = 0; k < 3 && c->u.n.a < total && Dbg_Space() > 300u; k++) {
        uint32_t n = total - c->u.n.a;
        if (n > 192u) { n = 192u; }
        Dbg_BinLine(c->u.n.a, sd.waterfall + c->u.n.a, (int)n);
        c->u.n.a += n;
    }
    if (c->u.n.a < total) { return DBG_MORE; }
    Dbg_Printf("=end %lu %08lX\n", (unsigned long)total, (unsigned long)Dbg_BinCrc32());
    return DBG_DONE;
}

static int c_gen(DbgCall* c)
{
    if (!arg(c, 0) || strcmp(arg(c, 0), "off") == 0) { s_gen_on = 0u; isr_armed_update(); return DBG_DONE; }
    /* accepts "<hz> [dbfs]" and "hz=<hz> [dbfs=<dbfs>]" (with the keys the old parser read 0 Hz, 0 dBFS) */
    const char* a0 = arg(c, 0);
    const char* a1 = arg(c, 1);
    if (strncmp(a0, "hz=", 3) == 0) { a0 += 3; }
    if (a1 && strncmp(a1, "dbfs=", 5) == 0) { a1 += 5; }
    char* endp = NULL;
    const float hz = strtof(a0, &endp);
    if (endp == a0 || hz < -23000.0f || hz > 23000.0f) { return Dbg_Fail(1, "uso: dsp gen <hz -23000..23000> [dbfs] | off"); }
    const float dbfs = a1 ? strtof(a1, NULL) : -60.0f;
    const float fs = (sizeof(iq_data_t) == 4u) ? 2147483647.0f : 32767.0f;
    s_gen_on = 0u;
    const float w = 2.0f * (float)M_PI * hz / 48000.0f;
    s_gen_c = cosf(w); s_gen_s = sinf(w); s_gen_re = 1.0f; s_gen_im = 0.0f;
    s_gen_amp = fs * powf(10.0f, (dbfs > 0.0f ? 0.0f : dbfs) / 20.0f);
    s_gen_on = 1u;
    isr_armed_update();
    char fh[20], fd[20];
    Dbg_FmtF(fh, sizeof fh, hz, 1);
    Dbg_FmtF(fd, sizeof fd, dbfs > 0.0f ? 0.0f : dbfs, 1);
    Dbg_Printf("gen hz=%s dbfs=%s (IQ offset from LO, sin antena = medida limpia)\n", fh, fd);
    return DBG_DONE;
}
static int c_codec(DbgCall* c)
{
    if (nargs(c) < 2) { return Dbg_Fail(1, "uso: codec reg <n> <valor>  (WM8731, solo escritura)"); }
    Dbg_Printf("result=%lu\n", (unsigned long)Codec_DbgWriteReg((uint8_t)num(arg(c, 0)), (uint16_t)num(arg(c, 1))));
    return DBG_DONE;
}

static int c_bench(DbgCall* c)
{
    const char* w = arg(c, 0) ? arg(c, 0) : "all";
    const uint32_t mhz = SystemCoreClock / 1000000u;
    if (strcmp(w, "fft") == 0 || strcmp(w, "all") == 0) {
        float* b = (float*)malloc(512u * sizeof(float));
        if (b) {
            for (int i = 0; i < 512; i++) { b[i] = (float)(i & 7); }
            uint32_t t0 = DWT->CYCCNT;
            for (int k = 0; k < 10; k++) { arm_cfft_f32(&arm_cfft_sR_f32_len256, b, 0, 1); }
            Dbg_Printf("fft256_us=%lu\n", (unsigned long)((DWT->CYCCNT - t0) / 10u / mhz));
            free(b);
        }
    }
    if (strcmp(w, "hb96") == 0 || strcmp(w, "all") == 0) {
        Iq96Decim* d = (Iq96Decim*)malloc(sizeof(Iq96Decim));
        Iq96Interp* it = (Iq96Interp*)malloc(sizeof(Iq96Interp));
        float in[IQ96_BLOCK_IN], out[IQ96_BLOCK_OUT];
        if (d && it) {
            Iq96_DecimInit(d); Iq96_InterpInit(it);
            for (int i = 0; i < IQ96_BLOCK_IN; i++) { in[i] = (float)(i & 3) * 0.1f; }
            uint32_t t0 = DWT->CYCCNT;
            for (int k = 0; k < 10; k++) { Iq96_Decimate(d, in, out); }
            uint32_t t1 = DWT->CYCCNT;
            for (int k = 0; k < 10; k++) { Iq96_Interpolate(it, out, in); }
            uint32_t t2 = DWT->CYCCNT;
            char fp[20];
            Dbg_FmtF(fp, sizeof fp, 2.0f * (float)(t2 - t0) / 10.0f * 1500.0f / (float)SystemCoreClock * 100.0f, 1);
            Dbg_Printf("hb96_decim_cyc=%lu hb96_interp_cyc=%lu per_irq_both_channels_cyc=%lu (%s%% CPU at 1500 irq/s)\n",
                       (unsigned long)((t1 - t0) / 10u), (unsigned long)((t2 - t1) / 10u), (unsigned long)(2u * (t2 - t0) / 10u), fp);
        }
        free(d); free(it);
    }
    return DBG_DONE;
}
static int c_scope(DbgCall* c)
{
    const char* w = arg(c, 0);
    if (w && strcmp(w, "cal") == 0) {
        if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
        ScopeClean_StartCalibration();
    }
    Dbg_Printf("mode=%s cal_state=%u profile=%u spurs=%u\n", ScopeClean_ModeName(ts.ea2oy_scope_clean), ScopeClean_CalState(),
               ScopeClean_HasProfile(), ScopeClean_CalSpurs());
    return DBG_DONE;
}

/* ================================================================ apps / decoders */
static int c_dec(DbgCall* c)
{
    (void)c;
    char t[96];
    uint32_t chg = UiV2Radio_DecoderText(t, (int)sizeof t);
    Dbg_Printf("mode=%u digital_mode=%u changes=%lu text=\"%s\"\n", ts.dmod_mode, ts.digital_mode, (unsigned long)chg, t);
    return DBG_DONE;
}
static int c_timesync(DbgCall* c)
{
    (void)c;
    uint64_t ms = Timesync_NowMs();
    Dbg_Printf("utc_s=%lu ms=%u synced=%u source=%u unc_ms=%u\n", (unsigned long)(ms / 1000u), (unsigned)(ms % 1000u),
               Timesync_IsSynced() ? 1u : 0u, (unsigned)Timesync_Source(), Timesync_UncertaintyMs());
    return DBG_DONE;
}
static LogCatIter s_logit;
static int c_log_dump(DbgCall* c)
{
    if (c->step == 0u) { LogCat_Start(&s_logit); }
    char b[200];
    int n = LogCat_Next(&s_logit, b, (int)sizeof b);
    if (n > 0) { Dbg_Write(b, (uint32_t)n); return DBG_MORE; }
    if (n == LOGCAT_PAUSED) { return DBG_MORE; }
    Dbg_Puts("\n");
    return n == LOGCAT_DONE ? DBG_DONE : Dbg_Fail(9, "error leyendo el log");
}
static int c_log_count(DbgCall* c) { (void)c; Dbg_Printf("count=%u capacity=%u\n", Log_Count(), Log_Capacity()); return DBG_DONE; }

/* ================================================================ self-test */
static int c_selftest(DbgCall* c)
{
    (void)c;
    int fails = 0;
    /* EEPROM read/write in the spare area 0x1BF0 (restored afterwards) */
    if (LogStor_Size() == 0u) { Dbg_Puts("eeprom FAIL no detectada\n"); fails++; }
    else if (ts.txrx_mode == TRX_MODE_RX && LogStor_Size() >= 0x2000u) {
        uint8_t old[8], pat[8] = { 0xA5, 0x5A, 0x00, 0xFF, 0x12, 0x34, 0x56, 0x78 }, rd[8];
        int ok = LogStor_Read(0x1BF0u, old, 8) && LogStor_Write(0x1BF0u, pat, 8) && LogStor_Read(0x1BF0u, rd, 8) && memcmp(pat, rd, 8) == 0;
        LogStor_Write(0x1BF0u, old, 8);
        Dbg_Printf("eeprom %s size=%lu\n", ok ? "PASS" : "FAIL", (unsigned long)LogStor_Size());
        fails += !ok;
    }
    /* I2C buses */
    I2C_HandleTypeDef* bus[2] = { &hi2c1, &hi2c2 };
    for (int b = 0; b < 2; b++) {
        Dbg_Printf("i2c%d:", b + 1);
        int found = 0;
        for (uint16_t a = 0x08; a < 0x78; a++) {
            if (HAL_I2C_IsDeviceReady(bus[b], (uint16_t)(a << 1), 1, 2) == HAL_OK) { Dbg_Printf(" %02X", a); found++; }
        }
        Dbg_Printf(" (%d)\n", found);
    }
    Dbg_Printf("codec %s\n", ts.codec_present ? "PASS" : "FAIL"); fails += !ts.codec_present;
    /* configuration values inside their limits */
    int bad = 0;
    for (int i = 0; ConfigEntryInfo[i].typeId != ConfigEntry_Stop; i++) {
        const ConfigEntryDescriptor* e = &ConfigEntryInfo[i];
        long v;
        if ((e->typeId & ConfigEntry_TypeMask) == ConfigEntry_UInt8x2 || !cfg_read(e, &v)) { continue; }
        if (v < e->val_min || v > e->val_max) { if (bad < 8) { Dbg_Printf("  cfg id=%u val=%ld fuera de [%ld,%ld]\n", e->id, v, (long)e->val_min, (long)e->val_max); } bad++; }
    }
    Dbg_Printf("config %s out_of_range=%d\n", bad ? "WARN" : "PASS", bad);
    const uint32_t gap = Instr_StackHeapGapMin();
    Dbg_Printf("memory %s gap_min=%lu\n", gap > 2048u ? "PASS" : "WARN", (unsigned long)gap);
    uint32_t isr, psv;
    Instr_GetLoad(&isr, &psv, NULL, NULL, NULL);
    Dbg_Printf("cpu %s isr_pm=%lu psv_pm=%lu\n", (isr + psv) < 850u ? "PASS" : "WARN", (unsigned long)isr, (unsigned long)psv);
    Dbg_Printf("touch %s\n", ts.tp->present ? "PASS" : "WARN no detectado");
    Dbg_Printf("blackbox fault=%u hang=%u\n", Bb_LastFault() ? 1u : 0u, Bb_LastHang() ? 1u : 0u);
    Dbg_Printf("selftest fails=%d\n", fails);
    return DBG_DONE;
}

/* ================================================================ maintenance / features */
static int c_reboot(DbgCall* c)
{
    const char* w = arg(c, 0);
    Dbg_TxSafetyStop("reboot");
    if (w && strcmp(w, "safe") == 0) { Dbg_RequestSafeBoot(); }
    if (w && strcmp(w, "dfu") == 0)  { Dbg_RebootDfu(); }
    Board_Reboot();
    return DBG_DONE;
}
static int c_feature(DbgCall* c)
{
    const char* n = arg(c, 0);
    if (!n) {
        Dbg_Printf("iq96=%u (activo=%u, al reiniciar) scope_clean=%u scope_center=%u hang_reset=%u safe_boot=%u\n", ts.ea2oy_iq96,
                   Iq96_Active(), ts.ea2oy_scope_clean, ts.ea2oy_scope_center, Bb_HangReset(), Dbg_SafeBoot());
        Dbg_Printf("usb: hub=%d teclado=%d pendrive=%d\n", UsbHub_HasHub(), UsbHub_HasKeyboard(), LogFs_IsMounted() ? 1 : 0);
        return DBG_DONE;
    }
    if (g_dbg.perm < DBG_PERM_CONTROL) { return Dbg_Fail(3, "requiere 'unlock control'"); }
    const long v = arg(c, 1) ? (strcmp(arg(c, 1), "on") == 0 ? 1 : strcmp(arg(c, 1), "off") == 0 ? 0 : num(arg(c, 1))) : 1;
    if (strcmp(n, "iq96") == 0)              { ts.ea2oy_iq96 = v ? 1u : 0u; }
    else if (strcmp(n, "scope_clean") == 0)  { ts.ea2oy_scope_clean = (uint8_t)(v > 2 ? 2 : v); }
    else if (strcmp(n, "scope_center") == 0) { ts.ea2oy_scope_center = v ? 1u : 0u; }
    else if (strcmp(n, "hang_reset") == 0)   { Bb_SetHangReset((uint8_t)(v != 0)); }
    else { return Dbg_Fail(4, "funcion: iq96 scope_clean scope_center hang_reset"); }
    return DBG_DONE;
}

/* TX for tests: time-limited tune carrier, cut on session end / USB loss */
static uint32_t s_tx_until;
static uint8_t  s_dummy_ok;
void Dbg_TxSafetyStop(const char* why)
{
    if (s_tx_until == 0u) { return; }
    s_tx_until = 0u;
    if (ts.tune) { UiV2Radio_ToggleTune(); }
    Bb_Event(BBE_TX_SAFETY, 0, 0);
    Bb_Log(BBM_TX, BBL_WARN, "debug TX stop: %s", why);
}
void Dbg_TxSafetyPoll(void)
{
    if (s_tx_until == 0u) { return; }
    if ((int32_t)(HAL_GetTick() - s_tx_until) >= 0) { Dbg_TxSafetyStop("timeout"); }
    else if (!g_dbg.active) { Dbg_TxSafetyStop("no session"); }
    else if (!ts.tune) { s_tx_until = 0u; }   /* stopped by the operator */
}
static int c_tx(DbgCall* c)
{
    const char* w = arg(c, 0);
    if (!w) { return Dbg_Fail(1, "uso: tx dummyload yes | tx tune <s> | tx off"); }
    if (strcmp(w, "dummyload") == 0) { s_dummy_ok = (arg(c, 1) && strcmp(arg(c, 1), "yes") == 0) ? 1u : 0u; return DBG_DONE; }
    if (strcmp(w, "off") == 0) { Dbg_TxSafetyStop("command"); return DBG_DONE; }
    if (strcmp(w, "tune") == 0) {
        if (!s_dummy_ok) { return Dbg_Fail(12, "primero 'tx dummyload yes'"); }
        long s = arg(c, 1) ? num(arg(c, 1)) : 5;
        if (s < 1) { s = 1; }
        if (s > 30) { s = 30; }
        if (!ts.tune) { UiV2Radio_ToggleTune(); }
        if (!ts.tune) { return Dbg_Fail(13, "TX no permitido (banda, bloqueo o TX desactivado)"); }
        s_tx_until = HAL_GetTick() + (uint32_t)s * 1000u;
        Dbg_Printf("tune on for %ld s power_level=%u\n", s, ts.power_level);
        return DBG_DONE;
    }
    return Dbg_Fail(1, "uso: tx dummyload yes | tx tune <s> | tx off");
}

/* ================================================================ screenshot (LCD spy, strips) */
#define SHOT_ROWS 8
static uint16_t* s_shot;
static volatile uint16_t s_spy_y0;
static uint16_t s_wx, s_ww, s_wy, s_wh, s_cx, s_cy;

void Dbg_LcdSpyWindow(uint16_t x, uint16_t w, uint16_t y, uint16_t h) { s_wx = x; s_ww = w ? w : 1u; s_wy = y; s_wh = h; s_cx = 0u; s_cy = 0u; }

static inline void spy_put(uint16_t px)
{
    const uint16_t y = (uint16_t)(s_wy + s_cy), x = (uint16_t)(s_wx + s_cx);
    if (y >= s_spy_y0 && y < s_spy_y0 + SHOT_ROWS && x < GFX_SCR_W) { s_shot[(y - s_spy_y0) * GFX_SCR_W + x] = px; }
    if (++s_cx >= s_ww) { s_cx = 0u; s_cy++; }
}
void Dbg_LcdSpyPixels(const uint16_t* px, uint32_t len)
{
    if (!s_shot) { return; }
    const uint32_t row_end = (uint32_t)s_wy + s_cy + (s_cx + len) / s_ww;
    if (row_end < s_spy_y0 || (uint32_t)s_wy + s_cy >= (uint32_t)s_spy_y0 + SHOT_ROWS) {
        const uint32_t pos = s_cx + len;
        s_cy = (uint16_t)(s_cy + pos / s_ww); s_cx = (uint16_t)(pos % s_ww);
        return;
    }
    for (uint32_t i = 0; i < len; i++) { spy_put(px[i]); }
}
void Dbg_LcdSpyColor(uint16_t col, uint32_t len)
{
    if (!s_shot) { return; }
    for (uint32_t i = 0; i < len; i++) { spy_put(col); }
}
void Dbg_ShotAbort(void) { g_dbg_lcd_spy = 0u; if (s_shot) { free(s_shot); s_shot = NULL; } }
void Dbg_ShotPoll(void) { }

static int c_lcd_shot(DbgCall* c)
{
    /* u.n.a = strip y0, u.n.b = byte offset inside the strip being sent (0 = strip not captured yet) */
    if (c->step == 0u) {
        if (!UiV2_IsActive()) { return Dbg_Fail(10, "solo con la UI v2"); }
        s_shot = (uint16_t*)malloc(GFX_SCR_W * SHOT_ROWS * 2u);
        if (!s_shot) { return Dbg_Fail(6, "sin memoria"); }
        Dbg_Printf("shot w=%u h=%u fmt=rgb565le\n", GFX_SCR_W, GFX_SCR_H);
        c->u.n.a = 0u; c->u.n.b = 0u; c->u.n.c = 0u;
        return DBG_MORE;
    }
    if (c->u.n.c == 0u) {
        /* capture one strip by repainting the current screen with the spy on */
        memset(s_shot, 0, GFX_SCR_W * SHOT_ROWS * 2u);
        s_spy_y0 = (uint16_t)c->u.n.a;
        g_dbg_lcd_spy = 1u;
        const Screen* s = Screen_Current();
        if (s && s->draw_full) { s->draw_full(); }
        UiV2_Update();
        g_dbg_lcd_spy = 0u;
        c->u.n.c = 1u; c->u.n.b = 0u;
    }
    const uint32_t strip_bytes = GFX_SCR_W * SHOT_ROWS * 2u;
    for (int k = 0; k < 3 && c->u.n.b < strip_bytes && Dbg_Space() > 300u; k++) {
        uint32_t n = strip_bytes - c->u.n.b;
        if (n > 192u) { n = 192u; }
        Dbg_BinLine(c->u.n.a * GFX_SCR_W * 2u + c->u.n.b, (const uint8_t*)s_shot + c->u.n.b, (int)n);
        c->u.n.b += n;
    }
    if (c->u.n.b < strip_bytes) { return DBG_MORE; }
    c->u.n.c = 0u;
    c->u.n.a += SHOT_ROWS;
    if (c->u.n.a < GFX_SCR_H) { return DBG_MORE; }
    Dbg_ShotAbort();
    Dbg_Printf("=end %lu %08lX\n", (unsigned long)(GFX_SCR_W * GFX_SCR_H * 2u), (unsigned long)Dbg_BinCrc32());
    return DBG_DONE;
}
static int c_lcd_redraw(DbgCall* c) { (void)c; const Screen* s = Screen_Current(); if (s && s->draw_full) { s->draw_full(); } return DBG_DONE; }

/* ================================================================ command table */
#define R DBG_PERM_READ
#define C DBG_PERM_CONTROL
#define D DBG_PERM_DANGER
static const DbgCmd k_cmds[] = {
    { "hello", R, c_hello, "", "version, protocolo, permisos" },
    { "t1", R, c_t1, "[log [clear] | pulse <ms> | send | pull down|up|none | tunepull up|none]", "Elecraft T1: estado; log de flancos; pulse/send/pull con 'unlock control' (la radio NO transmite)" },
    { "help", R, c_help, "[comando]", "esta ayuda" },
    { "exit", R, c_exit, "", "cerrar la sesion (vuelve el CAT)" },
    { "unlock", R, c_unlock, "control|danger", "subir permisos de la sesion" },
    { "lock", R, c_lock, "", "volver a solo lectura" },
    { "echo", R, c_echo, "on|off", "eco para uso a mano" },
    { "timeout", R, c_timeout, "<s>", "cierre por inactividad (0 = 600 s)" },
    { "sys", R, c_sys, "", "identidad, hardware, arranques, motivo de reinicio" },
    { "perf profile", R, c_profile, "[s]", "perfilador: direcciones donde se va la CPU" },
    { "perf", R, c_perf, "", "carga de CPU (audio, PendSV, bucle) y marcas" },
    { "mem", R, c_mem, "", "RAM, heap, pila, CCM" },
    { "stat", R, c_stat, "", "estadisticas de la sesion USB" },
    { "trace clear", C, c_trace_clear, "", "vaciar eventos" },
    { "trace stream", R, c_trace_stream, "on|off", "eventos en directo (!ev)" },
    { "trace", R, c_trace, "[n]", "ultimos eventos de la caja negra" },
    { "log show", R, c_log_show, "", "mensajes de los modulos" },
    { "log level", R, c_log_level, "[mod|all lvl]", "niveles off|err|warn|info|debug" },
    { "log stream", R, c_log_stream, "on|off", "mensajes en directo (!log)" },
    { "log dump", R, c_log_dump, "", "libro de guardia en ADIF" },
    { "log count", R, c_log_count, "", "QSOs guardados" },
    { "crash clear", C, c_crash_clear, "[all]", "borrar registros (all = tambien EEPROM)" },
    { "crash history", R, c_crash_hist, "", "historial de fallos en EEPROM" },
    { "crash", R, c_crash, "", "ultimo fallo y ultimo cuelgue" },
    { "hang reset", C, c_hang_reset, "on|off", "reiniciar la radio al detectar un cuelgue" },
    { "pc", R, c_pc, "", "ultimas direcciones interrumpidas por el audio" },
    { "vars", R, c_vars, "[patron*]", "lista de variables" },
    { "get", R, c_get, "[patron*]", "leer variables (sin argumento: todas)" },
    { "snapshot", R, c_get, "", "estado completo (= get *)" },
    { "set", C, c_set, "<var> <valor>", "escribir una variable (RAM)" },
    { "watch", R, c_watch, "<v1,v2,..> [hz] | off", "telemetria periodica (!w)" },
    { "freq", R, c_freq, "[hz]", "leer o fijar frecuencia" },
    { "mode", R, c_mode, "[usb|lsb|cw|am|sam|fm|digi|next]", "leer o fijar modo" },
    { "band", R, c_band, "[nombre]", "leer o cambiar de banda (memoria de banda del VFO activo)" },
    { "step", C, c_step, "up|down", "paso de sintonia" },
    { "key", C, c_key, "[tecla] [hold]", "pulsar una tecla fisica" },
    { "enc", C, c_enc, "1|2|3|f <pasos>", "girar un mando" },
    { "touch", R, c_touch, "[x y [hold]]", "leer el tactil o tocar la pantalla" },
    { "ui", R, c_ui, "", "pantalla actual" },
    { "jtty", R, c_jtty, "", "receptor JTTY: tramas, candidatos, perdidas y tiempo de CPU" },
    { "toast", C, c_toast, "\"texto\"", "mensaje en pantalla" },
    { "cfg list", R, c_cfg_list, "", "toda la configuracion" },
    { "cfg diff", R, c_cfg_diff, "", "solo lo distinto de fabrica" },
    { "cfg export", R, c_cfg_export, "", "configuracion como texto id=valor" },
    { "cfg get", R, c_cfg_get, "<id>", "leer un valor" },
    { "cfg set", C, c_cfg_set, "<id> <valor>", "cambiar un valor (RAM, con limites)" },
    { "cfg save", D, c_cfg_save, "", "guardar la configuracion en EEPROM" },
    { "ee map", R, c_ee_map, "", "mapa de la EEPROM" },
    { "ee read", R, c_ee_read, "<addr> <len>", "volcado binario" },
    { "ee write", D, c_ee_write, "<addr> <hex>", "escribir bytes" },
    { "ee check", R, c_ee_check, "", "estado de las regiones" },
    { "lcd shot", R, c_lcd_shot, "", "captura de pantalla (RGB565)" },
    { "lcd redraw", C, c_lcd_redraw, "", "repintar la pantalla" },
    { "cap list", R, c_cap_list, "", "fuentes de captura" },
    { "cap start", R, c_cap_start, "iq|iq96|audio [n]", "armar captura de muestras" },
    { "cap status", R, c_cap_status, "", "estado de la captura" },
    { "cap get", R, c_cap_get, "[offset]", "descargar la captura" },
    { "cap fft", R, c_cap_fft, "", "bins del espectro" },
    { "cap wfall", R, c_cap_wfall, "", "cascada en bruto" },
    { "dsp gen", C, c_gen, "<hz> [dbfs] | off", "generador de prueba en la entrada IQ" },
    { "codec reg", D, c_codec, "<n> <valor>", "escribir registro del WM8731" },
    { "bench", R, c_bench, "[fft|hb96|all]", "tiempo de algoritmos en la radio" },
    { "scope", R, c_scope, "[cal]", "pico central: estado o calibrar" },
    { "dec", R, c_dec, "", "texto del decodificador" },
    { "timesync", R, c_timesync, "", "hora UTC y sincronizacion" },
    { "selftest", R, c_selftest, "", "autodiagnostico" },
    { "feature", R, c_feature, "[nombre on|off|n]", "funciones experimentales" },
    { "tx", D, c_tx, "dummyload yes | tune <s> | off", "TX de prueba con limite de tiempo" },
    { "reboot", D, c_reboot, "[safe|dfu]", "reiniciar (safe = sin experimentales, dfu = modo actualizacion)" },
};
#define NCMDS ((int)(sizeof k_cmds / sizeof k_cmds[0]))

const DbgCmd* Dbg_FindCmd(int argc, char** argv, int* sub)
{
    /* longest match first: the table lists multi-word commands before their single-word prefix */
    for (int i = 0; i < NCMDS; i++) {
        const char* n = k_cmds[i].name;
        int w = 0;
        const char* p = n;
        int ok = 1;
        while (*p && ok) {
            const char* sp = strchr(p, ' ');
            size_t len = sp ? (size_t)(sp - p) : strlen(p);
            if (w >= argc || strlen(argv[w]) != len || strncmp(argv[w], p, len) != 0) { ok = 0; break; }
            w++;
            p = sp ? sp + 1 : p + len;
        }
        if (ok) { *sub = w; return &k_cmds[i]; }
    }
    return NULL;
}

static int c_help(DbgCall* c)
{
    static const char* pn[] = { "", " [control]", " [danger]" };
    const char* f = arg(c, 0);
    int i = c->u.it.idx;
    for (; i < NCMDS && Dbg_Space() > 160u; i++) {
        if (f && strncmp(k_cmds[i].name, f, strlen(f)) != 0) { continue; }
        Dbg_Printf("%-14s %-22s %s%s\n", k_cmds[i].name, k_cmds[i].args, k_cmds[i].help, pn[k_cmds[i].perm]);
    }
    c->u.it.idx = i;
    if (i < NCMDS) { return DBG_MORE; }
    if (!f) { Dbg_Puts("emergencia (aunque el bucle este colgado): !!ping !!pc !!perf !!state !!trace !!safe !!reset !!dfu\n"); }
    (void)argi;
    return DBG_DONE;
}
