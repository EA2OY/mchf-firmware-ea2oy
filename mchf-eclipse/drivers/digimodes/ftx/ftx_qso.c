/* EA2OY fork - FT8/FT4 QSO sequencer. GPLv3. */
#include "ftx_qso.h"
#include "log_util.h"
#include <stdio.h>
#include <string.h>

static char up_c(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static void copy_upper(char* dst, size_t cap, const char* src)
{
    if (!dst || cap == 0u) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0u;
    while (src[i] && i + 1u < cap) {
        dst[i] = up_c(src[i]);
        i++;
    }
    dst[i] = '\0';
}

static bool is_grid4_str(const char* s)
{
    if (!s || strlen(s) != 4u) {
        return false;
    }
    if (strcmp(s, "RR73") == 0) {
        return false;
    }
    return (s[0] >= 'A' && s[0] <= 'R' &&
            s[1] >= 'A' && s[1] <= 'R' &&
            s[2] >= '0' && s[2] <= '9' &&
            s[3] >= '0' && s[3] <= '9');
}

static bool parse_snr_token(const char* s, int8_t* snr_out)
{
    if (!s) {
        return false;
    }
    if (s[0] != '+' && s[0] != '-') {
        return false;
    }
    if (s[1] < '0' || s[1] > '9' || s[2] < '0' || s[2] > '9' || s[3] != '\0') {
        return false;
    }
    int v = (s[1] - '0') * 10 + (s[2] - '0');
    if (s[0] == '-') {
        v = -v;
    }
    if (v < -50 || v > 50) {
        return false;
    }
    if (snr_out) {
        *snr_out = (int8_t)v;
    }
    return true;
}

static void strip_brackets(const char* tok, char* out, size_t cap, bool* hashed, bool* unknown)
{
    size_t len = strlen(tok);
    bool brk = (len >= 2u && tok[0] == '<' && tok[len - 1u] == '>');
    if (brk) {
        if (hashed) {
            *hashed = true;
        }
        tok++;
        len -= 2u;
    }
    if (len >= cap) {
        len = cap - 1u;
    }
    memcpy(out, tok, len);
    out[len] = '\0';
    if (strcmp(out, "...") == 0 && unknown) {
        *unknown = true;
    }
}

static bool calls_equal(const char* a, const char* b)
{
    if (!a || !b || !a[0] || !b[0]) {
        return false;
    }
    while (*a && *b) {
        if (up_c(*a) != up_c(*b)) {
            return false;
        }
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

static void fmt_report(int snr, char out[5])
{
    if (snr < -30) {
        snr = -30;
    } else if (snr > 32) {
        snr = 32;
    }
    out[0] = (snr < 0) ? '-' : '+';
    int v = (snr < 0) ? -snr : snr;
    out[1] = (char)('0' + (v / 10));
    out[2] = (char)('0' + (v % 10));
    out[3] = '\0';
}

static uint8_t slot_parity_for(ftx_proto_t proto, uint32_t utc_s)
{
    return Ftx_SlotParity(proto, utc_s);
}

static uint16_t clamp_audio_hz(uint16_t hz)
{
    if (hz < 200u) {
        return 200u;
    }
    if (hz > 2500u) {
        return 2500u;
    }
    return hz;
}

static uint8_t current_band(const ftx_qso_t* q)
{
    return Log_BandFromHz(q->cfg.dial_freq_hz);
}

static uint8_t current_mode(const ftx_qso_t* q)
{
    return (q->cfg.proto == FTX_FT2) ? (uint8_t)QM_FT2 : (q->cfg.proto == FTX_FT4) ? (uint8_t)QM_FT4 : (uint8_t)QM_FT8;
}

static void format_grid4(const char* in, char out[5])
{
    out[0] = '\0';
    if (!in) {
        return;
    }
    size_t i = 0u;
    while (in[i] && i < 4u) {
        out[i] = up_c(in[i]);
        i++;
    }
    out[i] = '\0';
}

static void fmt_msg3(char* dst, size_t cap, const char* a, const char* b, const char* c, const char* d_prefix)
{
    size_t pos = 0u;
    if (!dst || cap == 0u) {
        return;
    }
    const char* parts[3] = { a, b, c };
    for (int p = 0; p < 3; p++) {
        const char* s = parts[p];
        if (!s || !s[0]) {
            continue;
        }
        if (pos > 0u && pos + 1u < cap) {
            dst[pos++] = ' ';
        }
        if (p == 2 && d_prefix && d_prefix[0] && pos + 1u < cap) {
            dst[pos++] = d_prefix[0];
        }
        while (*s && pos + 1u < cap) {
            dst[pos++] = *s++;
        }
    }
    dst[pos] = '\0';
}

/* "CQ DX": only fits in the message together with a standard callsign */
static void format_cq(const ftx_qso_t* q, char out[8])
{
    const char* c = q->cfg.my_call;
    const char* s = strchr(c, '/');
    const size_t base = s ? (size_t)(s - c) : strlen(c);
    const bool plain = base <= 6u && (!s || strcmp(s, "/P") == 0 || strcmp(s, "/R") == 0);
    snprintf(out, 8u, (q->cfg.cq_to[0] && plain) ? "CQ %.4s" : "CQ", q->cfg.cq_to);
}

static int rank_of(const ftx_qso_t* q, const char* call)
{
    return q->hooks.rank ? q->hooks.rank(call, q->hooks.ctx) : 0;
}

/* the more wanted one, and among equals the strongest */
static bool better(const ftx_qso_t* q, const char* call, int snr, const char* than, int than_snr)
{
    const int a = rank_of(q, call), b = rank_of(q, than);
    return a != b ? a > b : snr > than_snr;
}

/* a new exchange begins: a free place to transmit, if there is somebody looking for it */
static void choose_hz(ftx_qso_t* q)
{
    const uint16_t min_hz = q->cfg.hound ? FTX_QSO_HOUND_MIN_HZ : 0u;
    uint16_t hz = q->hooks.pick_hz ? q->hooks.pick_hz(q->tx_parity, min_hz, q->hooks.ctx) : 0u;
    if (!hz) {
        hz = q->cfg.tx_audio_hz;
    }
    q->cfg.tx_audio_hz = clamp_audio_hz(hz < min_hz ? (uint16_t)(min_hz + 500u) : hz);
}

static void build_tx_message(ftx_qso_t* q)
{
    char cq[8];
    char g4[5];
    char rpt[5];
    format_grid4(q->cfg.my_grid, g4);
    fmt_report((int)q->rst_sent, rpt);

    switch (q->state) {
    case FTX_QSO_CQ:
        format_cq(q, cq);
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), cq, q->cfg.my_call, g4[0] ? g4 : NULL, NULL);
        break;
    case FTX_QSO_REPLY:
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), q->dx_call, q->cfg.my_call, g4[0] ? g4 : rpt, NULL);
        break;
    case FTX_QSO_REPORT:
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), q->dx_call, q->cfg.my_call, rpt, NULL);
        break;
    case FTX_QSO_R_REPORT:
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), q->dx_call, q->cfg.my_call, rpt, "R");
        break;
    case FTX_QSO_RRR:
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), q->dx_call, q->cfg.my_call, "RRR", NULL);
        break;
    case FTX_QSO_RR73:
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), q->dx_call, q->cfg.my_call, "RR73", NULL);
        break;
    case FTX_QSO_73:
        fmt_msg3(q->tx_msg, sizeof(q->tx_msg), q->dx_call, q->cfg.my_call, "73", NULL);
        break;
    default:
        q->tx_msg[0] = '\0';
        break;
    }
}

