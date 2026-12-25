/* EA2OY fork - USB host for a hub, a keyboard and a memory stick. GPLv3. See usb_hub.h.
 *
 * The ST library handles one device: it keeps doing so for whatever is in the socket of the radio, and it
 * goes on driving the memory stick. If the socket holds a hub, this file takes over after its enumeration:
 * it powers the ports, watches them with GET_PORT_STATUS, resets and enumerates one device at a time and
 * then either runs the keyboard itself or lends the handle of the library to the stick, with the stick's
 * address, as if it had just been given one. FatFs does not notice the difference.
 *
 * Everything runs in the main loop and nothing waits: each pass does one short step. This file has its own
 * pair of control pipes and never touches those of the library, except to hand them over.
 *
 * Not supported, and left alone: a hub behind another one, a second keyboard, a second stick, anything else. */
#include "usb_hub.h"
#include "usb_kbd.h"
#include "usbh_ioreq.h"
#include "usbh_pipes.h"
#include <string.h>

#define PORTS_MAX    7u
#define NO_PIPE      0xFFu
#define CTL_MS       500u                    /* one control transfer, see X.age */
#define PASS_MS      50u
#define REST_MS      5u                      /* for a halted channel to come to rest */
#define SCAN_MS      30u                     /* between questions to the hub */
#define DEBOUNCE_MS  150u
#define TRIES        3u
#define KBD_ERRORS   20u
#define LIB_ENUM_MS  8000u                   /* the library gets this long to start a stick */
#define ADDR(port)   ((uint8_t)((port) + 2u)) /* port from 0; 1 is the address of what is in the socket */

/* hub class requests */
#define F_PORT_RESET 4u
#define F_PORT_POWER 8u
#define F_C_CONNECT  16u
#define ST_CONNECT   0x0001u
#define ST_ENABLE    0x0002u
#define ST_LOW_SPEED 0x0200u

typedef enum { X_IDLE = 0, X_SETUP, X_SETUP_W, X_IN, X_IN_W, X_STAT_IN, X_STAT_IN_W, X_STAT_OUT, X_STAT_OUT_W, X_REST } xstate_t;
typedef enum { R_BUSY = 0, R_OK, R_STALL, R_FAIL } res_t;
typedef enum { P_EMPTY = 0, P_DEBOUNCE, P_ENUM, P_KBD, P_STICK, P_IGNORED } pstate_t;
typedef enum { H_OFF = 0, H_DESC, H_POWER, H_SETTLE, H_RUN } hstate_t;
typedef enum { E_RESET = 0, E_RESET_W, E_STATUS, E_CLEAR, E_RECOVER, E_DEV8, E_ADDR, E_ADDR_W, E_DEV, E_CFG9, E_CFG } estate_t;
typedef enum { B_OFF = 0, B_CONFIG, B_PROTOCOL, B_IDLE, B_OPEN, B_RUN, B_DEAD } bstate_t;

typedef struct { uint8_t addr, speed, mps0; } usbdev_t;

static volatile bool s_lost;

/* control transfers, one at a time */
static struct {
    uint8_t  in, out;                        /* pipes */
    xstate_t st;
    res_t    res;                            /* what to report after X_REST */
    uint8_t  tries;
    uint32_t last, rest;
    uint16_t age;                            /* ms in progress. A long pause of the main loop counts as PASS_MS: the
                                              * transfer may well have ended meanwhile, and nobody has looked yet */
    usbdev_t    d;
    USB_Setup_TypeDef setup;
    uint8_t* buf;
    uint16_t len;
} X = { .in = NO_PIPE, .out = NO_PIPE };

static struct {
    hstate_t st;
    usbdev_t    d;
    uint8_t  ports, port, busy;              /* port: next to look at; busy: port being enumerated + 1 */
    uint16_t good_ms;
    uint32_t t;
    uint8_t  step;                           /* 0: read status, 1: clear a change bit */
    uint8_t  change;                         /* bits to clear */
    struct { pstate_t st; uint8_t tries; uint32_t t; } p[PORTS_MAX];
    uint8_t  stick;                          /* port + 1 */
    bool     stick_up;                       /* the library reached its class driver */
    uint32_t stick_t;
} H;

static struct {
    estate_t st;
    usbdev_t    d;
    uint32_t t;
} E;

