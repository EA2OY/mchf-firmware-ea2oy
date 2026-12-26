/* EA2OY fork - P3 PC unit tests & simulator renders for Menu v2 + Quick Menu + Touch. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "lcd_sim.h"
#include "gfx.h"
#include "gfx_theme.h"
#include "gfx_fonts_gen.h"
#include "widgets.h"
#include "menu_v2.h"
#include "quick_menu.h"

static int g_fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fails++; } } while (0)
#define CHECK_STR(a, b) do { if (strcmp((a), (b)) != 0) { \
    printf("FAIL %s:%d: '%s' != '%s'\n", __FILE__, __LINE__, (a), (b)); g_fails++; } } while (0)

/* ---- Mocked UHSDR MenuDescriptor / MenuGroupDescriptor model ---- */

typedef struct {
    uint16_t menuId;
    uint16_t kind;
    uint16_t number;
    volatile int* enabled;   /* matches UHSDR typedef int bool */
    const char* label;
    const char* help;        /* optional test help */
} MockMenuDescriptor;

typedef struct {
    const MockMenuDescriptor* entries;
} MockMenuGroupDescriptor;

enum {
    MGRP_TOP = 0,
    MGRP_CONFIG,
    MGRP_DISPLAY,
    MGRP_SYSINFO,
    MGRP_COUNT
};

enum {
    MITEM_NR_STRENGTH = 1,
    MITEM_AGC_MODE,
    MITEM_NB_SETTING,
    MITEM_TX_DISABLE,
    MITEM_BACKUP_CFG,
    MITEM_DISP_STEP_MARKER,
    MITEM_DISP_SCOPE_SPEED,
    MITEM_DISP_SCOPE_CLR,
    MITEM_DISP_WFALL_SPEED,
    MITEM_DISP_WFALL_CONTRAST,
    MITEM_DISP_DBM_MODE,
    MITEM_DISP_DBM_CAL,
    MITEM_DISP_SMETER_ATK,
    MITEM_DISP_SMETER_DEC,
    MITEM_DISP_INV_SCROLL,
    MITEM_DISP_AUTO_BLANK,
    MITEM_DISP_FILTER_BW
};

enum {
    MINFO_FW = 0,
    MINFO_CPU,
    MINFO_TP
};

typedef struct {
    int nr_strength;
    int agc_mode;
    int nb_level;
    int tx_disable;
    int backup_done;
    int hidden_flag;
    int step_marker;
    int scope_speed;
    int scope_clr;
    int wfall_speed;
    int wfall_contrast;
    int dbm_mode;
    int dbm_cal;
    int sm_atk;
    int sm_dec;
    int inv_scroll;
    int auto_blank;
    int filter_bw;
    int exit_count;
} MockRadioState;

static MockRadioState g_radio;

static const MockMenuDescriptor g_top_entries[] = {
    { MGRP_TOP, MENUV2_KIND_GROUP, MGRP_CONFIG,  NULL, "Config",       "General & RF configuration" },
    { MGRP_TOP, MENUV2_KIND_GROUP, MGRP_SYSINFO, NULL, "System Info",  "Hardware & firmware status" },
    { MGRP_TOP, MENUV2_KIND_ITEM,  MITEM_NR_STRENGTH, NULL, "DSP NR Strength", "Noise reduction level (0..200)" },
    { MGRP_TOP, MENUV2_KIND_ITEM,  MITEM_AGC_MODE,    NULL, "AGC WDSP Mode",   "FAST / MED / SLOW / LONG" },
    { MGRP_TOP, MENUV2_KIND_STOP,  0, NULL, NULL, NULL }
};

static const MockMenuDescriptor g_config_entries[] = {
    { MGRP_CONFIG, MENUV2_KIND_GROUP, MGRP_DISPLAY,    NULL, "Display",        "Display & spectrum options" },
    { MGRP_CONFIG, MENUV2_KIND_ITEM,  MITEM_NB_SETTING,NULL, "RX NB Setting",  "Noise blanker threshold" },
    { MGRP_CONFIG, MENUV2_KIND_ITEM,  MITEM_TX_DISABLE,&g_radio.hidden_flag, "Hidden Item", NULL },
    { MGRP_CONFIG, MENUV2_KIND_ITEM,  MITEM_TX_DISABLE,NULL, "Transmit Disable","Disable all RF TX" },
    { MGRP_CONFIG, MENUV2_KIND_ITEM,  MITEM_BACKUP_CFG,NULL, "Backup Config",  "Copy EEPROM config to flash" },
    { MGRP_CONFIG, MENUV2_KIND_STOP,  0, NULL, NULL, NULL }
};

