/* EA2OY P15: WEFAX with both kinds of phasing pulse. Up to 2.8 a white pulse gave no picture at all. GPLv3. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "wefax.h"

static int lines;
static void on_line(void* c, uint16_t y, const uint16_t* r, uint16_t w) { (void)c; (void)y; (void)r; (void)w; lines++; }

static double gauss(void)
{
    const double u = (rand() + 1.0) / (RAND_MAX + 1.0), v = (rand() + 1.0) / (RAND_MAX + 1.0);
    return sqrt(-2 * log(u)) * cos(6.283185307 * v);
}

/* two maps one after the other: up to 2.9.1 the second never came unless REINIC. was pressed */
static int second_map(void)
{
    static double ph;
    float x[120];
    int k = 0;
    lines = 0;
    void* m = calloc(1, Wefax_WorkBytes());
    if (!m || !Wefax_Start(m, Wefax_WorkBytes(), on_line, 0, 120)) { return 1; }
    for (long n = 0; n < 12000L * 100; n++) {              /* each: 5 s start, 20 s phasing, 20 s map, 5 s stop */
        const double t = fmod(n / 12000.0, 50.0);
        const long i = n % 6000;
        double f = t < 5 ? (n % 40 < 20 ? 2300 : 1500) : t < 25 ? (i < 300 ? 1500 : 2300) : t < 45 ? 1900 + 400 * sin(i * 6.283 / 2000) : (fmod(t * 450, 1) < .5 ? 2300 : 1500);
        ph = fmod(ph + 6.283185307179586 * f / 12000, 6.283185307179586);
        x[k++] = (float)(0.5 * sin(ph));
        if (k == 120) { k = 0; Wefax_IsrRx12k(x, 120); Wefax_Step(1000000); }
    }
    Wefax_Status_t st;
    Wefax_Status(&st);
    printf("WEFAX two maps: %d of 80 lines, %u pictures\n", lines, (unsigned)st.image_id);
    Wefax_Stop();
    free(m);
    return !(lines >= 78 && lines <= 82 && st.image_id == 2u);
}

int main(void)
{
    static const double db[4] = { 100, 15, 10, 6 };
    int fails = second_map();
    for (int white = 0; white < 2; white++)
        for (int s = 0; s < 4; s++) {
            srand(3);
            lines = 0;
            void* m = calloc(1, Wefax_WorkBytes());
            if (!m || !Wefax_Start(m, Wefax_WorkBytes(), on_line, 0, 120)) { puts("FAILED: no start"); return 1; }
            const double sg = db[s] > 90 ? 0 : 0.5 / sqrt(2) * sqrt(pow(10, -db[s] / 10) * 6000 / 2500);
            double ph = 0;
            float x[120];
            int k = 0;
            for (long n = 0; n < 12000L * 70; n++) {      /* 5 s start, 40 phasing lines, 80 lines, 5 s stop */
                const double t = n / 12000.0;
                const long i = n - 60000L;
                double f;
                if (t < 5) { f = fmod(t * 300, 1) < .5 ? 2300 : 1500; }
                else if (t < 25) { f = ((i % 6000) < 300) == white ? 2300 : 1500; }
                else if (t < 65) { f = 1900 + 400 * sin((i % 6000) * 6.283 / 6000 * 3); }
                else { f = fmod(t * 450, 1) < .5 ? 2300 : 1500; }
                ph = fmod(ph + 6.283185307179586 * f / 12000, 6.283185307179586);
                x[k++] = (float)(0.5 * sin(ph) + sg * gauss());
                if (k == 120) { k = 0; Wefax_IsrRx12k(x, 120); Wefax_Step(1000000); }
            }
            printf("WEFAX %s pulse %3.0f dB: %d of 80 lines\n", white ? "white" : "black", db[s], lines);
            if (lines < 79 || lines > 81) { fails++; }
            Wefax_Stop();
            free(m);
        }
    puts(fails ? "FAILED" : "ALL PASSED");
    return fails;
}