static bool arm_tx_now(ftx_qso_t* q)
{
    build_tx_message(q);
    if (!q->tx_msg[0]) {
        return false;
    }
    q->manual_ready = false;
    if (q->hooks.queue_tx) {
        q->tx_armed = q->hooks.queue_tx(q->tx_msg, q->cfg.tx_audio_hz, q->tx_parity, q->hooks.ctx);
    } else {
        q->tx_armed = true;
    }
    if (q->tx_armed) {
        memcpy(q->queued_msg, q->tx_msg, sizeof(q->queued_msg));
    }
    /* refused: another message is still on the air */
    q->tx_changed = !q->tx_armed && strcmp(q->queued_msg, q->tx_msg) != 0;
    return q->tx_armed;
}

static void prepare_or_arm_tx(ftx_qso_t* q)
{
    build_tx_message(q);
    if (q->cfg.auto_mode == FTX_AUTO_MANUAL) {
        q->tx_armed = false;
        q->manual_ready = (q->tx_msg[0] != '\0');
    } else {
        (void)arm_tx_now(q);
    }
}

static void attempt_pending_log(ftx_qso_t* q)
{
    if (!q->has_pending_log) {
        return;
    }
    uint8_t tsrc = q->hooks.time_src ? q->hooks.time_src(q->hooks.ctx) : (uint8_t)TSRC_NONE;
    if (tsrc == (uint8_t)TSRC_NONE || tsrc == (uint8_t)TSRC_EEPROM_EST) {
        q->last_log_blocked_time = true;
        return;
    }
    q->pending_log.time_src = tsrc;
    if (q->hooks.log_qso) {
        if (q->hooks.log_qso(&q->pending_log, q->hooks.ctx)) {
            q->has_pending_log = false;
            q->last_log_blocked_time = false;
            q->qso_logged_count++;
        }
    } else {
        q->has_pending_log = false;
        q->last_log_blocked_time = false;
    }
}

static void build_qso_record(const ftx_qso_t* q, uint32_t utc_s, QsoRec* rec)
{
    memset(rec, 0, sizeof(*rec));
    if (q->hooks.now_ms) {
        uint64_t ms = q->hooks.now_ms(q->hooks.ctx);
        if (ms > 0u) {
            utc_s = (uint32_t)(ms / 1000u);
        }
    }
    rec->utc_s = utc_s;
    rec->freq_hz = q->cfg.dial_freq_hz + (uint32_t)q->cfg.tx_audio_hz;
    (void)Log_CallNormalize(q->dx_call, rec->call);
    if (q->dx_grid[0]) {
        (void)Log_GridNormalize(q->dx_grid, rec->grid);
    }
    rec->rst_sent = q->rst_sent;
    rec->rst_rcvd = q->rst_rcvd;
    rec->mode = current_mode(q);
    rec->band = current_band(q);
    rec->time_src = q->hooks.time_src ? q->hooks.time_src(q->hooks.ctx) : (uint8_t)TSRC_NONE;
    if (rec->rst_sent == QSO_RST_NONE && rec->rst_rcvd == QSO_RST_NONE) {
        rec->flags |= QSOF_NO_RST;
    }
}

static void forget_last(ftx_qso_t* q)
{
    q->last_call[0] = '\0';
    q->last_repeats = 0u;
    q->last_slots = 0u;
}

