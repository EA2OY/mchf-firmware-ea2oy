/* EA2OY P15: NAVTEX messages: colours, repeated and hidden ones. GPLv3. */
#include <stdio.h>
#include <string.h>
#include "navtex_msg.h"

static char out[2048]; static int n; static uint8_t last;
static void put(char c, uint8_t col) { if (n < 2047) { out[n++] = c; out[n] = 0; } if (c > ' ') { last = col; } }
static uint32_t now = 1000;
static const char* say(const char* s) { n = 0; out[0] = 0; while (*s) { NavtexMsg_Put(*s++, 5, now, put); } return out; }
static int fails;
#define CK(c) do { if (!(c)) { fails++; printf("FAILED line %d: %s\n%s\n", __LINE__, #c, out); } } while (0)
#define TXT "NAVAREA THREE 123/26 WRECK IN 41-20N 002-11E\n"

int main(void)
{
    uint16_t a, b, c;
    say("ZCZC EA12\n" TXT "NNNN\n");            CK(strstr(out, "NAVEGACION") && strstr(out, "WRECK") && !strstr(out, "ZCZ") && last == NVM_WARN);
    say("ZCZC EA12\n" TXT "NNNN\n");            CK(strstr(out, "YA RECIBIDO") && !strstr(out, "WRECK"));
    say("ZCZC EA12\nA DIFFERENT TEXT WITH THE SAME NUMBER\nNNNN\n"); CK(strstr(out, "DIFFERENT TEXT"));
    say("ZCZC XA12\nSHORT\nNNNN\n");            CK(strstr(out, "SHORT"));
    say("ZCZC ED07\nMAYDAY RELAY VESSEL SINKING\nNNNN\n");           CK(last == NVM_ALERT);
    say("ZCZC ED07\nMAYDAY RELAY VESSEL SINKING\nNNNN\n");           CK(strstr(out, "MAYDAY"));   /* rescue: always */
    NavtexMsg_SetHidden(0x3FFF);
    say("ZCZC FE45\nFORECAST FOR THE NEXT DAY\nNNNN\n");             CK(strstr(out, "OCULTO") && !strstr(out, "NEXT DAY"));
    say("ZCZC FE00\nURGENT FORECAST FOR THE DAY\nNNNN\n");           CK(strstr(out, "URGENT"));
    say("ZCZC FD08\nMAN OVERBOARD OFF PALOS\nNNNN\n");               CK(strstr(out, "OVERBOARD"));
    NavtexMsg_SetHidden(0);
    say("ZCZC GA33\nBAD ****** *** ***** *** ** COPY OF IT\nNNNN\n"); say("ZCZC GA33\nBAD ****** *** ***** *** ** COPY OF IT\nNNNN\n");
    CK(strstr(out, "COPY"));                    /* a bad copy does not count as received */
    now += 73 * 60;
    say("ZCZC EA12\n" TXT "NNNN\n");            CK(strstr(out, "WRECK"));
    say("CZZCZ LOOSE ZC TEXT Z.\n");            CK(!strcmp(out + 0, "CZZCZ LOOSE ZC TEXT Z.\n"));
    say("ZCZC EB12\nFIRST PART ZCZC EB13\nOTHER GALE\nNNNN\n");      CK(strstr(out, "FIRST PART") && strstr(out, "EB13 TEMPORAL"));
    NavtexMsg_Counts(&a, &b, &c);               CK(b == 1 && c == 1);
    printf("NAVTEX messages: %u shown, %u repeated, %u hidden\n%s\n", a, b, c, fails ? "FAILED" : "PASSED");
    return fails != 0;
}