static struct {
    bstate_t st;
    usbdev_t    d;
    uint8_t  port;                           /* + 1; 0 = in the socket */
    uint8_t  cfg, itf, ep, pipe, errors, tries;
    uint16_t mps;
    uint32_t interval, t;
    bool     rest;                           /* its channel was stopped after an error */
} B = { .pipe = NO_PIPE };

static _Alignas(4) uint8_t s_desc[18];
static _Alignas(4) uint8_t s_rep[64];

uint8_t UsbHub_HasKeyboard(void) { return B.st == B_RUN; }
uint8_t UsbHub_HasHub(void)      { return H.st != H_OFF; }
void UsbHub_RootLost(void)    { s_lost = true; }

/* ---------------------------------------------------------------- control transfers */
static void pipe_free(USBH_HandleTypeDef* h, uint8_t* p)
{
    if (*p != NO_PIPE) { (void)USBH_ClosePipe(h, *p); (void)USBH_FreePipe(h, *p); *p = NO_PIPE; }
}

static void ctl_end(USBH_HandleTypeDef* h, res_t r, uint32_t now)
{
    if (r == R_FAIL) { (void)USBH_ClosePipe(h, X.in); (void)USBH_ClosePipe(h, X.out); }
    X.res = r;
    X.rest = now;
    X.st = X_REST;
}

/* Call until it says something else than R_BUSY. Only one owner at a time: see UsbHub_Poll */
static res_t ctl(USBH_HandleTypeDef* h, const usbdev_t* d, uint8_t type, uint8_t req, uint16_t val, uint16_t idx, void* buf, uint16_t len, uint32_t now)
{
    USBH_URBStateTypeDef u;
    X.age = (uint16_t)(X.age + ((uint32_t)(now - X.last) > PASS_MS ? PASS_MS : (now - X.last)));
    X.last = now;
    if (X.st != X_IDLE && X.st != X_REST && X.age > CTL_MS) { X.tries = TRIES; ctl_end(h, R_FAIL, now); return R_BUSY; }
    switch (X.st) {
    case X_IDLE:
        if (X.in == NO_PIPE)  { X.in  = USBH_AllocPipe(h, 0x80u); }
        if (X.out == NO_PIPE) { X.out = USBH_AllocPipe(h, 0x00u); }
        if (X.in == NO_PIPE || X.out == NO_PIPE) { return R_FAIL; }
        X.d = *d;
        X.setup.b.bmRequestType = type;
        X.setup.b.bRequest = req;
        X.setup.b.wValue.w = val;
        X.setup.b.wIndex.w = idx;
        X.setup.b.wLength.w = len;
        X.buf = (uint8_t*)buf;
        X.len = len;
        X.tries = 0u;
        X.age = 0u;
        (void)USBH_OpenPipe(h, X.in, 0x80u, d->addr, d->speed, USB_EP_TYPE_CTRL, d->mps0);
        (void)USBH_OpenPipe(h, X.out, 0x00u, d->addr, d->speed, USB_EP_TYPE_CTRL, d->mps0);
        X.st = X_SETUP;
        /* fall through */
    case X_SETUP:
        (void)USBH_CtlSendSetup(h, (uint8_t*)X.setup.d8, X.out);
        X.st = X_SETUP_W;
        break;
    case X_SETUP_W:
        u = USBH_LL_GetURBState(h, X.out);
        if (u == USBH_URB_DONE) { X.st = X.len ? X_IN : X_STAT_IN; }
        else if (u == USBH_URB_NOTREADY) { X.st = X_SETUP; }
        else if (u == USBH_URB_ERROR || u == USBH_URB_STALL) { ctl_end(h, R_FAIL, now); }
        break;
    case X_IN:
        (void)USBH_CtlReceiveData(h, X.buf, X.len, X.in);
        X.st = X_IN_W;
        break;
    case X_IN_W:
        u = USBH_LL_GetURBState(h, X.in);
        if (u == USBH_URB_DONE) { X.st = X_STAT_OUT; }
        else if (u == USBH_URB_STALL) { ctl_end(h, R_STALL, now); }
        else if (u == USBH_URB_ERROR) { ctl_end(h, R_FAIL, now); }
        break;
    case X_STAT_OUT:
        (void)USBH_CtlSendData(h, NULL, 0u, X.out, 0u);
        X.st = X_STAT_OUT_W;
        break;
    case X_STAT_OUT_W:
        u = USBH_LL_GetURBState(h, X.out);
        if (u == USBH_URB_DONE) { X.st = X_IDLE; return R_OK; }
        if (u == USBH_URB_NOTREADY) { X.st = X_STAT_OUT; }
        else if (u == USBH_URB_ERROR || u == USBH_URB_STALL) { ctl_end(h, R_FAIL, now); }
        break;
    case X_STAT_IN:
        (void)USBH_CtlReceiveData(h, NULL, 0u, X.in);
        X.st = X_STAT_IN_W;
        break;
    case X_STAT_IN_W:
        u = USBH_LL_GetURBState(h, X.in);
        if (u == USBH_URB_DONE) { X.st = X_IDLE; return R_OK; }
        if (u == USBH_URB_STALL) { ctl_end(h, R_STALL, now); }
        else if (u == USBH_URB_ERROR) { ctl_end(h, R_FAIL, now); }
        break;
    case X_REST:
        if ((uint32_t)(now - X.rest) < REST_MS) { break; }
        if (X.res == R_FAIL && ++X.tries < TRIES) {
            (void)USBH_OpenPipe(h, X.in, 0x80u, X.d.addr, X.d.speed, USB_EP_TYPE_CTRL, X.d.mps0);
            (void)USBH_OpenPipe(h, X.out, 0x00u, X.d.addr, X.d.speed, USB_EP_TYPE_CTRL, X.d.mps0);
            X.st = X_SETUP;
            break;
        }
        X.st = X_IDLE;
        return X.res;
    }
    return R_BUSY;
}

