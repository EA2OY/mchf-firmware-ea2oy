/* EA2OY fork - USB host against a simulated bus. GPLv3.
 * The ST library, its MSC class and the hub and keyboard drivers are the real ones. The bus is simulated at the
 * USBH_LL_* level, with the rules that matter: one device answers at address 0, a pipe must carry the address, speed
 * and packet size of its device, IN with nothing to say answers NAK, a missing device gives URB_ERROR. */
#include "usbh_core.h"
#include "usbh_msc.h"
#include "usb_hub.h"
#include "usb_kbd.h"
#include <stdbool.h>

static int fails, checks, quiet;
#define CHECK(c) do { checks++; if (!(c) && !quiet) { printf("FAIL line %d (t=%u): %s\n", __LINE__, now_us / 1000u, #c); fails++; } } while (0)

static uint32_t now_us;                          /* wraps after 71 minutes: compare with DUE */
#define DUE(t) ((int32_t)(now_us - (t)) >= 0)
static uint32_t now_ms, us_rest;
uint32_t HAL_GetTick(void) { return now_ms; }
static USBH_HandleTypeDef host;
static int  irq_off, blocks;
static void run_isr(void);
void Test_IrqOff(void) { irq_off++; }
void Test_IrqOn(void)  { irq_off--; }
void* Test_malloc(size_t n) { blocks++; void* p = malloc(n); memset(p, 0xA5, n); return p; }
void  Test_free(void* p) { if (p) { blocks--; } free(p); }

/* ---------------------------------------------------------------- devices */
typedef enum { D_HUB, D_KBD, D_STICK, D_MOUSE } kind_t;
typedef struct dev {
    kind_t   kind;
    bool     present, enabled, configured, low;
    uint8_t  addr, new_addr, mps0;
    const uint8_t* cfg; uint16_t cfg_len;
    USB_Setup_TypeDef su; uint16_t pos; bool stall; uint8_t ans[300]; uint16_t alen;
    bool     mute;                              /* does not answer at all */
    /* keyboard */
    uint8_t  rep[8]; bool rep_new, boot, no_protocol;
    /* hub */
    struct { struct dev* d; bool power, reset, en; uint32_t reset_end; uint8_t chg; } p[7];
    int      nports;
    /* stick */
    uint8_t  cbw[31], buf[4096]; uint32_t blen, bpos, lba, sent; int phase; uint8_t csw; bool no_lun; uint32_t cmds;
} dev_t_;
static dev_t_ hub, kbd, stick, mouse, kbd2;
static dev_t_* root;
static uint8_t disk[128][512];

static const uint8_t cfg_hub[] = { 9,2,25,0,1,1,0,0xE0,50, 9,4,0,0,1,9,0,0,0, 7,5,0x81,3,1,0,12 };
static const uint8_t cfg_kbd[] = { 9,2,59,0,2,1,0,0xA0,50, 9,4,0,0,1,3,1,1,0, 9,0x21,0x11,1,0,1,0x22,65,0, 7,5,0x81,3,8,0,10,
                                   9,4,1,0,1,3,0,0,0, 9,0x21,0x11,1,0,1,0x22,80,0, 7,5,0x82,3,16,0,10 };
static const uint8_t cfg_mouse[] = { 9,2,34,0,1,1,0,0xA0,50, 9,4,0,0,1,3,1,2,0, 9,0x21,0x11,1,0,1,0x22,65,0, 7,5,0x81,3,4,0,10 };
static const uint8_t cfg_stick[] = { 9,2,32,0,1,1,0,0x80,100, 9,4,0,0,2,8,6,0x50,0, 7,5,0x81,2,64,0,0, 7,5,0x02,2,64,0,0 };
static uint8_t cfg_odd[300];