/* our RR73 went out: remember him in case he did not get it */
static void remember_last(ftx_qso_t* q)
{
    if (!calls_equal(q->last_call, q->dx_call)) {
        copy_upper(q->last_call, sizeof(q->last_call), q->dx_call);
        q->last_repeats = 0u;
    }
    q->last_sent = q->rst_sent;
    q->last_rcvd = q->rst_rcvd;
    q->last_parity = q->tx_parity;
    q->last_band = current_band(q);
    q->last_mode = current_mode(q);
    q->last_slots = FTX_QSO_RR73_SLOTS;
}

static bool is_last(const ftx_qso_t* q, const char* call)
{
    return q->last_slots > 0u && q->last_band == current_band(q) && q->last_mode == current_mode(q)
           && calls_equal(q->last_call, call);
}

/* RRR, RR73 and 73 end a contact: they never open one */
static bool opens_qso(const ftx_parsed_msg_t* p)
{
    return p->extra_kind != FTX_EX_RRR && p->extra_kind != FTX_EX_RR73 && p->extra_kind != FTX_EX_73;
}

/* nobody has touched the radio for tx_limit transmissions: everything stops. The pending log entry stays. */
static void check_tx_limit(ftx_qso_t* q)
{
    if (q->cfg.tx_limit != FTX_QSO_NO_TX_LIMIT && q->tx_run >= q->cfg.tx_limit) {
        FtxQso_Abort(q);
        q->tx_run = 0u;
        q->limit_hit = true;
    }
}

void FtxQso_Touched(ftx_qso_t* q)
{
    if (q) {
        q->tx_run = 0u;
        q->limit_hit = false;
    }
}

static bool goes_back_to_cq(const ftx_qso_t* q)
{
    return q->cfg.auto_mode == FTX_AUTO_FULL && !q->cfg.hound && q->from_cq;
}

static void complete_qso(ftx_qso_t* q, uint32_t slot_utc_s)
{
    if (q->state == FTX_QSO_RR73 && q->dx_call[0]) {
        remember_last(q);
    }
    if (!q->qso_logged && q->dx_call[0]) {
        q->qso_logged = true;
        q->qso_completed_count++;
        FtxQso_MarkWorked(q, q->dx_call, current_band(q), current_mode(q));

        QsoRec rec;
        build_qso_record(q, slot_utc_s, &rec);

        if (rec.time_src == (uint8_t)TSRC_NONE || rec.time_src == (uint8_t)TSRC_EEPROM_EST) {
            /* Guard per §3: do not write unconfirmed EEPROM_EST/NONE time to log */
            q->pending_log = rec;
            q->has_pending_log = true;
            q->last_log_blocked_time = true;
            q->qso_log_blocked_count++;
        } else {
            q->last_log_blocked_time = false;
            if (q->hooks.log_qso) {
                if (q->hooks.log_qso(&rec, q->hooks.ctx)) {
                    q->qso_logged_count++;
                } else {
                    /* Retry later when EEPROM/RX is idle */
                    q->pending_log = rec;
                    q->has_pending_log = true;
                }
            }
        }
    }

    q->dx_call[0] = '\0';
    q->dx_grid[0] = '\0';
    q->rst_sent = QSO_RST_NONE;
    q->rst_rcvd = QSO_RST_NONE;
    q->retries = 0u;
    q->tx_armed = false;
    q->manual_ready = false;

    if (q->cfg.auto_mode == FTX_AUTO_FULL && !q->cfg.hound) {
        /* Try next unworked caller in queue, otherwise resume CQ */
        int best = -1;
        uint8_t band = current_band(q);
        uint8_t mode = current_mode(q);
        for (int i = 0; i < (int)q->caller_count; i++) {
            const ftx_caller_cand_t* c = &q->callers[i];
            if (q->cfg.dup_check && FtxQso_IsDuplicate(q, c->call, band, mode)) {
                continue;
            }
            if (best < 0 || better(q, c->call, c->snr, q->callers[best].call, q->callers[best].snr)) {
                best = i;
            }
        }
        if (best >= 0) {
            ftx_caller_cand_t c = q->callers[best];
            /* Remove from queue */
            for (int j = best; j + 1 < (int)q->caller_count; j++) {
                q->callers[j] = q->callers[j + 1];
            }
            q->caller_count--;

            copy_upper(q->dx_call, sizeof(q->dx_call), c.call);
            copy_upper(q->dx_grid, sizeof(q->dx_grid), c.grid);
            q->rst_sent = c.snr;
            q->rst_rcvd = (c.extra_kind == FTX_EX_REPORT || c.extra_kind == FTX_EX_R_REPORT)
                          ? c.rcvd_snr : QSO_RST_NONE;
            q->tx_parity = (uint8_t)(c.rx_parity ^ 1u);
            q->qso_logged = false;
            if (c.extra_kind == FTX_EX_R_REPORT) {
                q->state = q->cfg.use_rrr ? FTX_QSO_RRR : FTX_QSO_RR73;
            } else if (c.extra_kind == FTX_EX_REPORT) {
                q->state = FTX_QSO_R_REPORT;
            } else {
                q->state = FTX_QSO_REPORT;
            }
            (void)arm_tx_now(q);
            return;
        }
    }
    if (goes_back_to_cq(q)) {
        q->state = FTX_QSO_CQ;
        q->tx_parity = q->cfg.cq_parity & 1u;
        (void)arm_tx_now(q);
    } else {
        if (q->hooks.cancel_tx) {
            q->hooks.cancel_tx(q->hooks.ctx);
        }
        q->state = FTX_QSO_IDLE;
        q->tx_msg[0] = '\0';
    }
}