/* ---------------------------------------------------------------- descriptors */
typedef struct { bool kbd, stick; uint8_t cfg, itf, ep, interval; uint16_t mps; } found_t;

/* looks for a boot keyboard and a memory stick in a configuration descriptor. Trusts nothing in it */
static void parse_cfg(const uint8_t* b, uint32_t n, found_t* f)
{
    memset(f, 0, sizeof(*f));
    if (n < 9u) { return; }
    f->cfg = b[5];
    bool in_kbd = false;
    for (uint32_t i = 0u; i + 2u <= n && b[i] >= 2u && i + b[i] <= n; i += b[i]) {
        const uint8_t* d = b + i;
        if (d[1] == USB_DESC_TYPE_INTERFACE && d[0] >= 9u) {
            in_kbd = !f->ep && d[3] == 0u && d[5] == 3u && d[6] == 1u && d[7] == 1u;
            if (in_kbd) { f->itf = d[2]; }
            if (d[5] == 8u && d[6] == 6u && d[7] == 0x50u) { f->stick = true; }
        } else if (d[1] == USB_DESC_TYPE_ENDPOINT && d[0] >= 7u && in_kbd && !f->ep && (d[2] & 0x80u) && (d[3] & 3u) == USB_EP_TYPE_INTR) {
            const uint16_t mps = (uint16_t)((d[4] | (d[5] << 8)) & 0x7FFu);
            if (mps >= 8u && mps <= sizeof(s_rep)) { f->ep = d[2]; f->mps = mps; f->interval = d[6]; f->kbd = true; }
        }
    }
}

/* ---------------------------------------------------------------- keyboard */
static void kbd_attach(const usbdev_t* d, const found_t* f, uint8_t port)
{
    B.d = *d;
    B.port = port;
    B.cfg = f->cfg;
    B.itf = f->itf;
    B.ep = f->ep;
    B.mps = f->mps;
    B.interval = f->interval < 8u ? 8u : f->interval > 20u ? 20u : f->interval;
    B.errors = B.tries = 0u;
    B.st = B_CONFIG;
}

static void kbd_detach(USBH_HandleTypeDef* h)
{
    pipe_free(h, &B.pipe);
    B.st = B_OFF;
    UsbKbd_Reset();
}

static bool kbd_wants_ctl(void) { return B.st >= B_CONFIG && B.st <= B_IDLE; }

static void kbd_setup_step(USBH_HandleTypeDef* h, uint32_t now)
{
    res_t r;
    switch (B.st) {
    case B_CONFIG:
        r = ctl(h, &B.d, 0x00u, USB_REQ_SET_CONFIGURATION, B.cfg, 0u, NULL, 0u, now);
        if (r == R_OK) { B.st = B_PROTOCOL; }
        else if (r != R_BUSY && ++B.tries >= TRIES) { B.st = B_DEAD; }
        break;
    case B_PROTOCOL:                         /* boot protocol. Some keyboards know no other and refuse */
        if (ctl(h, &B.d, 0x21u, 0x0Bu, 0u, B.itf, NULL, 0u, now) != R_BUSY) { B.st = B_IDLE; }
        break;
    case B_IDLE:                             /* a report only when something changes */
        if (ctl(h, &B.d, 0x21u, 0x0Au, 0u, B.itf, NULL, 0u, now) != R_BUSY) { B.st = B_OPEN; }
        break;
    default:
        break;
    }
}