static const MockMenuDescriptor g_display_entries[] = {
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_STEP_MARKER,   NULL, "Step Size Marker",     "Show step underline" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_SCOPE_SPEED,   NULL, "Scope 1/Speed",        "0=off, lower=faster" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_SCOPE_CLR,     NULL, "Scope Trace Colour",   "Spectrum trace colour" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_WFALL_SPEED,   NULL, "Wfall 1/Speed",        "Waterfall refresh divider" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_WFALL_CONTRAST,NULL, "Wfall Contrast",       "Waterfall dynamic range" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_DBM_MODE,      NULL, "dBm display",          "dBm or dBm/Hz readout" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_DBM_CAL,       NULL, "dBm calibrate",        "Offset in dB" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_SMETER_ATK,    NULL, "S-Meter Attack",       "Rising response alpha" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_SMETER_DEC,    NULL, "S-Meter Decay",        "Falling response alpha" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_INV_SCROLL,    NULL, "Menu Inverse Scroll",  "Invert ENC2/ENC3 direction" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_AUTO_BLANK,    NULL, "LCD Auto Blank",       "Screen sleep timeout" },
    { MGRP_DISPLAY, MENUV2_KIND_ITEM, MITEM_DISP_FILTER_BW,     NULL, "Filter BW Display",    "Filter bar colour" },
    { MGRP_DISPLAY, MENUV2_KIND_STOP, 0, NULL, NULL, NULL }
};

static const MockMenuDescriptor g_sysinfo_entries[] = {
    { MGRP_SYSINFO, MENUV2_KIND_INFO, MINFO_FW,  NULL, "Firmware",    NULL },
    { MGRP_SYSINFO, MENUV2_KIND_INFO, MINFO_CPU, NULL, "CPU",         NULL },
    { MGRP_SYSINFO, MENUV2_KIND_INFO, MINFO_TP,  NULL, "Touchscreen", NULL },
    { MGRP_SYSINFO, MENUV2_KIND_TEXT, 0,         NULL, "EA2OY Custom v0.6", NULL },
    { MGRP_SYSINFO, MENUV2_KIND_STOP, 0, NULL, NULL, NULL }
};

static const MockMenuGroupDescriptor g_groups[MGRP_COUNT] = {
    [MGRP_TOP]     = { g_top_entries },
    [MGRP_CONFIG]  = { g_config_entries },
    [MGRP_DISPLAY] = { g_display_entries },
    [MGRP_SYSINFO] = { g_sysinfo_entries }
};

static int clamp_step(int* v, MenuV2Mode_t mode, int var, int mn, int mx, int def, int step)
{
    if (mode == MENUV2_MODE_SETDEFAULT) {
        *v = def;
        return 1;
    }
    if (mode == MENUV2_MODE_CHANGE && var != 0) {
        *v += (var > 0 ? step : -step);
        if (*v < mn) { *v = mn; }
        if (*v > mx) { *v = mx; }
        return 1;
    }
    return 0;
}

static bool mock_get_entry(void* ctx, uint16_t group_id, int raw_index, MenuV2Entry* out)
{
    (void)ctx;
    if (group_id >= MGRP_COUNT) { return false; }
    const MockMenuDescriptor* arr = g_groups[group_id].entries;
    const MockMenuDescriptor* d = &arr[raw_index];
    if (d->kind == MENUV2_KIND_STOP) { return false; }
    out->menuId  = d->menuId;
    out->kind    = d->kind;
    out->number  = d->number;
    out->label   = d->label;
    out->help    = d->help;
    out->enabled = (d->enabled == NULL) ? true : (*d->enabled != 0);
    return true;
}

