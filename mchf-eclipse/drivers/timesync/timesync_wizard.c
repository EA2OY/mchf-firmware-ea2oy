/* EA2OY fork - "HORA UTC" assistant state machine. GPLv3. */
#include "timesync_wizard.h"
#include "timesync.h"
#include <stdio.h>
#include <string.h>

static wiz_state_t  w_state;
static uint8_t      w_sel;         /* menu item, or station index in RADIO_SEL */
static uint8_t      w_field;
static tsu_civil_t  w_edit;

static const char *const k_items[WIZ_ACT_COUNT] = {
    "SYNC :00/:15/:30/:45", "EDITAR HORA", "RADIO RWM/WWV", "OMITIR"
};
static const char *const k_station[3] = { "RWM 4996/9996/14996", "WWV 5/10/15 MHz", "WWVH 5/10/15 MHz" };

bool Wizard_NeedsToShow(void) { return Timesync_NeedsConfirmation(); }
wiz_state_t Wizard_State(void) { return w_state; }

void Wizard_Open(void) { w_state = WIZ_MENU; w_sel = Timesync_Source() == TSRC_NONE ? WIZ_ACT_EDIT : WIZ_ACT_SYNC; w_field = 0; }
void Wizard_Close(void) { Tsig_Stop(); w_state = WIZ_CLOSED; }

static void load_edit(void)
{
    Tsu_MsToCivil(Timesync_NowMs(), &w_edit);
    if (Timesync_Source() == TSRC_NONE && w_edit.year < 2024) {
        w_edit.year = WIZ_DEFAULT_YEAR; w_edit.mon = 1; w_edit.day = 1; w_edit.hour = 12; w_edit.min = 0;
    }
    w_edit.sec = 0; w_edit.ms = 0;
}

static int wrap(int v, int lo, int hi)
{
    const int n = hi - lo + 1;
    v = (v - lo) % n; if (v < 0) { v += n; }
    return lo + v;
}

static void fix_day(void)
{
    const uint8_t dm = Tsu_DaysInMonth(w_edit.year, w_edit.mon);
    if (w_edit.day > dm) { w_edit.day = dm; }
}

void Wizard_Encoder(int d)
{
    switch (w_state) {
    case WIZ_MENU:
        w_sel = (uint8_t)wrap((int)w_sel + d, 0, WIZ_ACT_COUNT - 1);
        break;
    case WIZ_RADIO_SEL:
        w_sel = (uint8_t)wrap((int)w_sel + d, 0, 2);
        break;
    case WIZ_EDIT:
        switch (w_field) {
        case WIZ_F_HOUR: w_edit.hour = (uint8_t)wrap(w_edit.hour + d, 0, 23); break;
        case WIZ_F_MIN:  w_edit.min  = (uint8_t)wrap(w_edit.min + d, 0, 59); break;
        case WIZ_F_DAY:  w_edit.day  = (uint8_t)wrap(w_edit.day + d, 1, Tsu_DaysInMonth(w_edit.year, w_edit.mon)); break;
        case WIZ_F_MON:  w_edit.mon  = (uint8_t)wrap(w_edit.mon + d, 1, 12); fix_day(); break;
        default:         w_edit.year = (uint16_t)wrap(w_edit.year + d, 2000, 2099); fix_day(); break;
        }
        break;
    default:
        break;
    }
}

void Wizard_Ok(void)
{
    switch (w_state) {
    case WIZ_MENU:
        switch (w_sel) {
        case WIZ_ACT_SYNC:
            if (Timesync_Source() == TSRC_NONE) {          /* no date known: must edit first */
                load_edit(); w_field = 0; w_state = WIZ_EDIT;
            } else {
                Timesync_AlignToQuarterMinute();
                w_state = WIZ_DONE;
            }
            break;
        case WIZ_ACT_EDIT:  load_edit(); w_field = 0; w_state = WIZ_EDIT; break;
        case WIZ_ACT_RADIO: w_sel = 0; w_state = WIZ_RADIO_SEL; break;
        default:            w_state = WIZ_OMITTED; break;
        }
        break;
    case WIZ_EDIT:
        if (w_field + 1 < WIZ_F_COUNT) { w_field++; } else { w_state = WIZ_ARMED; }
        break;
    case WIZ_ARMED: {
        uint64_t ms;
        w_edit.sec = 0; w_edit.ms = 0;
        if (Tsu_CivilToMs(&w_edit, &ms)) {
            Timesync_Set(ms, TSRC_MANUAL);
            w_state = WIZ_DONE;
        } else {
            w_state = WIZ_EDIT; w_field = 0;
        }
        break; }
    case WIZ_RADIO_SEL:
        Tsig_Start(w_sel == 0 ? TSIG_MODE_RWM : (w_sel == 1 ? TSIG_MODE_WWV : TSIG_MODE_WWVH),
                   w_sel == 2 ? 1200u : 1000u, WIZ_RADIO_TIMEOUT_S);
        w_state = WIZ_RADIO;
        break;
    case WIZ_RADIO_FAIL:
        w_state = WIZ_MENU;
        break;
    default:
        break;
    }
}