static void kbd_step(USBH_HandleTypeDef* h, uint32_t now)
{
    if (B.st == B_OPEN) {
        if (B.pipe == NO_PIPE) { B.pipe = USBH_AllocPipe(h, B.ep); }
        if (B.pipe == NO_PIPE) { B.st = B_DEAD; return; }
        (void)USBH_OpenPipe(h, B.pipe, B.ep, B.d.addr, B.d.speed, USB_EP_TYPE_INTR, B.mps);
        (void)USBH_LL_SetToggle(h, B.pipe, 0u);
        memset(s_rep, 0, sizeof(s_rep));
        (void)USBH_InterruptReceiveData(h, s_rep, (uint8_t)B.mps, B.pipe);
        B.t = now;
        B.rest = false;
        B.st = B_RUN;
        return;
    }
    if (B.st != B_RUN) { return; }
    UsbKbd_Tick(now);
    if ((uint32_t)(now - B.t) < B.interval) { return; }
    B.t = now;
    if (B.rest) {                              /* the channel that failed is at rest by now: ask again */
        B.rest = false;
        (void)USBH_InterruptReceiveData(h, s_rep, (uint8_t)B.mps, B.pipe);
        return;
    }
    const USBH_URBStateTypeDef u = USBH_LL_GetURBState(h, B.pipe);
    if (u == USBH_URB_DONE) {
        B.errors = B.tries = 0u;
        if (USBH_LL_GetLastXferSize(h, B.pipe) >= 8u) { UsbKbd_Report(s_rep, now); }
    } else if (u == USBH_URB_STALL || ((u == USBH_URB_ERROR || u == USBH_URB_NOTREADY) && ++B.errors > KBD_ERRORS)) {
        /* set it up again from the start; if it does not answer it stays dead until it is plugged in again */
        kbd_detach(h);
        B.st = ++B.tries < TRIES ? B_CONFIG : B_DEAD;
        B.errors = 0u;
        return;
    } else if (u == USBH_URB_ERROR || u == USBH_URB_NOTREADY) {
        (void)USBH_ClosePipe(h, B.pipe);       /* after an error the channel repeats by itself: stop it before using it again */
        B.rest = true;
        return;
    }
    if (u == USBH_URB_IDLE) { B.errors = 0u; }
    /* no answer (NAK) leaves the channel halted: ask again */
    (void)USBH_InterruptReceiveData(h, s_rep, (uint8_t)B.mps, B.pipe);
}

/* ---------------------------------------------------------------- memory stick: the handle of the library */
/* the interrupt that says the hub has gone also writes gState: it must have the last word */
static void lib_state(USBH_HandleTypeDef* h, HOST_StateTypeDef st)
{
    __disable_irq();
    if (h->device.is_connected) { h->gState = st; }
    __enable_irq();
}

static void lib_park(USBH_HandleTypeDef* h)
{
    h->pActiveClass = &UsbHub_Class;
    lib_state(h, HOST_ABORT_STATE);            /* idle, and the functions of the MSC class refuse to work */
}

static void stick_attach(USBH_HandleTypeDef* h, const usbdev_t* d, uint8_t port, uint32_t now)
{
    h->pActiveClass = NULL;
    h->device.address = d->addr;
    h->device.speed = d->speed;
    h->device.current_interface = 0u;
    h->device.DevDesc.iManufacturer = h->device.DevDesc.iProduct = h->device.DevDesc.iSerialNumber = 0u;
    h->device.DevDesc.bNumConfigurations = 1u;
    h->Control.pipe_size = d->mps0;
    h->Control.errorcount = 0u;
    h->Control.state = CTRL_SETUP;
    h->RequestState = CMD_SEND;
    (void)USBH_OpenPipe(h, h->Control.pipe_in, 0x80u, d->addr, d->speed, USB_EP_TYPE_CTRL, d->mps0);
    (void)USBH_OpenPipe(h, h->Control.pipe_out, 0x00u, d->addr, d->speed, USB_EP_TYPE_CTRL, d->mps0);
    h->EnumState = ENUM_GET_CFG_DESC;
    lib_state(h, HOST_ENUMERATION);
    H.stick = port;
    H.stick_up = false;
    H.stick_t = now;
}