static void mock_eval_item(void* ctx, uint16_t select, MenuV2Mode_t mode, int vrow, int var,
                           char* options, int options_cap,
                           const char** txt_ptr_out, uint32_t* clr_out)
{
    MockRadioState* r = (MockRadioState*)ctx;
    *txt_ptr_out = NULL;
    *clr_out = 0xFFFFu; /* White */

    switch (select) {
    case MITEM_NR_STRENGTH:
        clamp_step(&r->nr_strength, mode, var, 0, 200, 15, 5);
        snprintf(options, (size_t)options_cap, "  %d", r->nr_strength);
        break;
    case MITEM_AGC_MODE: {
        static const char* const names[4] = { "FAST", "MED", "SLOW", "OFF" };
        clamp_step(&r->agc_mode, mode, var, 0, 3, 1, 1);
        *txt_ptr_out = names[r->agc_mode];
        if (r->agc_mode == 3) { *clr_out = 0xFD44u; } /* Orange */
        break;
    }
    case MITEM_NB_SETTING:
        clamp_step(&r->nb_level, mode, var, 0, 15, 0, 1);
        if (r->nb_level == 0) {
            *txt_ptr_out = "   OFF";
            *clr_out = 0xFD44u;
        } else {
            snprintf(options, (size_t)options_cap, "   %d", r->nb_level);
        }
        break;
    case MITEM_TX_DISABLE:
        clamp_step(&r->tx_disable, mode, var, 0, 1, 0, 1);
        *txt_ptr_out = r->tx_disable ? "    ON" : "   OFF";
        *clr_out = r->tx_disable ? 0xF9C7u : 0xFFFFu; /* Red if TX disabled */
        break;
    case MITEM_BACKUP_CFG:
        if (mode == MENUV2_MODE_SETDEFAULT || (mode == MENUV2_MODE_CHANGE && var > 0)) {
            MenuV2_SetRowStatus(vrow, "    Working", 0xF9C7u); /* simulates direct UiMenu_DisplayValue */
            r->backup_done = 1;
            *txt_ptr_out = "    Done...";
            *clr_out = 0x07E0u; /* Green */
        } else {
            *txt_ptr_out = r->backup_done ? "    Done..." : "press DEFLT";
            *clr_out = r->backup_done ? 0x07E0u : 0xFFFFu;
        }
        break;
    case MITEM_DISP_STEP_MARKER:
        clamp_step(&r->step_marker, mode, var, 0, 1, 1, 1);
        *txt_ptr_out = r->step_marker ? "    ON" : "   OFF";
        if (!r->step_marker) { *clr_out = 0xFD44u; }
        break;
    case MITEM_DISP_SCOPE_SPEED:
        clamp_step(&r->scope_speed, mode, var, 0, 10, 5, 1);
        snprintf(options, (size_t)options_cap, "    %d", r->scope_speed);
        break;
    case MITEM_DISP_SCOPE_CLR:
        clamp_step(&r->scope_clr, mode, var, 0, 2, 0, 1);
        *txt_ptr_out = (r->scope_clr == 0) ? "Cyan" : (r->scope_clr == 1 ? "Green" : "Yelw");
        *clr_out = (r->scope_clr == 0) ? 0x7FFFu : (r->scope_clr == 1 ? 0x07E0u : 0xFFE4u);
        break;
    case MITEM_DISP_WFALL_SPEED:
        clamp_step(&r->wfall_speed, mode, var, 0, 15, 5, 1);
        snprintf(options, (size_t)options_cap, "    %d", r->wfall_speed);
        break;
    case MITEM_DISP_WFALL_CONTRAST:
        clamp_step(&r->wfall_contrast, mode, var, 10, 100, 60, 5);
        snprintf(options, (size_t)options_cap, "   %d", r->wfall_contrast);
        break;
    case MITEM_DISP_DBM_MODE:
        clamp_step(&r->dbm_mode, mode, var, 0, 2, 1, 1);
        *txt_ptr_out = (r->dbm_mode == 0) ? "OFF" : (r->dbm_mode == 1 ? "dBm" : "dBm/Hz");
        break;
    case MITEM_DISP_DBM_CAL:
        clamp_step(&r->dbm_cal, mode, var, -20, 20, 0, 1);
        snprintf(options, (size_t)options_cap, "%+d dB", r->dbm_cal);
        break;
    case MITEM_DISP_SMETER_ATK:
        clamp_step(&r->sm_atk, mode, var, 1, 20, 10, 1);
        snprintf(options, (size_t)options_cap, "    %d", r->sm_atk);
        break;
    case MITEM_DISP_SMETER_DEC:
        clamp_step(&r->sm_dec, mode, var, 1, 20, 5, 1);
        snprintf(options, (size_t)options_cap, "    %d", r->sm_dec);
        break;
    case MITEM_DISP_INV_SCROLL:
        clamp_step(&r->inv_scroll, mode, var, 0, 1, 0, 1);
        *txt_ptr_out = r->inv_scroll ? "    ON" : "   OFF";
        if (!r->inv_scroll) { *clr_out = 0xFD44u; }
        break;
    case MITEM_DISP_AUTO_BLANK:
        clamp_step(&r->auto_blank, mode, var, 0, 60, 0, 5);
        if (r->auto_blank == 0) {
            *txt_ptr_out = "   OFF";
            *clr_out = 0xFD44u;
        } else {
            snprintf(options, (size_t)options_cap, "%d s", r->auto_blank);
        }
        break;
    case MITEM_DISP_FILTER_BW:
        clamp_step(&r->filter_bw, mode, var, 0, 1, 0, 1);
        *txt_ptr_out = r->filter_bw ? "Yelw" : "Blue";
        *clr_out = r->filter_bw ? 0xFFE4u : 0x529Fu;
        break;
    default:
        *txt_ptr_out = "ERR";
        *clr_out = 0xF9C7u;
        break;
    }
}