void FtxQso_Init(ftx_qso_t* q, const ftx_qso_cfg_t* cfg, const ftx_qso_hooks_t* hooks)
{
    if (!q) {
        return;
    }
    memset(q, 0, sizeof(*q));
    q->rst_sent = QSO_RST_NONE;
    q->rst_rcvd = QSO_RST_NONE;
    if (hooks) {
        q->hooks = *hooks;
    }
    if (cfg) {
        FtxQso_SetConfig(q, cfg);
    } else {
        q->cfg.tx_audio_hz = 1500u;
        q->cfg.dup_check = true;
        q->cfg.max_retries = FTX_QSO_DEFAULT_RETRY;
        q->cfg.tx_limit = FTX_QSO_DEFAULT_TX_LIMIT;
    }
}

void FtxQso_SetConfig(ftx_qso_t* q, const ftx_qso_cfg_t* cfg)
{
    if (!q || !cfg) {
        return;
    }
    q->cfg = *cfg;
    copy_upper(q->cfg.my_call, sizeof(q->cfg.my_call), cfg->my_call);
    copy_upper(q->cfg.my_grid, sizeof(q->cfg.my_grid), cfg->my_grid);
    q->cfg.tx_audio_hz = clamp_audio_hz(cfg->tx_audio_hz ? cfg->tx_audio_hz : 1500u);
    q->cfg.cq_parity &= 1u;
    if (q->cfg.max_retries == 0u) {
        q->cfg.max_retries = FTX_QSO_DEFAULT_RETRY;
    }
    if (q->cfg.tx_limit == 0u) {
        q->cfg.tx_limit = FTX_QSO_DEFAULT_TX_LIMIT;
    }
}

void FtxQso_SetTxAudioHz(ftx_qso_t* q, uint16_t hz)
{
    if (!q) {
        return;
    }
    q->cfg.tx_audio_hz = clamp_audio_hz(hz);
    if (q->tx_armed && q->tx_msg[0] && q->hooks.queue_tx) {
        q->tx_armed = q->hooks.queue_tx(q->tx_msg, q->cfg.tx_audio_hz, q->tx_parity, q->hooks.ctx);
    }
}

void FtxQso_StartCq(ftx_qso_t* q)
{
    if (!q || !q->cfg.my_call[0] || q->cfg.hound) {       /* a hound never calls CQ */
        return;
    }
    FtxQso_Touched(q);
    forget_last(q);
    q->from_cq = true;
    q->state = FTX_QSO_CQ;
    q->dx_call[0] = '\0';
    q->dx_grid[0] = '\0';
    q->rst_sent = QSO_RST_NONE;
    q->rst_rcvd = QSO_RST_NONE;
    q->tx_parity = q->cfg.cq_parity & 1u;
    q->retries = 0u;
    q->qso_logged = false;
    q->caller_count = 0u;
    choose_hz(q);
    (void)arm_tx_now(q);
}

bool FtxQso_ReplyTo(ftx_qso_t* q, const ftx_decode_t* dec)
{
    if (!q || !dec || !q->cfg.my_call[0]) {
        return false;
    }
    ftx_parsed_msg_t p;
    if (!FtxQso_ParseMsg(dec->text, q->cfg.my_call, &p)) {
        return false;
    }
    if (!p.from_call[0] || p.unknown_hash || calls_equal(p.from_call, q->cfg.my_call)) {
        return false;
    }

    FtxQso_Touched(q);
    forget_last(q);
    uint8_t rx_parity = slot_parity_for(q->cfg.proto, dec->slot_utc_s);
    const bool same = q->state != FTX_QSO_IDLE && calls_equal(q->dx_call, p.from_call);
    q->from_cq = !q->cfg.auto_answer;
    copy_upper(q->dx_call, sizeof(q->dx_call), p.from_call);
    copy_upper(q->dx_grid, sizeof(q->dx_grid), p.grid);
    q->rst_sent = dec->snr;
    q->rst_rcvd = QSO_RST_NONE;
    q->tx_parity = (uint8_t)(rx_parity ^ 1u);
    q->retries = 0u;
    q->qso_logged = false;

    if (p.is_for_me) {
        if (p.extra_kind == FTX_EX_R_REPORT) {
            q->rst_rcvd = p.snr;
            q->state = q->cfg.use_rrr ? FTX_QSO_RRR : FTX_QSO_RR73;
        } else if (p.extra_kind == FTX_EX_REPORT) {
            q->rst_rcvd = p.snr;
            q->state = FTX_QSO_R_REPORT;
        } else {
            q->state = FTX_QSO_REPORT;
        }
    } else {
        q->state = FTX_QSO_REPLY;
    }
    if (!same) {
        choose_hz(q);
    }
    return arm_tx_now(q);
}

bool FtxQso_SendNext(ftx_qso_t* q)
{
    if (!q || q->state == FTX_QSO_IDLE) {
        return false;
    }
    FtxQso_Touched(q);
    return arm_tx_now(q);
}

