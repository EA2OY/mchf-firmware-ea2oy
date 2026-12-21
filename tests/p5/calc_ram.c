/* calc_ram.c — RAM exacta del decodificador FT8/FT2/FT4 por OSR (EA2OY P5). */
#include <stdio.h>
#include "ftx.h"

static uint32_t mem(ftx_proto_t p, int t, int f, uint32_t* wf) {
    Ftx_SetOsr(t, f);
    return Ftx_MemNeeded(p, wf);
}

int main(void) {
    uint32_t wf = 0;
    uint32_t base8 = mem(FTX_FT8, 1, 1, &wf);
    printf("FT8 1x1: total=%u B (%u kB) waterfall=%u B\n", base8, base8/1024, wf);
    int combos[3][2] = {{2,1},{1,2},{2,2}};
    for (int i = 0; i < 3; i++) {
        uint32_t t = mem(FTX_FT8, combos[i][0], combos[i][1], &wf);
        printf("FT8 %dx%d: total=%u B (%u kB) +%u vs 1x1\n", combos[i][0], combos[i][1], t, t/1024, t-base8);
    }
    printf("--- FT2 (nuevo) ---\n");
    uint32_t f2 = mem(FTX_FT2, 1, 1, &wf);
    printf("FT2 1x1: total=%u B (%u kB) waterfall=%u B\n", f2, f2/1024, wf);
    f2 = mem(FTX_FT2, 2, 1, &wf);
    printf("FT2 2x1: total=%u B (%u kB) waterfall=%u B\n", f2, f2/1024, wf);
    printf("--- FT4 referencia ---\n");
    uint32_t f4 = mem(FTX_FT4, 2, 1, &wf);
    printf("FT4 2x1: total=%u B (%u kB) waterfall=%u B\n", f4, f4/1024, wf);
    return 0;
}