static const char* mock_eval_info(void* ctx, uint16_t info_item, uint32_t* clr_out)
{
    (void)ctx;
    *clr_out = 0xFFFFu;
    switch (info_item) {
    case MINFO_FW:  *clr_out = 0x07E0u; return "EA2OY 0.6";
    case MINFO_CPU: return "STM32F407";
    case MINFO_TP:  *clr_out = 0x07E0u; return "Present";
    default:        *clr_out = 0xF9C7u; return "Unknown";
    }
}

static void mock_on_exit(void* ctx)
{
    MockRadioState* r = (MockRadioState*)ctx;
    r->exit_count++;
}

static void reset_mock_radio(void)
{
    memset(&g_radio, 0, sizeof(g_radio));
    g_radio.nr_strength    = 15;
    g_radio.agc_mode       = 1;
    g_radio.nb_level       = 0;
    g_radio.tx_disable     = 0;
    g_radio.hidden_flag    = 0;
    g_radio.step_marker    = 1;
    g_radio.scope_speed    = 5;
    g_radio.wfall_speed    = 5;
    g_radio.wfall_contrast = 60;
    g_radio.dbm_mode       = 1;
    g_radio.sm_atk         = 10;
    g_radio.sm_dec         = 5;
}

static const MenuV2Backend g_menu_backend = {
    &g_radio,
    "Menu",
    mock_get_entry,
    mock_eval_item,
    mock_eval_info,
    mock_on_exit
};

/* ---- Mock Quick Menu backend ---- */

typedef struct {
    QuickMenuMode_t mode;
    int nr_on, nr_val;
    int nb_val;
    int agc;
    int filter;
    int power;
    int att_pre;
    int wpm;
    int cw_dec;
    int sidetone;
    int ftx_proto;
    int ftx_auto;
    int ftx_even;
    int sstv_mode;
    int open_menu_cnt;
    int close_cnt;
    int time_sync_cnt;
} MockQmState;

static MockQmState g_qm;

static QuickMenuMode_t qm_get_mode(void* ctx) { return ((MockQmState*)ctx)->mode; }