void FtxQso_Abort(ftx_qso_t* q)
{
    if (!q) {
        return;
    }
    forget_last(q);
    q->cfg.auto_answer = false;       /* stopped means stopped: the operator switches it on again */
    q->state = FTX_QSO_IDLE;
    q->dx_call[0] = '\0';
    q->dx_grid[0] = '\0';
    q->rst_sent = QSO_RST_NONE;
    q->rst_rcvd = QSO_RST_NONE;
    q->retries = 0u;
    q->tx_armed = false;
    q->manual_ready = false;
    q->tx_changed = false;
    q->qso_logged = false;
    q->tx_msg[0] = '\0';
    q->caller_count = 0u;
    if (q->hooks.cancel_tx) {
        q->hooks.cancel_tx(q->hooks.ctx);
    }
}

void FtxQso_CycleAutoMode(ftx_qso_t* q)
{
    if (!q) {
        return;
    }
    q->cfg.auto_mode = (ftx_qso_auto_t)(((int)q->cfg.auto_mode + 1) % 3);
    if (q->cfg.auto_mode != FTX_AUTO_MANUAL && q->manual_ready) {
        (void)arm_tx_now(q);
    }
}

void FtxQso_ToggleCqOnly(ftx_qso_t* q)
{
    if (!q) {
        return;
    }
    q->cfg.cq_only = !q->cfg.cq_only;
}

static uint32_t dup_hash(const char* call, uint8_t band, uint8_t proto);

void FtxQso_SetAutoAnswer(ftx_qso_t* q, bool on)
{
    if (!q) {
        return;
    }
    FtxQso_Touched(q);
    memset(q->tried, 0, sizeof(q->tried));
    q->cfg.auto_answer = on && q->cfg.my_call[0] != '\0';
    if (q->cfg.auto_answer) {
        q->cfg.auto_mode = FTX_AUTO_FULL;
        q->cfg.hound = false;
    }
}

void FtxQso_SetHound(ftx_qso_t* q, bool on)
{
    if (!q) {
        return;
    }
    if (q->cfg.hound != on) {
        FtxQso_Abort(q);
    }
    q->cfg.hound = on;
}

static void remember_tried(ftx_qso_t* q, const char* call)
{
    q->tried[q->tried_head] = dup_hash(call, 0u, 0u);
    q->tried_head = (uint8_t)((q->tried_head + 1u) % FTX_QSO_TRIED);
}

/* the CQ worth answering: to everybody, not worked, not called in vain a moment ago */
static void answer_best_cq(ftx_qso_t* q, uint8_t rx_parity, const ftx_decode_t* decs, int n)
{
    ftx_parsed_msg_t p, best;
    int bi = -1;
    memset(&best, 0, sizeof(best));
    for (int i = 0; i < n && decs != NULL; i++) {
        if (!FtxQso_ParseMsg(decs[i].text, q->cfg.my_call, &p) || p.kind != FTX_MSG_CQ || p.unknown_hash ||
            p.directed || calls_equal(p.from_call, q->cfg.my_call) || rank_of(q, p.from_call) < 0 ||
            FtxQso_IsDuplicate(q, p.from_call, current_band(q), current_mode(q))) {
            continue;
        }
        const uint32_t h = dup_hash(p.from_call, 0u, 0u);
        bool tried = h == 0u;
        for (unsigned k = 0; k < FTX_QSO_TRIED; k++) {
            tried = tried || q->tried[k] == h;
        }
        if (!tried && (bi < 0 || better(q, p.from_call, decs[i].snr, best.from_call, decs[bi].snr))) {
            bi = i;
            best = p;
        }
    }
    if (bi < 0) {
        return;
    }
    copy_upper(q->dx_call, sizeof(q->dx_call), best.from_call);
    copy_upper(q->dx_grid, sizeof(q->dx_grid), best.grid);
    q->rst_sent = decs[bi].snr;
    q->rst_rcvd = QSO_RST_NONE;
    q->tx_parity = (uint8_t)(rx_parity ^ 1u);
    q->retries = 0u;
    q->qso_logged = false;
    q->from_cq = false;
    q->state = FTX_QSO_REPLY;
    choose_hz(q);
    (void)arm_tx_now(q);
}

static void record_caller_cand(ftx_qso_t* q, const ftx_parsed_msg_t* p,
                               int8_t snr, uint8_t rx_parity)
{
    for (int i = 0; i < (int)q->caller_count; i++) {
        if (calls_equal(q->callers[i].call, p->from_call)) {
            q->callers[i].snr = snr;
            q->callers[i].rx_parity = rx_parity;
            if (p->grid[0]) {
                copy_upper(q->callers[i].grid, sizeof(q->callers[i].grid), p->grid);
            }
            if (p->extra_kind == FTX_EX_REPORT || p->extra_kind == FTX_EX_R_REPORT) {
                q->callers[i].extra_kind = p->extra_kind;
                q->callers[i].rcvd_snr = p->snr;
            }
            return;
        }
    }
    if (q->caller_count < FTX_QSO_MAX_CALLERS) {
        ftx_caller_cand_t* c = &q->callers[q->caller_count++];
        memset(c, 0, sizeof(*c));
        copy_upper(c->call, sizeof(c->call), p->from_call);
        copy_upper(c->grid, sizeof(c->grid), p->grid);
        c->snr = snr;
        c->rx_parity = rx_parity;
        c->extra_kind = p->extra_kind;
        c->rcvd_snr = p->snr;
    }
}