static void dev_reset(dev_t_* d)
{
    if (!d) { return; }
    d->addr = 0; d->configured = false; d->boot = false; d->rep_new = false; d->phase = 0; d->alen = 0;
    if (d->kind == D_HUB) { for (int i = 0; i < d->nports; i++) { d->p[i].power = d->p[i].en = d->p[i].reset = false; d->p[i].chg = 0; } }
}
static void make(dev_t_* d, kind_t k)
{
    memset(d, 0, sizeof *d);
    d->kind = k; d->mps0 = k == D_KBD || k == D_MOUSE ? 8 : 64;
    d->cfg = k == D_HUB ? cfg_hub : k == D_KBD ? cfg_kbd : k == D_MOUSE ? cfg_mouse : cfg_stick;
    d->cfg_len = d->cfg[2]; d->low = k == D_KBD || k == D_MOUSE; d->nports = 4;
}
static void plug(dev_t_* h, int port, dev_t_* d) { dev_reset(d); d->present = true; h->p[port].d = d; h->p[port].chg |= 1; }
static void unplug(dev_t_* h, int port) { h->p[port].d->present = false; h->p[port].d = NULL; h->p[port].en = false; h->p[port].chg |= 1; }

static dev_t_* find(uint8_t addr)
{
    dev_t_* r = NULL;
    int n = 0;
    if (!root || !root->present) { return NULL; }
    if (root->enabled && root->addr == addr) { r = root; n++; }
    if (root->kind == D_HUB && root->configured) {
        for (int i = 0; i < root->nports; i++) {
            dev_t_* d = root->p[i].d;
            if (d && root->p[i].en && !root->p[i].reset && d->addr == addr) { r = d; n++; }
        }
    }
    CHECK(n <= 1);
    return (n == 1 && !r->mute) ? r : NULL;
}

static uint16_t hub_status(dev_t_* h, int i)
{
    if (h->p[i].reset && DUE(h->p[i].reset_end)) { h->p[i].reset = false; h->p[i].en = h->p[i].d != NULL; h->p[i].chg |= 16; dev_reset(h->p[i].d); }
    if (!h->p[i].power) { return 0; }
    return (uint16_t)(0x100 | (h->p[i].d ? 1 : 0) | (h->p[i].en ? 2 : 0) | (h->p[i].reset ? 16 : 0) | (h->p[i].d && h->p[i].d->low ? 0x200 : 0));
}

static void setup(dev_t_* d, const uint8_t* b)
{
    memcpy(d->su.d8, b, 8);
    const uint8_t t = b[0], r = b[1]; const uint16_t v = (uint16_t)(b[2] | b[3] << 8), x = (uint16_t)(b[4] | b[5] << 8), l = (uint16_t)(b[6] | b[7] << 8);
    d->pos = 0; d->stall = false; d->alen = 0;
    if (t == 0x80 && r == 6 && v == 0x100) {
        const uint8_t dd[18] = { 18,1,0,2,(uint8_t)(d->kind == D_HUB ? 9 : 0),0,0,d->mps0,1,2,3,4,0,1,1,2,3,1 };
        memcpy(d->ans, dd, 18); d->alen = 18;
    } else if (t == 0x80 && r == 6 && v == 0x200) { d->alen = d->cfg_len; memcpy(d->ans, d->cfg, d->alen); }
    else if (t == 0x80 && r == 6 && (v >> 8) == 3) { d->stall = true; }                                /* no strings */
    else if (t == 0 && r == 5) { d->new_addr = (uint8_t)v; }
    else if (t == 0 && r == 9) { d->configured = true; }
    else if (t == 2 && r == 1) { }
    else if (d->kind == D_HUB && t == 0xA0 && r == 6) { const uint8_t hd[9] = { 9,0x29,(uint8_t)d->nports,0,0,50,100,0,0xFF }; memcpy(d->ans, hd, 9); d->alen = 9; CHECK(d->configured); }
    else if (d->kind == D_HUB && t == 0xA3 && r == 0 && x >= 1 && x <= d->nports) {
        const uint16_t s = hub_status(d, x - 1); d->ans[0] = (uint8_t)s; d->ans[1] = (uint8_t)(s >> 8); d->ans[2] = d->p[x - 1].power ? d->p[x - 1].chg : 0; d->ans[3] = 0; d->alen = 4;
    } else if (d->kind == D_HUB && t == 0x23 && x >= 1 && x <= d->nports) {
        const int i = x - 1;
        if (r == 3 && v == 8) { d->p[i].power = true; if (d->p[i].d) { d->p[i].chg |= 1; } }
        else if (r == 3 && v == 4) { CHECK(d->p[i].power); d->p[i].reset = true; d->p[i].en = false; d->p[i].reset_end = now_us + 12000u; }
        else if (r == 1 && v >= 16 && v <= 20) { d->p[i].chg &= (uint8_t)~(1 << (v - 16)); }
        else { d->stall = true; }
    } else if (d->kind == D_KBD && t == 0x21 && r == 0x0B) { if (d->no_protocol) { d->stall = true; } else { CHECK(v == 0 && x == 0); d->boot = true; } }
    else if (d->kind == D_KBD && t == 0x21 && r == 0x0A) { }
    else if (d->kind == D_STICK && t == 0xA1 && r == 0xFE) { if (d->no_lun) { d->stall = true; } else { d->ans[0] = 0; d->alen = 1; } }
    else { d->stall = true; }
    if (d->alen > l) { d->alen = l; }
}