static void qm_get_value(void* ctx, QuickMenuMode_t mode, uint16_t opt_id,
                         char* val_out, int val_cap, MenuV2Color_t* clr_out)
{
    MockQmState* s = (MockQmState*)ctx;
    (void)mode;
    *clr_out = MENUV2_CLR_NORMAL;
    switch (opt_id) {
    case QM_OPT_NR:
        if (!s->nr_on) { snprintf(val_out, (size_t)val_cap, "OFF"); *clr_out = MENUV2_CLR_DIM; }
        else { snprintf(val_out, (size_t)val_cap, "ON (%d)", s->nr_val); *clr_out = MENUV2_CLR_OK; }
        break;
    case QM_OPT_NB:
        if (s->nb_val == 0) { snprintf(val_out, (size_t)val_cap, "OFF"); *clr_out = MENUV2_CLR_DIM; }
        else { snprintf(val_out, (size_t)val_cap, "LVL %d", s->nb_val); *clr_out = MENUV2_CLR_WARN; }
        break;
    case QM_OPT_AGC: {
        static const char* const agcs[4] = { "FAST", "MED", "SLOW", "OFF" };
        snprintf(val_out, (size_t)val_cap, "%s", agcs[s->agc & 3]);
        *clr_out = (s->agc == 3) ? MENUV2_CLR_WARN : MENUV2_CLR_ACCENT;
        break;
    }
    case QM_OPT_FILTER: {
        static const char* const flts[4] = { "500 Hz", "1.8 kHz", "2.4 kHz", "3.2 kHz" };
        snprintf(val_out, (size_t)val_cap, "%s", flts[s->filter & 3]);
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    }
    case QM_OPT_POWER: {
        static const char* const pwrs[4] = { "0.5 W", "1 W", "2 W", "5 W" };
        snprintf(val_out, (size_t)val_cap, "%s", pwrs[s->power & 3]);
        *clr_out = (s->power == 3) ? MENUV2_CLR_WARN : MENUV2_CLR_OK;
        break;
    }
    case QM_OPT_ATT_PRE: {
        static const char* const rf[3] = { "ATT -10", "0 dB", "PRE +10" };
        snprintf(val_out, (size_t)val_cap, "%s", rf[s->att_pre % 3]);
        *clr_out = (s->att_pre == 2) ? MENUV2_CLR_OK : MENUV2_CLR_NORMAL;
        break;
    }
    case QM_OPT_THEME: {
        static const char* const th[3] = { "Dark", "Hi-Con", "Night Red" };
        snprintf(val_out, (size_t)val_cap, "%s", th[Gfx_GetTheme() % 3]);
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    }
    case QM_OPT_TIME_SYNC:
        snprintf(val_out, (size_t)val_cap, "+/-0.1s FT8");
        *clr_out = MENUV2_CLR_OK;
        break;
    case QM_OPT_CW_WPM:
        snprintf(val_out, (size_t)val_cap, "%d WPM", s->wpm);
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_CW_DECODER:
        snprintf(val_out, (size_t)val_cap, s->cw_dec ? "ON" : "OFF");
        *clr_out = s->cw_dec ? MENUV2_CLR_OK : MENUV2_CLR_DIM;
        break;
    case QM_OPT_CW_SIDETONE:
        snprintf(val_out, (size_t)val_cap, "%d Hz", s->sidetone);
        break;
    case QM_OPT_CW_BEACON:
        snprintf(val_out, (size_t)val_cap, "READY");
        *clr_out = MENUV2_CLR_DIM;
        break;
    case QM_OPT_FTX_PROTO:
        snprintf(val_out, (size_t)val_cap, s->ftx_proto ? "FT4 (7.5s)" : "FT8 (15s)");
        *clr_out = MENUV2_CLR_ACCENT;
        break;
    case QM_OPT_FTX_AUTO: {
        static const char* const am[3] = { "MANUAL", "SEMI", "AUTO" };
        snprintf(val_out, (size_t)val_cap, "%s", am[s->ftx_auto % 3]);
        *clr_out = s->ftx_auto ? MENUV2_CLR_OK : MENUV2_CLR_NORMAL;
        break;
    }
    case QM_OPT_FTX_PARITY:
        snprintf(val_out, (size_t)val_cap, s->ftx_even ? "EVEN (00/30)" : "ODD (15/45)");
        break;
    case QM_OPT_SSTV_MODE:
        snprintf(val_out, (size_t)val_cap, s->sstv_mode ? "Robot36" : "Auto VIS");
        break;
    case QM_OPT_SSTV_SAVE:
        snprintf(val_out, (size_t)val_cap, "USB READY");
        *clr_out = MENUV2_CLR_OK;
        break;
    default:
        snprintf(val_out, (size_t)val_cap, "OK");
        break;
    }
}

static void qm_adjust(void* ctx, QuickMenuMode_t mode, uint16_t opt_id, int delta)
{
    MockQmState* s = (MockQmState*)ctx;
    (void)mode;
    int step = (delta == 0) ? 1 : (delta > 0 ? 1 : -1);
    switch (opt_id) {
    case QM_OPT_NR:
        if (delta == 0) { s->nr_on = !s->nr_on; }
        else { s->nr_val += step * 5; if (s->nr_val < 5) s->nr_val = 5; if (s->nr_val > 100) s->nr_val = 100; }
        break;
    case QM_OPT_NB:
        if (delta == 0) { s->nb_val = (s->nb_val == 0) ? 5 : 0; }
        else { s->nb_val = (s->nb_val + step + 16) % 16; }
        break;
    case QM_OPT_AGC:      s->agc = (s->agc + step + 4) % 4; break;
    case QM_OPT_FILTER:   s->filter = (s->filter + step + 4) % 4; break;
    case QM_OPT_POWER:    s->power = (s->power + step + 4) % 4; break;
    case QM_OPT_ATT_PRE:  s->att_pre = (s->att_pre + step + 3) % 3; break;
    case QM_OPT_THEME:    Gfx_SetTheme((Gfx_GetTheme() + step + GFX_THEME_COUNT) % GFX_THEME_COUNT); break;
    case QM_OPT_TIME_SYNC:s->time_sync_cnt++; break;
    case QM_OPT_CW_WPM:   s->wpm += step; if (s->wpm < 5) s->wpm = 5; if (s->wpm > 40) s->wpm = 40; break;
    case QM_OPT_CW_DECODER: s->cw_dec = !s->cw_dec; break;
    case QM_OPT_FTX_PROTO: s->ftx_proto = !s->ftx_proto; break;
    case QM_OPT_FTX_AUTO:  s->ftx_auto = (s->ftx_auto + step + 3) % 3; break;
    case QM_OPT_FTX_PARITY:s->ftx_even = !s->ftx_even; break;
    default: break;
    }
}

static void qm_on_open_menu(void* ctx) { ((MockQmState*)ctx)->open_menu_cnt++; }
static void qm_on_close(void* ctx)     { ((MockQmState*)ctx)->close_cnt++; }