void FtxQso_OnSlotDecodes(ftx_qso_t* q, uint32_t slot_utc_s, const ftx_decode_t* decs, int n_decs)
{
    if (!q) {
        return;
    }
    attempt_pending_log(q);

    uint8_t rx_parity = slot_parity_for(q->cfg.proto, slot_utc_s);
    uint8_t band = current_band(q);
    uint8_t mode = current_mode(q);

    /* Collect all callers addressing us in this slot */
    int best_caller_idx = -1;
    ftx_parsed_msg_t best_caller_msg;
    memset(&best_caller_msg, 0, sizeof(best_caller_msg));

    if (q->last_slots > 0u && rx_parity != q->last_parity) {
        q->last_slots--;
    }
    bool last_repeats_report = false;
    bool matched_active_dx = false;
    ftx_parsed_msg_t active_dx_msg;
    int8_t active_dx_snr = -24;
    uint16_t active_dx_hz = 0u;
    memset(&active_dx_msg, 0, sizeof(active_dx_msg));

    for (int i = 0; i < n_decs && decs != NULL; i++) {
        ftx_parsed_msg_t p;
        if (!FtxQso_ParseMsg(decs[i].text, q->cfg.my_call, &p)) {
            continue;
        }
        if (p.is_for_me && (!p.unknown_hash || (p.fox && q->cfg.hound)) && p.from_call[0]) {
            if (q->dx_call[0] && (calls_equal(p.from_call, q->dx_call) || (p.fox && q->cfg.hound))) {
                matched_active_dx = true;
                active_dx_msg = p;
                active_dx_snr = decs[i].snr;
                active_dx_hz = decs[i].freq_hz;
            } else if (is_last(q, p.from_call) && p.extra_kind == FTX_EX_R_REPORT) {
                last_repeats_report = true;     /* already in the log: never a new contact */
            } else if (opens_qso(&p) && !q->cfg.hound) {
                if (!(q->cfg.dup_check && FtxQso_IsDuplicate(q, p.from_call, band, mode))) {
                    record_caller_cand(q, &p, decs[i].snr, rx_parity);
                    if (best_caller_idx < 0 ||
                        better(q, p.from_call, decs[i].snr, best_caller_msg.from_call, decs[best_caller_idx].snr)) {
                        best_caller_idx = i;
                        best_caller_msg = p;
                    }
                }
            }
        }
    }

    if (last_repeats_report && (q->state == FTX_QSO_IDLE || q->state == FTX_QSO_CQ) &&
        q->last_repeats < FTX_QSO_RR73_REPEATS) {
        q->last_repeats++;
        copy_upper(q->dx_call, sizeof(q->dx_call), q->last_call);
        q->dx_grid[0] = '\0';
        q->rst_sent = q->last_sent;
        q->rst_rcvd = q->last_rcvd;
        q->tx_parity = q->last_parity;
        q->retries = 0u;
        q->qso_logged = true;
        q->state = FTX_QSO_RR73;
        prepare_or_arm_tx(q);
        return;
    }

    if (q->state == FTX_QSO_IDLE) {
        if (q->cfg.auto_answer && q->cfg.auto_mode == FTX_AUTO_FULL && !q->limit_hit && q->cfg.my_call[0]) {
            answer_best_cq(q, rx_parity, decs, n_decs);
        }
        return;
    }

    if (q->state == FTX_QSO_CQ) {
        if (best_caller_idx >= 0) {
            /* Remove chosen caller from follow-on queue */
            for (int i = 0; i < (int)q->caller_count; i++) {
                if (calls_equal(q->callers[i].call, best_caller_msg.from_call)) {
                    for (int j = i; j + 1 < (int)q->caller_count; j++) {
                        q->callers[j] = q->callers[j + 1];
                    }
                    q->caller_count--;
                    break;
                }
            }
            copy_upper(q->dx_call, sizeof(q->dx_call), best_caller_msg.from_call);
            copy_upper(q->dx_grid, sizeof(q->dx_grid), best_caller_msg.grid);
            q->rst_sent = decs[best_caller_idx].snr;
            q->rst_rcvd = QSO_RST_NONE;
            q->tx_parity = (uint8_t)(rx_parity ^ 1u);
            q->retries = 0u;
            q->qso_logged = false;

            if (best_caller_msg.extra_kind == FTX_EX_R_REPORT) {
                q->rst_rcvd = best_caller_msg.snr;
                q->state = q->cfg.use_rrr ? FTX_QSO_RRR : FTX_QSO_RR73;
            } else if (best_caller_msg.extra_kind == FTX_EX_REPORT) {
                q->rst_rcvd = best_caller_msg.snr;
                q->state = FTX_QSO_R_REPORT;
            } else {
                q->state = FTX_QSO_REPORT;
            }
            prepare_or_arm_tx(q);
        }
        return;
    }

    /* Active QSO state machine */
    if (matched_active_dx) {
        q->retries = 0u;
        if (active_dx_msg.grid[0]) {
            copy_upper(q->dx_grid, sizeof(q->dx_grid), active_dx_msg.grid);
        }

        switch (active_dx_msg.extra_kind) {
        case FTX_EX_GRID:
            if (q->state == FTX_QSO_REPLY) {
                q->rst_sent = active_dx_snr;
                q->state = FTX_QSO_REPORT;
                prepare_or_arm_tx(q);
            }
            break;

        case FTX_EX_REPORT:
            q->rst_rcvd = active_dx_msg.snr;
            if (q->state == FTX_QSO_REPLY || q->state == FTX_QSO_REPORT) {
                q->state = FTX_QSO_R_REPORT;
                if (q->cfg.hound && active_dx_hz) {
                    q->cfg.tx_audio_hz = clamp_audio_hz(active_dx_hz);      /* the fox listens on its own frequency */
                }
                prepare_or_arm_tx(q);
            }
            break;

        case FTX_EX_R_REPORT:
            q->rst_rcvd = active_dx_msg.snr;
            if (q->state == FTX_QSO_REPLY || q->state == FTX_QSO_REPORT || q->state == FTX_QSO_R_REPORT) {
                q->state = q->cfg.use_rrr ? FTX_QSO_RRR : FTX_QSO_RR73;
                prepare_or_arm_tx(q);
            }
            break;

        case FTX_EX_RRR:
            if (q->state == FTX_QSO_REPORT || q->state == FTX_QSO_R_REPORT || q->state == FTX_QSO_RRR) {
                q->state = FTX_QSO_73;
                prepare_or_arm_tx(q);
            }
            break;

        case FTX_EX_RR73:
            if (q->cfg.hound) {                       /* the fox does not wait for a 73 */
                if (q->state == FTX_QSO_R_REPORT) {
                    complete_qso(q, slot_utc_s);
                }
                break;
            }
            if (q->state == FTX_QSO_REPORT || q->state == FTX_QSO_R_REPORT ||
                q->state == FTX_QSO_RRR || q->state == FTX_QSO_RR73) {
                q->state = FTX_QSO_73;
                prepare_or_arm_tx(q);
            }
            break;

        case FTX_EX_73:
            if (q->state == FTX_QSO_R_REPORT || q->state == FTX_QSO_RRR ||
                q->state == FTX_QSO_RR73 || q->state == FTX_QSO_73) {
                complete_qso(q, slot_utc_s);
            }
            break;

        default:
            break;
        }
        return;
    }

    /* DX did not answer in their RX slot */
    if (rx_parity != q->tx_parity) {
        if (q->state == FTX_QSO_RR73 || q->state == FTX_QSO_73) {
            /* If final TX already went out and DX didn't reply with 73, finish cleanly */
            if (q->retries >= 1u) {
                complete_qso(q, slot_utc_s);
                return;
            }
        }
        if (q->retries >= q->cfg.max_retries && !(q->cfg.hound && q->state == FTX_QSO_REPLY)) {
            if (q->cfg.auto_answer) {
                remember_tried(q, q->dx_call);
            }
            q->dx_call[0] = '\0';
            q->dx_grid[0] = '\0';
            q->rst_sent = QSO_RST_NONE;
            q->rst_rcvd = QSO_RST_NONE;
            q->retries = 0u;
            q->tx_armed = false;
            q->manual_ready = false;
            if (goes_back_to_cq(q)) {
                q->state = FTX_QSO_CQ;
                q->tx_parity = q->cfg.cq_parity & 1u;
                (void)arm_tx_now(q);
            } else {
                if (q->hooks.cancel_tx) {
                    q->hooks.cancel_tx(q->hooks.ctx);
                }
                q->state = FTX_QSO_IDLE;
                q->tx_msg[0] = '\0';
            }
        } else if (q->cfg.auto_mode != FTX_AUTO_MANUAL) {
            (void)arm_tx_now(q);
        }
    }
}