static void stick_detach(USBH_HandleTypeDef* h)
{
    H.stick = 0u;
    if (h->pUser != NULL) { h->pUser(h, HOST_USER_DISCONNECTION); }
    if (h->pActiveClass != NULL && h->pActiveClass != &UsbHub_Class) { (void)h->pActiveClass->DeInit(h); }
    (void)USBH_ClosePipe(h, h->Control.pipe_in);
    (void)USBH_ClosePipe(h, h->Control.pipe_out);
    h->RequestState = CMD_SEND;
    h->Control.state = CTRL_SETUP;
    lib_park(h);
}

/* the library is enumerating the stick: it uses CfgDesc_Raw, and two enumerations at once are one too many */
static bool lib_busy(const USBH_HandleTypeDef* h, uint32_t now)
{
    return H.stick && !H.stick_up && (uint32_t)(now - H.stick_t) < LIB_ENUM_MS && h->gState != HOST_ABORT_STATE;
}

/* ---------------------------------------------------------------- enumeration behind the hub */
static void enum_failed(uint32_t now)
{
    const uint8_t i = (uint8_t)(H.busy - 1u);
    H.busy = 0u;
    H.p[i].t = now;
    H.p[i].st = ++H.p[i].tries < TRIES ? P_DEBOUNCE : P_IGNORED;
}

static void enum_step(USBH_HandleTypeDef* h, uint32_t now)
{
    const uint8_t port = H.busy;             /* from 1, as the hub counts them */
    uint8_t* raw = h->device.CfgDesc_Raw;
    res_t r = R_BUSY;
    switch (E.st) {
    case E_RESET:
        r = ctl(h, &H.d, 0x23u, USB_REQ_SET_FEATURE, F_PORT_RESET, port, NULL, 0u, now);
        if (r == R_OK) { E.t = now; E.st = E_RESET_W; }
        break;
    case E_RESET_W:
        if ((uint32_t)(now - E.t) >= 30u) { E.st = E_STATUS; }
        return;
    case E_STATUS:
        r = ctl(h, &H.d, 0xA3u, USB_REQ_GET_STATUS, 0u, port, s_desc, 4u, now);
        if (r == R_OK) {
            const uint16_t s = LE16(s_desc);
            if (!(s & ST_CONNECT)) { r = R_FAIL; break; }
            if (s & ST_ENABLE) {
                E.d.addr = 0u;
                E.d.speed = (s & ST_LOW_SPEED) ? USBH_SPEED_LOW : USBH_SPEED_FULL;
                E.d.mps0 = 8u;
                E.st = E_CLEAR;
            } else if ((uint32_t)(now - E.t) > 500u) { r = R_FAIL; }
        }
        break;
    case E_CLEAR:
        r = ctl(h, &H.d, 0x23u, USB_REQ_CLEAR_FEATURE, F_C_CONNECT + 4u, port, NULL, 0u, now);
        if (r == R_OK) { E.t = now; E.st = E_RECOVER; }
        break;
    case E_RECOVER:
        if ((uint32_t)(now - E.t) >= 20u) { E.st = E_DEV8; }
        return;
    case E_DEV8:
        r = ctl(h, &E.d, 0x80u, USB_REQ_GET_DESCRIPTOR, USB_DESC_DEVICE, 0u, s_desc, 8u, now);
        if (r == R_OK) {
            const uint8_t m = s_desc[7];
            if (s_desc[1] != USB_DESC_TYPE_DEVICE || (m != 8u && m != 16u && m != 32u && m != 64u)) { r = R_FAIL; break; }
            E.d.mps0 = m;
            E.st = E_ADDR;
        }
        break;
    case E_ADDR:
        r = ctl(h, &E.d, 0x00u, USB_REQ_SET_ADDRESS, ADDR(port - 1u), 0u, NULL, 0u, now);
        if (r == R_OK) { E.d.addr = ADDR(port - 1u); E.t = now; E.st = E_ADDR_W; }
        break;
    case E_ADDR_W:
        if ((uint32_t)(now - E.t) >= 10u) { E.st = E_DEV; }
        return;
    case E_DEV:                              /* not needed here, but some devices expect to be asked */
        r = ctl(h, &E.d, 0x80u, USB_REQ_GET_DESCRIPTOR, USB_DESC_DEVICE, 0u, s_desc, 18u, now);
        if (r == R_OK) { E.st = E_CFG9; }
        break;
    case E_CFG9:
        r = ctl(h, &E.d, 0x80u, USB_REQ_GET_DESCRIPTOR, USB_DESC_CONFIGURATION, 0u, raw, 9u, now);
        if (r == R_OK) { E.st = E_CFG; }
        break;
    case E_CFG: {
        const uint16_t total = LE16(raw + 2);
        /* raw[2..3] is overwritten with the same value by the answer */
        const uint16_t n = total < 9u ? 9u : total > sizeof(h->device.CfgDesc_Raw) ? (uint16_t)sizeof(h->device.CfgDesc_Raw) : total;
        r = ctl(h, &E.d, 0x80u, USB_REQ_GET_DESCRIPTOR, USB_DESC_CONFIGURATION, 0u, raw, X.st == X_IDLE ? n : X.len, now);
        if (r == R_OK) {
            const uint32_t got = LE16(raw + 2) < X.len ? LE16(raw + 2) : X.len;
            found_t f;
            parse_cfg(raw, got, &f);
            H.busy = 0u;
            if (f.kbd && (B.st == B_OFF || B.st == B_DEAD)) { kbd_detach(h); kbd_attach(&E.d, &f, port); H.p[port - 1u].st = P_KBD; }
            else if (f.stick && !H.stick) { stick_attach(h, &E.d, port, now); H.p[port - 1u].st = P_STICK; }
            else { H.p[port - 1u].st = P_IGNORED; }
            return;
        }
        break;
    }
    }
    if (r == R_FAIL || r == R_STALL) { enum_failed(now); }
}