static void reset_mock_qm(void)
{
    memset(&g_qm, 0, sizeof(g_qm));
    g_qm.mode      = QM_MODE_SSB;
    g_qm.nr_on     = 1;
    g_qm.nr_val    = 20;
    g_qm.agc       = 1;
    g_qm.filter    = 2;
    g_qm.power     = 3;
    g_qm.att_pre   = 1;
    g_qm.wpm       = 22;
    g_qm.cw_dec    = 1;
    g_qm.sidetone  = 650;
    g_qm.ftx_auto  = 1;
    g_qm.ftx_even  = 1;
}

static const QuickMenuBackend g_qm_backend = {
    &g_qm, qm_get_mode, qm_get_value, qm_adjust, qm_on_open_menu, qm_on_close
};

/* ---- Unit tests ---- */

static void test_menu_v2(void)
{
    reset_mock_radio();
    Gfx_SetTheme(GFX_THEME_DARK);
    MenuV2_Init(&g_menu_backend);
    MenuV2_Screen.enter();

    /* Top group has 4 entries */
    CHECK(MenuV2_VisibleCount() == 4);
    CHECK(MenuV2_Depth() == 0);
    CHECK_STR(MenuV2_Breadcrumb(), "Menu");

    /* Differential no-op update writes 0 pixels */
    Sim_ResetStats();
    MenuV2_Screen.update();
    CHECK(Sim_PixelsWritten() == 0);

    /* Move cursor via ENC2 -> differential redraw writes < 1/3 of screen (2 rows + counter + footer + 1 softkey) */
    Sim_ResetStats();
    MenuV2_Screen.on_enc(UIV2_ENC2, +2); /* selects DSP NR Strength */
    CHECK(MenuV2_SelectedIndex() == 2);
    CHECK(Sim_PixelsWritten() > 0 && Sim_PixelsWritten() < (SIM_W * SIM_H) / 3);

    /* Move cursor between two items (same softkey state) -> < 1/4 of screen */
    Sim_ResetStats();
    MenuV2_Screen.on_enc(UIV2_ENC2, +1); /* AGC WDSP Mode */
    CHECK(MenuV2_SelectedIndex() == 3);
    CHECK(Sim_PixelsWritten() > 0 && Sim_PixelsWritten() < (SIM_W * SIM_H) / 4);
    MenuV2_Screen.on_enc(UIV2_ENC2, -1); /* back to DSP NR Strength */
    CHECK(MenuV2_SelectedIndex() == 2);

    /* Edit value via ENC3 -> trims leading spaces & updates row only */
    char val[32];
    uint8_t clr = 0;
    Sim_ResetStats();
    MenuV2_Screen.on_enc(UIV2_ENC3, +1);
    CHECK(g_radio.nr_strength == 20);
    CHECK(MenuV2_GetRowCached(2, NULL, 0, val, sizeof(val), &clr));
    CHECK_STR(val, "20");
    CHECK(Sim_PixelsWritten() > 0 && Sim_PixelsWritten() < (SIM_W * SIM_H) / 8);

    /* F4 DEFAULT restores 15 */
    MenuV2_Screen.on_key(UIV2_KEY_F4, false);
    CHECK(g_radio.nr_strength == 15);
    CHECK(MenuV2_GetRowCached(2, NULL, 0, val, sizeof(val), &clr));
    CHECK_STR(val, "15");

    /* Navigate into Config -> Display via touch */
    CHECK(MenuV2_OnTouch(80, 20 + 0 * 20 + 10, false)); /* selects Config (idx 0) */
    CHECK(MenuV2_SelectedIndex() == 0);
    CHECK(MenuV2_OnTouch(80, 20 + 0 * 20 + 10, false)); /* already selected GROUP -> opens Config */
    CHECK(MenuV2_Depth() == 1);
    CHECK_STR(MenuV2_Breadcrumb(), "Menu > Config");
    /* Config has 5 raw entries, 1 disabled (hidden_flag=0) -> 4 visible */
    CHECK(MenuV2_VisibleCount() == 4);

    /* Enter Display via ENC3 +1 */
    MenuV2_Screen.on_enc(UIV2_ENC3, +1);
    CHECK(MenuV2_Depth() == 2);
    CHECK_STR(MenuV2_Breadcrumb(), "Menu > Config > Display");
    CHECK(MenuV2_VisibleCount() == 12);

    /* F3 NEXT page scrolls down */
    MenuV2_Screen.on_key(UIV2_KEY_F3, false);
    CHECK(MenuV2_FirstIndex() > 0);
    /* F2 PREV long-press jumps to top */
    MenuV2_Screen.on_key(UIV2_KEY_F2, true);
    CHECK(MenuV2_SelectedIndex() == 0 && MenuV2_FirstIndex() == 0);

    /* Tap row 2 value column: first tap selects, second tap on value column increments */
    CHECK(MenuV2_OnTouch(260, 20 + 2 * 20 + 10, false));
    CHECK(MenuV2_SelectedIndex() == 2);
    CHECK(g_radio.scope_clr == 0);
    CHECK(MenuV2_OnTouch(260, 20 + 2 * 20 + 10, false));
    CHECK(g_radio.scope_clr == 1);

    /* Long-press row 2 resets to default */
    CHECK(MenuV2_OnTouch(100, 20 + 2 * 20 + 10, true));
    CHECK(g_radio.scope_clr == 0);

    /* F1 BACK returns to Config, then tap softkey F5 EXIT exits */
    MenuV2_Screen.on_key(UIV2_KEY_F1, false);
    CHECK(MenuV2_Depth() == 1);
    CHECK_STR(MenuV2_Breadcrumb(), "Menu > Config");

    /* Test MenuV2_SetRowStatus direct hook (simulating Backup Config "Working" -> "Done...") */
    MenuV2_Screen.on_enc(UIV2_ENC2, +3); /* Backup Config is row 3 */
    CHECK(MenuV2_SelectedIndex() == 3);
    MenuV2_SetRowStatus(3, "    Working", 0xF9C7u);
    CHECK(MenuV2_GetRowCached(3, NULL, 0, val, sizeof(val), &clr));
    CHECK_STR(val, "Working");
    CHECK(clr == MENUV2_CLR_ALERT);

    /* Tap softkey F5 (x=290, y=230) exits */
    CHECK(MenuV2_OnTouch(290, 230, false));
    CHECK(g_radio.exit_count == 1);
    CHECK(!MenuV2_IsActive());

    /* Test System Info group */
    MenuV2_OpenGroup(MGRP_SYSINFO, "System Info");
    MenuV2_Screen.enter();
    CHECK(MenuV2_VisibleCount() == 4);
    CHECK(MenuV2_GetRowCached(0, NULL, 0, val, sizeof(val), &clr));
    CHECK_STR(val, "EA2OY 0.6");
    CHECK(clr == MENUV2_CLR_OK);
}