void Wizard_Back(void)
{
    switch (w_state) {
    case WIZ_MENU:       w_state = WIZ_OMITTED; break;
    case WIZ_EDIT:       if (w_field > 0) { w_field--; } else { w_state = WIZ_MENU; w_sel = WIZ_ACT_EDIT; } break;
    case WIZ_ARMED:      w_state = WIZ_EDIT; w_field = WIZ_F_COUNT - 1; break;
    case WIZ_RADIO_SEL:  w_state = WIZ_MENU; w_sel = WIZ_ACT_RADIO; break;
    case WIZ_RADIO:      Tsig_Stop(); w_state = WIZ_RADIO_SEL; break;
    case WIZ_RADIO_FAIL: w_state = WIZ_MENU; break;
    default: break;
    }
}

void Wizard_Tick(void)
{
    if (w_state != WIZ_RADIO) { return; }
    const tsig_state_t s = Tsig_Step();
    if (s == TSIG_LOCKED) { w_state = WIZ_DONE; }
    else if (s == TSIG_TIMEOUT) { w_state = WIZ_RADIO_FAIL; }
}

static const char *src_name(tsrc_t s)
{
    switch (s) {
    case TSRC_EEPROM_EST: return "ESTIMADA";
    case TSRC_MANUAL: return "MANUAL";
    case TSRC_FT8: return "FT8";
    case TSRC_RWM: return "RWM";
    case TSRC_WWV: return "WWV";
    case TSRC_CAT: return "CAT";
    default: return "SIN HORA";
    }
}

void Wizard_GetView(wiz_view_t *v)
{
    memset(v, 0, sizeof *v);
    v->state = w_state;
    v->title = "HORA UTC";
    for (int i = 0; i < WIZ_ACT_COUNT; i++) { v->items[i] = k_items[i]; }
    v->sel = (w_state == WIZ_EDIT) ? w_field : w_sel;
    v->edit = w_edit;
    v->finished = (w_state == WIZ_DONE || w_state == WIZ_OMITTED || w_state == WIZ_CLOSED);

    tsu_civil_t c;
    char t[12], d[12];
    switch (w_state) {
    case WIZ_MENU:
        Tsu_MsToCivil(Timesync_NowMs(), &c);
        Tsu_FormatTime(t, &c); Tsu_FormatDate(d, &c);
        snprintf(v->l1, WIZ_TEXT_LEN, "%s %s", d, t);
        snprintf(v->l2, WIZ_TEXT_LEN, "FUENTE: %s", src_name(Timesync_Source()));
        snprintf(v->l3, WIZ_TEXT_LEN, "%s", Timesync_NeedsConfirmation() ? "HORA SIN CONFIRMAR" : "HORA OK");
        break;
    case WIZ_EDIT:
    case WIZ_ARMED:
        Tsu_FormatDate(d, &w_edit);
        snprintf(v->l1, WIZ_TEXT_LEN, "%s", d);
        snprintf(v->l2, WIZ_TEXT_LEN, "%02u:%02u:00Z", (unsigned)w_edit.hour, (unsigned)w_edit.min);
        if (w_state == WIZ_ARMED) { snprintf(v->l3, WIZ_TEXT_LEN, "OK EN EL SEGUNDO :00"); }
        else { snprintf(v->l3, WIZ_TEXT_LEN, "GIRE: CAMBIAR  OK: SIGUE"); }
        break;
    case WIZ_RADIO_SEL:
        snprintf(v->l1, WIZ_TEXT_LEN, "%s", k_station[w_sel]);
        snprintf(v->l2, WIZ_TEXT_LEN, "USB, OFFSET %u HZ", w_sel == 2 ? 1200u : 1000u);
        snprintf(v->l3, WIZ_TEXT_LEN, "OK: BUSCAR");
        break;
    case WIZ_RADIO: {
        const tsig_status_t *s = Tsig_Status();
        snprintf(v->l1, WIZ_TEXT_LEN, "BUSCANDO %us/%us", (unsigned)s->elapsed_s, (unsigned)s->timeout_s);
        snprintf(v->l2, WIZ_TEXT_LEN, "PULSOS %u TREN %u", (unsigned)s->pulses, (unsigned)s->train);
        snprintf(v->l3, WIZ_TEXT_LEN, "SNR %u DB CONF %u%%", (unsigned)s->snr_db, (unsigned)s->confidence);
        v->progress = (uint8_t)(s->timeout_s ? (100u * s->elapsed_s) / s->timeout_s : 0u);
        break; }
    case WIZ_RADIO_FAIL:
        snprintf(v->l1, WIZ_TEXT_LEN, "SIN SENAL HORARIA");
        snprintf(v->l2, WIZ_TEXT_LEN, "PRUEBE OTRA FRECUENCIA");
        snprintf(v->l3, WIZ_TEXT_LEN, "OK: MENU");
        break;
    case WIZ_DONE:
        Tsu_MsToCivil(Timesync_NowMs(), &c);
        Tsu_FormatTime(t, &c); Tsu_FormatDate(d, &c);
        snprintf(v->l1, WIZ_TEXT_LEN, "%s %s", d, t);
        snprintf(v->l2, WIZ_TEXT_LEN, "FUENTE: %s", src_name(Timesync_Source()));
        snprintf(v->l3, WIZ_TEXT_LEN, "+/- %u MS", (unsigned)Timesync_UncertaintyMs());
        break;
    case WIZ_OMITTED:
        snprintf(v->l1, WIZ_TEXT_LEN, "HORA SIN CONFIRMAR");
        snprintf(v->l2, WIZ_TEXT_LEN, "EL LOG SE MARCARA");
        break;
    default:
        break;
    }
}