void FtxQso_OnTxSent(ftx_qso_t* q, uint32_t slot_utc_s)
{
    if (!q || q->state == FTX_QSO_IDLE) {
        return;
    }
    q->retries++;
    if (q->tx_run < 254u) {
        q->tx_run++;
    }
    if (q->tx_changed || q->manual_ready) {
        /* what has been sent is the message of the previous state: this one is still to be sent */
        q->retries = 0u;
        q->tx_armed = false;
        if (q->tx_changed) {
            (void)arm_tx_now(q);
        }
        check_tx_limit(q);
        return;
    }
    if (q->state == FTX_QSO_RR73 || q->state == FTX_QSO_73) {
        complete_qso(q, slot_utc_s);
    } else if (q->cfg.auto_mode != FTX_AUTO_MANUAL) {
        /* Re-arm for next TX parity if we remain in CQ / active QSO */
        (void)arm_tx_now(q);
    } else {
        q->tx_armed = false;
    }
    check_tx_limit(q);
}

void FtxQso_Tick(ftx_qso_t* q)
{
    if (!q) {
        return;
    }
    attempt_pending_log(q);
}

bool FtxQso_ParseMsg(const char* text, const char* my_call, ftx_parsed_msg_t* out)
{
    if (!text || !out) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    char buf[FTX_MSG_LEN + 4];
    copy_upper(buf, sizeof(buf), text);

    char tok[5][16];
    int ntok = 0;
    char* p = buf;
    while (*p && ntok < 5) {
        while (*p == ' ') {
            p++;
        }
        if (!*p) {
            break;
        }
        char* start = p;
        while (*p && *p != ' ') {
            p++;
        }
        size_t len = (size_t)(p - start);
        if (len >= sizeof(tok[0])) {
            len = sizeof(tok[0]) - 1u;
        }
        memcpy(tok[ntok], start, len);
        tok[ntok][len] = '\0';
        ntok++;
    }

    if (ntok < 2) {
        return false;
    }

    if (strcmp(tok[0], "CQ") == 0) {
        out->kind = FTX_MSG_CQ;
        if (ntok == 2) {
            strip_brackets(tok[1], out->from_call, sizeof(out->from_call),
                           &out->is_hashed, &out->unknown_hash);
        } else if (ntok == 3) {
            if (is_grid4_str(tok[2])) {
                strip_brackets(tok[1], out->from_call, sizeof(out->from_call),
                               &out->is_hashed, &out->unknown_hash);
                copy_upper(out->grid, sizeof(out->grid), tok[2]);
                out->extra_kind = FTX_EX_GRID;
            } else {
                out->directed = true;
                strip_brackets(tok[2], out->from_call, sizeof(out->from_call),
                               &out->is_hashed, &out->unknown_hash);
            }
        } else {
            out->directed = true;
            strip_brackets(tok[2], out->from_call, sizeof(out->from_call),
                           &out->is_hashed, &out->unknown_hash);
            if (is_grid4_str(tok[3])) {
                copy_upper(out->grid, sizeof(out->grid), tok[3]);
                out->extra_kind = FTX_EX_GRID;
            }
        }
        return out->from_call[0] != '\0';
    }

    if (ntok == 5 && strcmp(tok[1], "RR73;") == 0) {
        /* DXpedition: "K1ABC RR73; W9XYZ <KH1/KH7Z> -12" is two messages. The one for us, or else the second */
        const bool first = calls_equal(tok[0], my_call);
        out->fox = true;
        memcpy(tok[0], tok[first ? 0 : 2], sizeof(tok[0]));
        memcpy(tok[1], tok[3], sizeof(tok[1]));
        memcpy(tok[2], first ? "RR73" : tok[4], first ? 5u : sizeof(tok[2]));
        ntok = 3;
    }

    out->kind = FTX_MSG_DIRECTED;
    strip_brackets(tok[0], out->to_call, sizeof(out->to_call), &out->is_hashed, &out->unknown_hash);
    strip_brackets(tok[1], out->from_call, sizeof(out->from_call), &out->is_hashed, &out->unknown_hash);

    if (my_call && my_call[0]) {
        char norm_my[16];
        strip_brackets(my_call, norm_my, sizeof(norm_my), NULL, NULL);
        out->is_for_me = calls_equal(out->to_call, norm_my);
    }

    if (ntok >= 3) {
        const char* ex = tok[2];
        int8_t snr = 0;
        if (strcmp(ex, "RR73") == 0) {
            out->extra_kind = FTX_EX_RR73;
        } else if (strcmp(ex, "RRR") == 0) {
            out->extra_kind = FTX_EX_RRR;
        } else if (strcmp(ex, "73") == 0) {
            out->extra_kind = FTX_EX_73;
        } else if (ex[0] == 'R' && parse_snr_token(ex + 1, &snr)) {
            out->extra_kind = FTX_EX_R_REPORT;
            out->snr = snr;
        } else if (parse_snr_token(ex, &snr)) {
            out->extra_kind = FTX_EX_REPORT;
            out->snr = snr;
        } else if (is_grid4_str(ex)) {
            out->extra_kind = FTX_EX_GRID;
            copy_upper(out->grid, sizeof(out->grid), ex);
        } else {
            out->extra_kind = FTX_EX_OTHER;
        }
    }

    return true;
}