static void test_quick_menu(void)
{
    reset_mock_qm();
    Gfx_SetTheme(GFX_THEME_DARK);
    QuickMenu_Init(&g_qm_backend);

    /* Verify 8 mode-specific options per profile */
    const QuickMenuItemDef* items = NULL;
    CHECK(QuickMenu_GetProfileItems(QM_MODE_SSB, &items) == 8);
    CHECK_STR(items[0].label, "Noise Reduction");
    CHECK(QuickMenu_GetProfileItems(QM_MODE_CW, &items) == 8);
    CHECK_STR(items[0].label, "Keyer Speed");
    CHECK(QuickMenu_GetProfileItems(QM_MODE_FTX, &items) == 8);
    CHECK_STR(items[0].label, "Protocol");
    CHECK(QuickMenu_GetProfileItems(QM_MODE_SSTV, &items) == 8);
    CHECK_STR(items[0].label, "SSTV Mode");

    QuickMenu_Screen.enter();
    CHECK(QuickMenu_IsActive());

    /* Differential no-op */
    Sim_ResetStats();
    QuickMenu_Screen.update();
    CHECK(Sim_PixelsWritten() == 0);

    /* Move selection via ENC2 -> redraws < 35% of screen */
    Sim_ResetStats();
    QuickMenu_Screen.on_enc(UIV2_ENC2, +1);
    CHECK(QuickMenu_SelectedIndex() == 1);
    CHECK(Sim_PixelsWritten() > 0 && Sim_PixelsWritten() < (SIM_W * SIM_H) * 35 / 100);

    /* Adjust NB via ENC3 */
    char val[24];
    QuickMenu_Screen.on_enc(UIV2_ENC3, +1);
    CHECK(g_qm.nb_val == 1);
    CHECK(QuickMenu_GetTileCached(1, NULL, 0, val, sizeof(val), NULL));
    CHECK_STR(val, "LVL 1");

    /* Tap tile 0 selects it; second tap toggles NR */
    CHECK(QuickMenu_OnTouch(40, 40, false));
    CHECK(QuickMenu_SelectedIndex() == 0);
    CHECK(g_qm.nr_on == 1);
    CHECK(QuickMenu_OnTouch(40, 40, false));
    CHECK(g_qm.nr_on == 0);

    /* Tap theme tile (idx 6 -> col 0, row 3: x=40, y=22 + 3*45 + 20 = 177) cycles theme */
    CHECK(QuickMenu_OnTouch(40, 177, false));
    CHECK(QuickMenu_SelectedIndex() == 6);
    CHECK(QuickMenu_OnTouch(40, 177, false));
    CHECK(Gfx_GetTheme() == GFX_THEME_HIGH_CONTRAST);

    /* Softkeys F4 MENU and F5 CLOSE */
    CHECK(QuickMenu_OnTouch(220, 230, false));
    CHECK(g_qm.open_menu_cnt == 1);
    CHECK(QuickMenu_OnTouch(290, 230, false));
    CHECK(g_qm.close_cnt == 1);
    CHECK(!QuickMenu_IsActive());
}