/* mass storage */
static void stick_cmd(dev_t_* d)
{
    const uint8_t* c = d->cbw + 15;
    d->cmds++;
    d->blen = d->bpos = 0; d->csw = 0; memset(d->buf, 0, 64);
    d->lba = (uint32_t)(c[2] << 24 | c[3] << 16 | c[4] << 8 | c[5]);
    const uint32_t n = (uint32_t)(c[7] << 8 | c[8]);
    switch (c[0]) {
    case 0x12: d->blen = 36; d->phase = 1; break;
    case 0x03: d->blen = 14; d->phase = 1; break;
    case 0x00: d->phase = 3; break;
    case 0x25: d->buf[3] = 127; d->buf[6] = 2; d->blen = 8; d->phase = 1; break;
    case 0x28: CHECK(d->lba + n <= 128 && n <= 8); memcpy(d->buf, disk[d->lba], n * 512); d->blen = n * 512; d->phase = 1; break;
    case 0x2A: CHECK(d->lba + n <= 128 && n <= 8); d->blen = n * 512; d->phase = 2; break;
    default: CHECK(!"command"); d->phase = 3; break;
    }
}

/* ---------------------------------------------------------------- pipes */
static struct { bool open; uint8_t ep, addr, speed, type; uint16_t mps; USBH_URBStateTypeDef st, next; uint32_t at, len; uint8_t tog; bool busy; } P[16];
static uint32_t lose_at;                         /* time of the root disconnection interrupt, 0 = none */