/* 32-bit FNV-1a of the normalised call, the band and the mode; 0 = not a callsign */
static uint32_t dup_hash(const char* call, uint8_t band, uint8_t proto)
{
    char norm[12];
    if (!call || !call[0] || !Log_CallNormalize(call, norm)) {
        return 0u;
    }
    uint32_t h = 2166136261u;
    for (int i = 0; i < 12; i++) {
        h = (h ^ (uint8_t)norm[i]) * 16777619u;
    }
    h = (h ^ band) * 16777619u;
    h = (h ^ proto) * 16777619u;
    return h ? h : 1u;
}

static bool dup_find(const ftx_qso_t* q, uint32_t h)
{
    for (uint16_t i = 0; i < q->dup_count; i++) {
        if (q->dups[i] == h) {
            return true;
        }
    }
    return false;
}

bool FtxQso_IsDuplicate(const ftx_qso_t* q, const char* call, uint8_t band, uint8_t proto)
{
    const uint32_t h = q ? dup_hash(call, band, proto) : 0u;
    return h != 0u && dup_find(q, h);
}

void FtxQso_MarkWorked(ftx_qso_t* q, const char* call, uint8_t band, uint8_t proto)
{
    const uint32_t h = q ? dup_hash(call, band, proto) : 0u;
    if (h == 0u || dup_find(q, h)) {
        return;
    }
    if (q->dup_count < FTX_QSO_DUP_MAX) {
        q->dups[q->dup_count++] = h;
    } else {
        q->dups[q->dup_head] = h;
        q->dup_head = (uint16_t)((q->dup_head + 1u) % FTX_QSO_DUP_MAX);
    }
}

void FtxQso_ClearDuplicates(ftx_qso_t* q)
{
    if (!q) {
        return;
    }
    q->dup_count = 0u;
    q->dup_head = 0u;
}

const char* FtxQso_StateName(ftx_qso_state_t st)
{
    switch (st) {
    case FTX_QSO_IDLE:     return "RX";
    case FTX_QSO_CQ:       return "CQ";
    case FTX_QSO_REPLY:    return "REPLY";
    case FTX_QSO_REPORT:   return "REPORT";
    case FTX_QSO_R_REPORT: return "R-RPT";
    case FTX_QSO_RRR:      return "RRR";
    case FTX_QSO_RR73:     return "RR73";
    case FTX_QSO_73:       return "73";
    default:               return "?";
    }
}

const char* FtxQso_AutoName(ftx_qso_auto_t mode)
{
    switch (mode) {
    case FTX_AUTO_MANUAL: return "MANUAL";
    case FTX_AUTO_SEMI:   return "SEMI";
    case FTX_AUTO_FULL:   return "AUTO";
    default:              return "?";
    }
}