/* ---- Simulator PNG/PPM renders ---- */

static void save_ppm(const char* dir, const char* name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    if (Sim_WritePPM(path) != 0) {
        printf("FAIL: cannot write %s\n", path);
        g_fails++;
    }
}

static void render_sim_screenshots(const char* outdir)
{
    /* 1. Menu v2 top level (Dark) */
    reset_mock_radio();
    Gfx_SetTheme(GFX_THEME_DARK);
    MenuV2_Init(&g_menu_backend);
    MenuV2_DrawFull();
    save_ppm(outdir, "p3_menu_top_dark");

    /* 2. Menu v2 nested "Menu > Config > Display" with modified & coloured values (Dark) */
    MenuV2_OnKey(UIV2_KEY_F4, false); /* enter Config */
    MenuV2_OnKey(UIV2_KEY_F4, false); /* enter Display */
    MenuV2_OnEncoder(UIV2_ENC2, +2);  /* Scope Trace Colour */
    MenuV2_OnEncoder(UIV2_ENC3, +1);  /* Green (modified) */
    MenuV2_OnEncoder(UIV2_ENC2, +4);  /* dBm calibrate */
    MenuV2_OnEncoder(UIV2_ENC3, +2);  /* +2 dB (modified) */
    MenuV2_OnEncoder(UIV2_ENC2, -3);  /* highlight Wfall 1/Speed */
    save_ppm(outdir, "p3_menu_display_dark");

    /* 3. Same nested menu in Night-Red theme */
    Gfx_SetTheme(GFX_THEME_NIGHT_RED);
    MenuV2_DrawFull();
    save_ppm(outdir, "p3_menu_display_night_red");

    /* 4. Menu v2 direct row status hook ("Working" alert pill on selected row) */
    Gfx_SetTheme(GFX_THEME_DARK);
    MenuV2_Init(&g_menu_backend);
    MenuV2_DrawFull();
    MenuV2_OnKey(UIV2_KEY_F4, false); /* Config */
    MenuV2_OnEncoder(UIV2_ENC2, +2);  /* Transmit Disable -> enable red ON */
    MenuV2_OnEncoder(UIV2_ENC3, +1);
    MenuV2_OnEncoder(UIV2_ENC2, +1);  /* Backup Config */
    MenuV2_SetRowStatus(3, "    Working", 0xF9C7u);
    save_ppm(outdir, "p3_menu_status_dark");

    /* 5. Quick Menu SSB (Dark) */
    reset_mock_qm();
    Gfx_SetTheme(GFX_THEME_DARK);
    QuickMenu_Init(&g_qm_backend);
    QuickMenu_DrawFull();
    save_ppm(outdir, "p3_quick_ssb_dark");

    /* 6. Quick Menu FT8/FT4 (Dark) */
    g_qm.mode = QM_MODE_FTX;
    QuickMenu_DrawFull();
    QuickMenu_OnEncoder(UIV2_ENC2, +1); /* select Sequencer */
    save_ppm(outdir, "p3_quick_ft8_dark");

    g_qm.mode = QM_MODE_FTX2;
    QuickMenu_Update();
    save_ppm(outdir, "p3_quick_ft8_page2");

    /* 7. Quick Menu CW (Night-Red) */
    g_qm.mode = QM_MODE_CW;
    Gfx_SetTheme(GFX_THEME_NIGHT_RED);
    QuickMenu_DrawFull();
    save_ppm(outdir, "p3_quick_cw_night_red");
}

int main(int argc, char** argv)
{
    test_menu_v2();
    test_quick_menu();
    if (argc > 1 && argv[1][0]) {
        render_sim_screenshots(argv[1]);
    }
    printf(g_fails ? "P3 TESTS: %d FAILED\n" : "P3 TESTS: ALL PASSED\n", g_fails);
    return g_fails != 0;
}