/* ---------------------------------------------------------------- hub */
static void port_gone(USBH_HandleTypeDef* h, uint8_t i)
{
    if (H.p[i].st == P_KBD && B.port == i + 1u) { kbd_detach(h); }
    if (H.p[i].st == P_STICK && H.stick == i + 1u) { stick_detach(h); }
    H.p[i].st = P_EMPTY;
    H.p[i].tries = 0u;
}

static void hub_step(USBH_HandleTypeDef* h, uint32_t now)
{
    res_t r;
    switch (H.st) {
    case H_DESC:
        r = ctl(h, &H.d, 0xA0u, USB_REQ_GET_DESCRIPTOR, 0x2900u, 0u, s_desc, 9u, now);
        if (r == R_OK) {
            H.ports = s_desc[2] > PORTS_MAX ? PORTS_MAX : s_desc[2];
            H.good_ms = (uint16_t)(s_desc[5] * 2u + 100u);
            H.port = 0u;
            H.st = H.ports ? H_POWER : H_OFF;
        } else if (r != R_BUSY) { H.st = H_OFF; }
        break;
    case H_POWER:
        if (ctl(h, &H.d, 0x23u, USB_REQ_SET_FEATURE, F_PORT_POWER, (uint16_t)(H.port + 1u), NULL, 0u, now) == R_BUSY) { break; }
        if (++H.port >= H.ports) { H.port = 0u; H.t = now; H.st = H_SETTLE; }
        break;
    case H_SETTLE:
        if ((uint32_t)(now - H.t) >= H.good_ms) { H.step = 0u; H.st = H_RUN; }
        break;
    case H_RUN: {
        if (H.step == 0u) {
            if (X.st == X_IDLE && (uint32_t)(now - H.t) < SCAN_MS) { break; }
            r = ctl(h, &H.d, 0xA3u, USB_REQ_GET_STATUS, 0u, (uint16_t)(H.port + 1u), s_desc, 4u, now);
            if (r == R_BUSY) { break; }
            H.t = now;
            const uint8_t i = H.port;
            if (r != R_OK) { H.port = (uint8_t)((i + 1u) % H.ports); break; }
            const uint16_t s = LE16(s_desc);
            H.change = s_desc[2] & 0x1Fu;
            if (H.p[i].st != P_EMPTY && (!(s & ST_CONNECT) || (H.change & 1u))) { port_gone(h, i); }
            if (s & ST_CONNECT) {
                /* a device in use whose port was switched off (noise, overcurrent) starts again from the reset */
                if ((H.p[i].st == P_KBD || H.p[i].st == P_STICK) && !(s & ST_ENABLE)) { port_gone(h, i); }
                if (H.p[i].st == P_EMPTY) { H.p[i].st = P_DEBOUNCE; H.p[i].t = now; }
            }
            if (H.change) { H.step = 1u; }
            else { H.port = (uint8_t)((i + 1u) % H.ports); }
            break;
        }
        uint8_t b = 0u;
        while (!(H.change & (1u << b))) { b++; }
        r = ctl(h, &H.d, 0x23u, USB_REQ_CLEAR_FEATURE, (uint16_t)(F_C_CONNECT + b), (uint16_t)(H.port + 1u), NULL, 0u, now);
        if (r == R_BUSY) { break; }
        H.change &= (uint8_t)~(1u << b);
        if (!H.change) { H.step = 0u; H.port = (uint8_t)((H.port + 1u) % H.ports); }
        break;
    }
    default:
        break;
    }
}

