/* EA2OY fork - beacon detector: each beacon in noise, another beacon, other CW, a carrier, noise alone. GPLv3. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ibp.h"

#define FS 12000
static int fails;
static uint64_t rs = 1234567ull;
static double rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (double)(rs >> 11) / 9007199254740992.0; }
static double gauss(void) { return sqrt(-2.0 * log(rnd() + 1e-300)) * cos(6.283185307179586 * rnd()); }
static const char* const M[36] = { ".-","-...","-.-.","-..",".","..-.","--.","....","..",".---","-.-",".-..","--","-.","---",".--.","--.-",".-.","...","-","..-","...-",".--","-..-","-.--","--..",
    "-----",".----","..---","...--","....-",".....","-....","--...","---..","----." };
static float key[9 * FS];
static uint64_t mem[4096];

/* the turn of a beacon: 0.2 s, its call, four dashes of 1 s */
static void turn(const char* call, double wpm, double late)
{
    const int dot = (int)(FS * 1.2 / wpm);
    int at = (int)((0.2 + late) * FS);
    memset(key, 0, sizeof key);
    for (; *call; call++) {
        for (const char* m = M[*call >= 'A' ? *call - 'A' : *call - '0' + 26]; *m; m++) {
            const int n = *m == '-' ? 3 * dot : dot;
            for (int i = 0; i < n && at < 9 * FS; i++) { key[at++] = 1.0f; }
            at += dot;
        }
        at += 2 * dot;
    }
    for (int k = 0; k < 4; k++) { for (int i = 0; i < FS && at < 9 * FS; i++) { key[at++] = (float)pow(10.0, -k / 2.0); } at += FS / 7; }
}

static int look(uint32_t which, double hz, double snr, int32_t* db)
{
    const double amp = sqrt(2.0 * 2500.0 / 6000.0) * pow(10.0, snr / 20.0);
    double ph = 0;
    float x[8], like;
    int32_t ms;
    Ibp_Init(mem);
    for (int i = -2 * FS; i < (int)(7.2 * FS); i += 8) {
        for (int k = 0; k < 8; k++) {
            ph += 6.283185307179586 * hz / FS;
            x[k] = (float)(gauss() + (i + k >= 0 ? key[i + k] * amp * sin(ph) : 0.0));
        }
        Ibp_Isr(mem, x, 8, 1000.0f);
    }
    return Ibp_Look(mem, 100, which, db, &ms, &like);
}

static void need(int ok, const char* what) { if (!ok) { printf("FAIL %s\n", what); fails++; } }

int main(void)
{
    static const int dbs[4] = { 0, -8, -12, -15 };
    int32_t db;
    if (Ibp_Bytes() > sizeof mem) { printf("FAIL memory %u\n", (unsigned)Ibp_Bytes()); return 1; }
    need(Ibp_Turn(0, 0) == 0 && Ibp_Turn(10, 1) == 0 && Ibp_Turn(0, 1) == 17 && Ibp_Turn(179, 4) == 13, "timetable");
    for (int j = 0; j < 4; j++) {
        int ok = 0, err = 0;
        for (uint32_t k = 0; k < IBP_N; k++) {
            turn(Ibp_List[k].call, 22, rnd() * 1.2 - 0.2);
            if (look(k, 1000 + rnd() * 50 - 25, dbs[j], &db)) { ok++; if (abs(db - dbs[j]) > err) { err = abs(db - dbs[j]); } }
        }
        printf("%4d dB: %d/18, error up to %d dB\n", dbs[j], ok, err);
        need(j > 2 || (ok >= 17 && err <= 5), "beacons");
    }
    int f = 0;
    for (uint32_t k = 0; k < 36u; k++) { memset(key, 0, sizeof key); f += look(k % 18u, 1000, 0, &db); }
    printf("noise: %d of 36\n", f); need(f == 0, "noise");
    f = 0;
    for (uint32_t k = 0; k < 18u; k++) { turn(Ibp_List[(k + 7u) % 18u].call, 22, 0); f += look(k, 1000, 0, &db); }
    printf("another beacon: %d of 18\n", f); need(f <= 1, "another beacon");
    f = 0;
    for (uint32_t k = 0; k < 18u; k++) { turn("CQTESTDE", 18 + rnd() * 12, 0); f += look(k, 1000, 0, &db); }
    printf("other CW: %d of 18\n", f); need(f <= 1, "other CW");
    for (int i = 0; i < 9 * FS; i++) { key[i] = 1.0f; }
    need(!look(3, 1000, 5, &db), "carrier");
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails != 0;
}