USBH_StatusTypeDef USBH_LL_Start(USBH_HandleTypeDef* h) { (void)h; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Stop(USBH_HandleTypeDef* h) { (void)h; for (int i = 0; i < 16; i++) { P[i].busy = false; } return USBH_OK; }
USBH_StatusTypeDef USBH_LL_Init(USBH_HandleTypeDef* h) { (void)h; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_DeInit(USBH_HandleTypeDef* h) { (void)h; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_DriverVBUS(USBH_HandleTypeDef* h, uint8_t s) { (void)h; (void)s; return USBH_OK; }
USBH_SpeedTypeDef USBH_LL_GetSpeed(USBH_HandleTypeDef* h) { (void)h; return root && root->low ? USBH_SPEED_LOW : USBH_SPEED_FULL; }
USBH_StatusTypeDef USBH_LL_ResetPort(USBH_HandleTypeDef* h) { if (root) { dev_reset(root); root->enabled = true; USBH_LL_Connect(h); } return USBH_OK; }
uint32_t USBH_LL_GetLastXferSize(USBH_HandleTypeDef* h, uint8_t p) { (void)h; return P[p].len; }
USBH_StatusTypeDef USBH_LL_OpenPipe(USBH_HandleTypeDef* h, uint8_t p, uint8_t ep, uint8_t a, uint8_t s, uint8_t t, uint16_t m)
{ (void)h; CHECK(p < 11 && (!host.device.is_connected || (host.Pipes[p] & 0x8000u))); P[p].open = true; P[p].ep = ep; P[p].addr = a; P[p].speed = s; P[p].type = t; P[p].mps = m; P[p].busy = false; P[p].st = USBH_URB_IDLE; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_ClosePipe(USBH_HandleTypeDef* h, uint8_t p) { (void)h; CHECK(p < 11); P[p].busy = false; return USBH_OK; }
USBH_StatusTypeDef USBH_LL_SetToggle(USBH_HandleTypeDef* h, uint8_t p, uint8_t t) { (void)h; P[p].tog = t; return USBH_OK; }
uint8_t USBH_LL_GetToggle(USBH_HandleTypeDef* h, uint8_t p) { (void)h; return P[p].tog; }

static void step_us(uint32_t us)
{
    now_us += us; us_rest += us;
    for (; us_rest >= 1000u; us_rest -= 1000u) { now_ms++; USBH_LL_IncTimer(&host); }
    run_isr();
}
void USBH_Delay(uint32_t ms) { while (ms--) { step_us(1000); } }

static uint32_t rnd = 1; static int err_pct;
static bool noise(void) { rnd = rnd * 1103515245u + 12345u; return (int)((rnd >> 16) % 100u) < err_pct; }

USBH_StatusTypeDef USBH_LL_SubmitURB(USBH_HandleTypeDef* h, uint8_t p, uint8_t dir, uint8_t type, uint8_t token, uint8_t* b, uint16_t len, uint8_t ping)
{
    (void)h; (void)type; (void)ping;
    P[p].busy = true; P[p].st = USBH_URB_IDLE; P[p].at = now_us + 60u; P[p].len = 0;
    if (!host.device.is_connected) { P[p].next = USBH_URB_IDLE; return USBH_OK; }
    dev_t_* d = find(P[p].addr);
    if (!d) { P[p].next = USBH_URB_ERROR; P[p].at = now_us + 400u; return USBH_OK; }
    if (P[p].type == USB_EP_TYPE_BULK && dir == 1) { if (noise()) { P[p].at += 300u; } }       /* an IN repeats by itself until it works */
    else if (noise()) { P[p].next = P[p].type == USB_EP_TYPE_CTRL || P[p].type == USB_EP_TYPE_INTR ? USBH_URB_ERROR : USBH_URB_NOTREADY; return USBH_OK; }
    CHECK(P[p].speed == (d->low ? USBH_SPEED_LOW : USBH_SPEED_FULL));
    P[p].next = USBH_URB_DONE;
    if (P[p].type == USB_EP_TYPE_CTRL) {
        CHECK(P[p].mps == d->mps0 || d->addr == 0);
        if (token == USBH_PID_SETUP) { CHECK(len == 8); setup(d, b); return USBH_OK; }
        const bool in = (d->su.d8[0] & 0x80) != 0;
        if (d->stall && dir == 1) { P[p].next = USBH_URB_STALL; return USBH_OK; }
        if (dir == 1 && in && len) { memcpy(b, d->ans, d->alen); P[p].len = d->alen; }
        else if (dir == 1 && !in && len == 0) { if (d->new_addr) { d->addr = d->new_addr; d->new_addr = 0; } }
        else { CHECK(dir == 0 && in && len == 0); }
        return USBH_OK;
    }
    CHECK(d->configured);
    if (P[p].type == USB_EP_TYPE_INTR) {
        CHECK(d->kind == D_KBD && P[p].ep == 0x81 && len >= 8);
        if (!d->rep_new) { P[p].next = USBH_URB_IDLE; return USBH_OK; }
        d->rep_new = false; memcpy(b, d->rep, 8); P[p].len = 8; return USBH_OK;
    }
    CHECK(d->kind == D_STICK);
    if (dir == 0) {
        if (d->phase == 0) { if (len == 31 && !memcmp(b, "USBC", 4)) { memcpy(d->cbw, b, 31); stick_cmd(d); } else { P[p].next = USBH_URB_STALL; } }
        else {
            CHECK(d->phase == 2);
            const uint32_t n = len < 64u ? len : 64u;
            memcpy(d->buf + d->bpos, b, n); d->bpos += n;
            if (d->bpos >= d->blen) { memcpy(disk[d->lba], d->buf, d->blen); d->phase = 3; }
        }
    } else if (d->phase == 1) {
        const uint32_t n = d->blen - d->bpos < (uint32_t)len ? d->blen - d->bpos : len;
        memcpy(b, d->buf + d->bpos, n); d->bpos += n; P[p].len = n;
        if (d->bpos >= d->blen) { d->phase = 3; }
    } else if (d->phase == 3) {
        const uint8_t s[13] = { 'U','S','B','S', d->cbw[4], d->cbw[5], d->cbw[6], d->cbw[7], 0,0,0,0, d->csw };
        memcpy(b, s, 13); P[p].len = 13; d->phase = 0;
    } else { P[p].next = USBH_URB_IDLE; }
    return USBH_OK;
}
USBH_URBStateTypeDef USBH_LL_GetURBState(USBH_HandleTypeDef* h, uint8_t p)
{
    (void)h;
    step_us(20);
    if (P[p].busy && DUE(P[p].at)) {
        P[p].st = P[p].next;
        if (P[p].st == USBH_URB_ERROR) {         /* the channel repeats by itself: NOTREADY, ERROR, NOTREADY... */
            P[p].next = USBH_URB_NOTREADY; P[p].at = now_us + 100u;
        } else if (P[p].st == USBH_URB_NOTREADY && !find(P[p].addr)) { P[p].next = USBH_URB_ERROR; P[p].at = now_us + 100u; }
        else { P[p].busy = false; }
    }
    return P[p].st;
}

/* ---------------------------------------------------------------- the application */
typedef enum { A_IDLE, A_START, A_READY, A_GONE } app_t;
static app_t app;
static void user(USBH_HandleTypeDef* h, uint8_t id)
{
    if (id == HOST_USER_DISCONNECTION) { app = A_GONE; if (!h->device.is_connected) { UsbHub_RootLost(); } }
    if (id == HOST_USER_CLASS_ACTIVE) { app = A_READY; }
    if (id == HOST_USER_CONNECTION) { app = A_START; }
}
static void run_isr(void)
{
    if (!lose_at || irq_off || !DUE(lose_at)) { return; }
    lose_at = 0;
    if (root) { root->present = root->enabled = false; root = NULL; }
    USBH_LL_Disconnect(&host);
}
static uint32_t pass_us = 500;                   /* the radio needs up to some 60 ms for a pass while it draws or decodes */
static void loop(int ms)
{
    const uint32_t e = now_us + (uint32_t)ms * (pass_us > 500u ? pass_us / 500u : 1u) * 1000u;
    while ((int32_t)(now_us - e) < 0) { UsbHub_Poll(&host); USBH_Process(&host); step_us(pass_us); }
}
static void boot(void)
{
    memset(P, 0, sizeof P); memset(&host, 0, sizeof host); lose_at = 0; root = NULL; app = A_IDLE; err_pct = 0; blocks = 0;
    USBH_Init(&host, user, HOST_HS); UsbHub_RootLost();
    USBH_RegisterClass(&host, USBH_MSC_CLASS); USBH_RegisterClass(&host, &UsbKbd_Class); USBH_RegisterClass(&host, &UsbHub_Class);
    USBH_Start(&host); loop(10);
}
static void insert(dev_t_* d) { root = d; d->present = true; d->enabled = false; USBH_LL_Connect(&host); }
static void pull(int in_us) { lose_at = (now_us + (uint32_t)in_us) | 1u; }
static int  pipes(void) { int n = 0; for (int i = 0; i < 11; i++) { n += (host.Pipes[i] & 0x8000u) != 0; } return n; }
static void key(dev_t_* d, uint8_t mod, uint8_t u) { memset(d->rep, 0, 8); d->rep[0] = mod; d->rep[2] = u; d->rep_new = true; }
static bool typed(dev_t_* d, uint8_t mod, uint8_t u, char want)
{
    const int hold = pass_us > 500u ? 3 : 60;                                /* always less than the 500 ms of the repetition */
    usbkbd_key_t k; key(d, mod, u); loop(hold);
    const bool ok = UsbKbd_Get(&k) && k.usage == u && k.ch == want && !UsbKbd_Get(&k);
    key(d, 0, 0); loop(hold * 2);
    return ok;
}
static bool io_ok(void)
{
    static uint32_t w[256], r[256]; static uint32_t s = 7;
    for (int i = 0; i < 256; i++) { s = s * 69069u + 1u; w[i] = s; }
    const uint32_t lba = s % 120u;
    return USBH_MSC_Write(&host, 0, lba, (uint8_t*)w, 2) == USBH_OK && USBH_MSC_Read(&host, 0, lba, (uint8_t*)r, 2) == USBH_OK && !memcmp(w, r, 1024) && !memcmp(disk[lba], w, 1024);
}

/* ---------------------------------------------------------------- tests */
static void t_direct(void)
{
    boot(); make(&stick, D_STICK);
    insert(&stick); loop(2000); CHECK(app == A_READY && io_ok() && !UsbHub_HasHub() && blocks == 1 && pipes() == 4);
    pull(100); loop(50); CHECK(app == A_GONE && blocks == 0 && pipes() == 0 && !io_ok());
    stick.no_lun = true; insert(&stick); loop(2000); CHECK(app == A_READY && io_ok());                /* GET_MAX_LUN refused */
    pull(100); loop(50);
    make(&kbd, D_KBD); insert(&kbd); loop(1500); CHECK(UsbHub_HasKeyboard() && app != A_READY && typed(&kbd, 0, 4, 'a') && typed(&kbd, 2, 4, 'A'));
    CHECK(!USBH_MSC_IsReady(&host) && !io_ok());                                                       /* FatFs has no business here */
    pull(100); loop(50); CHECK(!UsbHub_HasKeyboard() && pipes() == 0);
    make(&mouse, D_MOUSE); insert(&mouse); loop(1500); CHECK(!UsbHub_HasKeyboard() && app != A_READY); pull(1); loop(50);
    make(&stick, D_STICK); insert(&stick); loop(2000); CHECK(app == A_READY && io_ok()); pull(1); loop(50);
}

static void both(int first)
{
    boot(); make(&hub, D_HUB); make(&kbd, D_KBD); make(&stick, D_STICK);
    if (first == 0) { plug(&hub, 0, &kbd); plug(&hub, 3, &stick); }                                    /* already in when the hub is plugged */
    insert(&hub); loop(1000);
    if (first == 1) { plug(&hub, 1, &kbd); loop(1000); CHECK(UsbHub_HasKeyboard()); plug(&hub, 2, &stick); }
    if (first == 2) { plug(&hub, 1, &stick); loop(1500); CHECK(app == A_READY); plug(&hub, 2, &kbd); }
    loop(2500);
    CHECK(UsbHub_HasHub() && UsbHub_HasKeyboard() && app == A_READY);
    for (int i = 0; i < 20; i++) { CHECK(io_ok() && typed(&kbd, 0, (uint8_t)(4 + i), (char)('a' + i))); }
}

static void t_hub(void)
{
    for (int f = 0; f < 3; f++) {
        both(f);
        const int sp = f == 0 ? 3 : f == 1 ? 2 : 1, kp = f == 0 ? 0 : f == 1 ? 1 : 2, np = pipes();
        for (int i = 0; i < 5; i++) {                                                                  /* plug and unplug each */
            unplug(&hub, sp); loop(300); CHECK(app == A_GONE && blocks == 0 && UsbHub_HasKeyboard() && typed(&kbd, 0, 5, 'b') && !io_ok());
            plug(&hub, sp, &stick); loop(2500); CHECK(app == A_READY && io_ok());
            unplug(&hub, kp); loop(300); CHECK(!UsbHub_HasKeyboard() && app == A_READY && io_ok());
            plug(&hub, kp, &kbd); loop(1500); CHECK(UsbHub_HasKeyboard() && typed(&kbd, 0, 6, 'c'));
            CHECK(pipes() == np);
        }
        /* pulled out in the middle of a write: it ends soon and with an error, and the keyboard goes on */
        static uint8_t w[4096]; const uint32_t t0 = now_us;
        hub.p[sp].en = false; hub.p[sp].d = NULL; hub.p[sp].chg |= 1; stick.present = false;
        CHECK(USBH_MSC_Write(&host, 0, 3, w, 8) != USBH_OK); CHECK(now_us - t0 < 1500000u);
        const uint32_t t1 = now_us; CHECK(USBH_MSC_Write(&host, 0, 3, w, 8) != USBH_OK && now_us - t1 < 10000u);
        loop(500); CHECK(app == A_GONE && typed(&kbd, 0, 7, 'd') && blocks == 0);
        plug(&hub, sp, &stick); loop(2500); CHECK(app == A_READY && io_ok());
        pull(100); loop(100); CHECK(app == A_GONE && !UsbHub_HasKeyboard() && !UsbHub_HasHub() && pipes() == 0 && blocks == 0);
        insert(&hub); loop(4000); CHECK(app == A_READY && UsbHub_HasKeyboard() && io_ok());
    }
}

/* the hub is pulled at any moment of its life, also in the middle of a write */
static void t_pull(void)
{
    for (int i = 0; i < 400; i++) {
        boot(); make(&hub, D_HUB); make(&kbd, D_KBD); make(&stick, D_STICK); plug(&hub, 0, &kbd); plug(&hub, 1, &stick);
        insert(&hub); pull(i * 5000 + i * 7);
        loop(i * 5 + 60);
        if (lose_at) { (void)io_ok(); loop(60); }
        loop(20);
        CHECK(pipes() == 0 && blocks == 0 && host.gState == HOST_IDLE);
        insert(&hub); loop(4000);
        const bool ok = app == A_READY && UsbHub_HasKeyboard() && io_ok() && typed(&kbd, 0, 8, 'e');
        CHECK(ok); if (!ok) { printf("  pulled at step %d: app %d kbd %d state %d\n", i, app, UsbHub_HasKeyboard(), host.gState); break; }
    }
}

static void t_odd(void)
{
    /* what is not supported is left alone and disturbs nobody */
    both(1); make(&mouse, D_MOUSE); make(&kbd2, D_KBD);
    plug(&hub, 0, &mouse); plug(&hub, 3, &kbd2); loop(2500);
    CHECK(app == A_READY && io_ok() && typed(&kbd, 0, 9, 'f')); key(&kbd2, 0, 4); usbkbd_key_t k; loop(200); CHECK(!UsbKbd_Get(&k));
    /* the second keyboard takes over when it is plugged in again without the first */
    unplug(&hub, 1); loop(300); unplug(&hub, 3); loop(300); plug(&hub, 3, &kbd2); loop(1500); CHECK(typed(&kbd2, 0, 4, 'a'));
    /* a keyboard that refuses the boot protocol, and one that never answers */
    both(2); unplug(&hub, 2); loop(300); kbd.no_protocol = true; plug(&hub, 2, &kbd); loop(1500); CHECK(typed(&kbd, 0, 4, 'a'));
    make(&kbd2, D_KBD); kbd2.mute = true; plug(&hub, 0, &kbd2); loop(20000); CHECK(io_ok() && typed(&kbd, 0, 4, 'a'));
    CHECK(app == A_READY);
    /* a noisy cable */
    for (int s = 1; s < 25; s++) {
        boot(); rnd = (uint32_t)s; make(&hub, D_HUB); make(&kbd, D_KBD); make(&stick, D_STICK); plug(&hub, 0, &kbd); plug(&hub, 1, &stick);
        err_pct = 5; insert(&hub); loop(12000);
        const bool ok = app == A_READY && UsbHub_HasKeyboard(); CHECK(ok); if (!ok) { printf("  seed %d app %d kbd %d g %d\n", s, app, UsbHub_HasKeyboard(), host.gState); }
        for (int i = 0; i < 5; i++) { CHECK(io_ok()); }
        err_pct = 0;
    }
    /* rubbish as configuration descriptor, direct and behind the hub: neither hangs nor writes outside */
    srand(3);
    for (int i = 0; i < 1500; i++) {
        memcpy(cfg_odd, i & 1 ? cfg_kbd : cfg_stick, i & 1 ? sizeof cfg_kbd : sizeof cfg_stick);
        for (int j = 60; j < 300; j++) { cfg_odd[j] = (uint8_t)rand(); }
        for (int j = 0; j < 4; j++) { cfg_odd[2 + rand() % 60] = (uint8_t)(rand() % 3 ? rand() : 0); }
        boot(); make(&stick, i & 1 ? D_KBD : D_STICK); stick.cfg = cfg_odd; stick.cfg_len = 300;
        if (i & 2) { make(&hub, D_HUB); plug(&hub, 0, &stick); insert(&hub); } else { insert(&stick); }
        quiet = 1; loop(i & 2 ? 900 : 500); quiet = 0;                          /* the bus rules may be broken here */
        pull(1); loop(20); CHECK(pipes() == 0 && blocks == 0);
    }
}

static void t_keys(void)
{
    usbkbd_key_t k; int n = 0; uint8_t r[8] = { 0 };
    UsbKbd_Reset(); UsbKbd_SetLayout(UK_LAYOUT_ES);
#define ONE(m, u) (memset(r, 0, 8), UsbKbd_Report(r, 0), r[0] = (m), r[2] = (u), UsbKbd_Report(r, 0), UsbKbd_Get(&k) ? k.ch : -1)
    CHECK(ONE(2, 0x24) == '/' && ONE(0x40, 0x1F) == '@' && ONE(2, 0x2D) == '?' && ONE(0, 0x38) == '-' && ONE(0, 0x37) == '.' && ONE(2, 0x27) == '=' && ONE(0, 0x2C) == ' ' && ONE(0, 0x33) == 0);
    CHECK(ONE(0, 0x54) == '/' && ONE(0, 0x62) == '0' && ONE(0, 0x61) == '9' && ONE(0, 0x63) == '.' && ONE(0, 0x64) == '<');
    UsbKbd_SetLayout(UK_LAYOUT_US);
    CHECK(ONE(0, 0x38) == '/' && ONE(2, 0x1F) == '@' && ONE(2, 0x38) == '?' && ONE(0, 0x33) == ';');
    CHECK(ONE(0, 0x39) == -1 && ONE(0, 4) == 'A' && ONE(2, 4) == 'a' && ONE(0, 0x1E) == '1' && ONE(0, 0x39) == -1 && ONE(0, 4) == 'a');      /* caps lock */
    CHECK(ONE(1, 9) == 'f' && k.ctrl && !k.shift);
    /* two keys together, then too many, then release */
    memset(r, 0, 8); UsbKbd_Report(r, 0); r[2] = 4; UsbKbd_Report(r, 0); r[3] = 5; UsbKbd_Report(r, 0); memset(r + 2, 1, 6); UsbKbd_Report(r, 0); memset(r, 0, 8); r[2] = 5; r[3] = 4; UsbKbd_Report(r, 0);
    CHECK(UsbKbd_Get(&k) && k.ch == 'a' && UsbKbd_Get(&k) && k.ch == 'b' && !UsbKbd_Get(&k));
    /* repetition: from 500 ms, 16 per second, and never piled up */
    memset(r, 0, 8); UsbKbd_Report(r, 1000); r[2] = 0x2A; UsbKbd_Report(r, 1000); CHECK(UsbKbd_Get(&k) && !k.repeat);
    for (uint32_t t = 1000; t < 2500; t++) { UsbKbd_Tick(t); while (UsbKbd_Get(&k)) { CHECK(k.repeat && t >= 1500); n++; } }
    CHECK(n >= 16 && n <= 18);
    for (uint32_t t = 2500; t < 9000; t++) { UsbKbd_Tick(t); }
    CHECK(UsbKbd_Get(&k) && !UsbKbd_Get(&k));
    memset(r, 0, 8); UsbKbd_Report(r, 9000); r[2] = 4; UsbKbd_Report(r, 9000); CHECK(UsbKbd_Get(&k));
    UsbKbd_Tick(9008); UsbKbd_Tick(9900); CHECK(!UsbKbd_Get(&k));                                       /* a pause of the radio is not a key held down */
    memset(r, 0, 8); UsbKbd_Report(r, 9000); for (uint32_t t = 9000; t < 11000; t++) { UsbKbd_Tick(t); } CHECK(!UsbKbd_Get(&k));
    for (int i = 0; i < 40; i++) { (void)0; memset(r, 0, 8); UsbKbd_Report(r, 0); r[2] = (uint8_t)(4 + i % 20); UsbKbd_Report(r, 0); }
    for (n = 0; UsbKbd_Get(&k); n++) { } CHECK(n == 16);
    UsbKbd_Reset(); UsbKbd_SetLayout(UK_LAYOUT_ES);
}

int main(void)
{
    t_keys(); t_direct(); t_hub(); t_pull(); t_odd();
    for (pass_us = 30000; pass_us <= 60000; pass_us += 30000) { t_direct(); t_hub(); t_pull(); printf("passes of %u ms: %d failures\n", pass_us / 1000u, fails); }
    printf("p14: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
