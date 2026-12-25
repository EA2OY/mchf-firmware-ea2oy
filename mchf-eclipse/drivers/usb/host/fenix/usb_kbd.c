/* EA2OY fork - USB keyboard. GPLv3. See usb_kbd.h. */
#include "usb_kbd.h"
#include <string.h>

#define QUEUE       16u          /* power of two */
#define REPEAT_1ST  500u
#define REPEAT_NEXT 60u

static struct {
    uint8_t      old[6];
    uint8_t      layout;
    bool         caps;
    usbkbd_key_t q[QUEUE];
    uint8_t      wr, rd;
    usbkbd_key_t held;           /* last key pressed; usage 0 = none */
    uint32_t next_ms, tick_ms;
} K;

void UsbKbd_SetLayout(uint8_t layout) { K.layout = layout; }

void UsbKbd_Reset(void)
{
    const uint8_t l = K.layout;
    memset(&K, 0, sizeof(K));
    K.layout = l;
}

static void push(const usbkbd_key_t* k)
{
    if ((uint8_t)(K.wr - K.rd) < QUEUE) { K.q[K.wr & (QUEUE - 1u)] = *k; K.wr++; }
}

uint8_t UsbKbd_Get(usbkbd_key_t* k)
{
    if (K.rd == K.wr) { return false; }
    *k = K.q[K.rd & (QUEUE - 1u)];
    K.rd++;
    return true;
}

/* usages 0x1E..0x38 without the letters, and 0x64: plain, Shift, AltGr. A blank is "no character here" */
static const char es[][4] = {
    "1!|", "2\"@", "3 #", "4$~", "5% ", "6& ", "7/ ", "8( ", "9) ", "0= ",       /* 0x1E */
    "   ", "   ", "   ", "   ", "   ",                                           /* 0x28 Enter Esc Bksp Tab Space */
    "'? ", "   ", "`^[", "+*]", "  }", "  }", "   ", "  {", "  \\", ",; ", ".: ", "-_ ",
};
static const char us[][4] = {
    "1! ", "2@ ", "3# ", "4$ ", "5% ", "6^ ", "7& ", "8* ", "9( ", "0) ",
    "   ", "   ", "   ", "   ", "   ",
    "-_ ", "=+ ", "[{ ", "]} ", "\\| ", "\\| ", ";: ", "'\" ", "`~ ", ",< ", ".> ", "/? ",
};
_Static_assert(sizeof(es) / 4 == 0x38 - 0x1E + 1 && sizeof(us) == sizeof(es), "one entry per usage 0x1E..0x38");

static char to_char(uint8_t u, bool shift, bool altgr)
{
    if (u >= 0x04 && u <= 0x1D) {
        if (altgr) { return '\0'; }
        return (char)((shift != K.caps ? 'A' : 'a') + (u - 0x04));
    }
    if (u == 0x2C) { return ' '; }
    if (u >= 0x54 && u <= 0x57) { return "/*-+"[u - 0x54]; }               /* keypad */
    if (u >= 0x59 && u <= 0x61) { return (char)('1' + (u - 0x59)); }
    if (u == 0x62) { return '0'; }
    if (u == 0x63) { return '.'; }
    if (u == 0x64) { return K.layout == UK_LAYOUT_ES ? (altgr ? '\0' : shift ? '>' : '<') : (altgr ? '\0' : shift ? '|' : '\\'); }
    if (u < 0x1E || u > 0x38) { return '\0'; }
    const char c = (K.layout == UK_LAYOUT_ES ? es : us)[u - 0x1E][altgr ? 2 : shift ? 1 : 0];
    return c == ' ' ? '\0' : c;
}

void UsbKbd_Report(const uint8_t r[8], uint32_t now_ms)
{
    if (r[2] == 0x01u) { return; }                      /* too many keys at once: says nothing */
    const uint8_t mod = r[0];
    const bool shift = (mod & 0x22u) != 0u, ctrl = (mod & 0x11u) != 0u, alt = (mod & 0x04u) != 0u, altgr = (mod & 0x40u) != 0u;
    bool held = false;
    for (int i = 2; i < 8; i++) {
        const uint8_t u = r[i];
        if (u < 0x04u) { continue; }
        if (u == K.held.usage) { held = true; }
        if (memchr(K.old, u, sizeof(K.old)) != NULL) { continue; }
        if (u == 0x39u) { K.caps = !K.caps; continue; }
        const usbkbd_key_t k = { u, to_char(u, shift, altgr), shift, ctrl, alt, 0u };
        push(&k);
        K.held = k;
        K.next_ms = now_ms + REPEAT_1ST;
        K.tick_ms = now_ms;
        held = true;
    }
    if (!held) { K.held.usage = 0u; }
    memcpy(K.old, r + 2, sizeof(K.old));
}

void UsbKbd_Tick(uint32_t now_ms)
{
    const uint32_t gap = now_ms - K.tick_ms;
    K.tick_ms = now_ms;
    if (gap > 100u) { K.next_ms += gap; return; }       /* the radio was busy: the key may have been released meanwhile */
    if (!K.held.usage || (int32_t)(now_ms - K.next_ms) < 0) { return; }
    K.next_ms = now_ms + REPEAT_NEXT;
    if (K.rd != K.wr) { return; }                       /* the radio is busy: do not pile them up */
    usbkbd_key_t k = K.held;
    k.repeat = 1u;
    push(&k);
}