static void all_off(void)
{
    X.st = X_IDLE;                            /* the library has already taken all the pipes back */
    X.in = X.out = B.pipe = NO_PIPE;
    memset(&H, 0, sizeof(H));                 /* also an enumeration that was halfway */
    B.st = B_OFF;
    UsbKbd_Reset();
}

void UsbHub_Poll(USBH_HandleTypeDef* h)
{
    const uint32_t now = HAL_GetTick();
    if (s_lost) {
        s_lost = false;
        all_off();
        /* the library waits 100 ms right after a connection and then goes on, even if the device has gone meanwhile */
        __disable_irq();
        if (!h->device.is_connected && h->gState != HOST_IDLE) { h->gState = HOST_DEV_DISCONNECTED; }
        __enable_irq();
        return;
    }
    if (!h->device.is_connected) { return; }
    if (H.st != H_OFF && !H.stick && h->gState == HOST_CLASS) { lib_park(h); }
    if (H.stick && h->gState == HOST_CLASS && h->pActiveClass != NULL && h->pActiveClass != &UsbHub_Class) { H.stick_up = true; }
    kbd_step(h, now);

    /* the control pipes have one user at a time, who keeps them until its transfer ends */
    if (H.busy) { enum_step(h, now); return; }
    if (H.st == H_OFF) { if (kbd_wants_ctl()) { kbd_setup_step(h, now); } return; }
    if (X.st == X_IDLE && H.st == H_RUN && H.step == 0u) {
        if (kbd_wants_ctl()) { kbd_setup_step(h, now); return; }
        for (uint8_t i = 0u; i < H.ports && !lib_busy(h, now); i++) {
            if (H.p[i].st == P_DEBOUNCE && (uint32_t)(now - H.p[i].t) >= DEBOUNCE_MS) {
                H.p[i].st = P_ENUM;
                H.busy = (uint8_t)(i + 1u);
                E.st = E_RESET;
                return;
            }
        }
    }
    if (X.st != X_IDLE && kbd_wants_ctl() && X.d.addr == B.d.addr) { kbd_setup_step(h, now); return; }
    hub_step(h, now);
}

/* ---------------------------------------------------------------- what the library sees */
static USBH_StatusTypeDef cls_ok(USBH_HandleTypeDef* h) { (void)h; return USBH_OK; }

static USBH_StatusTypeDef hub_init(USBH_HandleTypeDef* h)
{
    memset(&H, 0, sizeof(H));
    H.d.addr = h->device.address;
    H.d.speed = h->device.speed;
    H.d.mps0 = h->Control.pipe_size;
    H.st = H_DESC;
    return USBH_OK;
}

static USBH_StatusTypeDef kbd_init(USBH_HandleTypeDef* h)
{
    const usbdev_t d = { h->device.address, h->device.speed, h->Control.pipe_size };
    const uint32_t total = h->device.CfgDesc.wTotalLength;
    found_t f;
    parse_cfg(h->device.CfgDesc_Raw, total < sizeof(h->device.CfgDesc_Raw) ? total : sizeof(h->device.CfgDesc_Raw), &f);
    if (!f.kbd) { return USBH_FAIL; }          /* a mouse, a gamepad... */
    kbd_attach(&d, &f, 0u);
    return USBH_OK;
}

USBH_ClassTypeDef UsbHub_Class = { "HUB", 0x09u, hub_init, cls_ok, cls_ok, cls_ok, cls_ok, NULL };
USBH_ClassTypeDef UsbKbd_Class = { "KBD", 0x03u, kbd_init, cls_ok, cls_ok, cls_ok, cls_ok, NULL };
