/* EA2OY fork - SSTV mode timing tables. GPLv3.
 *
 * Timings (ms) are per the published SSTV mode specifications (J. Barber / SSTV
 * handbook mode descriptions); "per published spec" in the table below.  Totals were
 * cross-checked: periods * period_ms = nominal transmission time.
 *
 *  mode        VIS  sync   period    scan(ms)   px     periods  total
 *  Robot 36     8    9     150       Y 88 /C 44  320    240      36.0 s   (per published spec)
 *  Robot 72    12    9     300       Y138/C 69   320    240      72.0 s   (per published spec)
 *  Martin M1   44  4.862   446.446   146.432     320    256     114.3 s   (per published spec)
 *  Martin M2   40  4.862   226.798    73.216     320    256      58.1 s   (per published spec)
 *  Scottie S1  60    9     428.22    138.24      320    256     109.6 s   (per published spec)
 *  Scottie S2  56    9     277.692    88.064     320    256      71.1 s   (per published spec)
 *  PD 90       99   20     703.04    170.24      320    128 (x2) 90.0 s   (per published spec)
 *  PD 120      95   20     508.48    121.6       640    248 (x2) 126.1 s  (per published spec)
 *
 * Line layouts (anchor = start of the 1200 Hz sync pulse):
 *  Robot36 : sync 9, porch 3 (1500), Y 88, sep 4.5 (1500 even line / 2300 odd line),
 *            porch 1.5 (1900), chroma 44 (R-Y on even lines, B-Y on odd lines).
 *  Robot72 : sync 9, porch 3, Y 138, sep 4.5 (1500), porch 1.5 (1900), R-Y 69,
 *            sep 4.5 (2300), porch 1.5 (1900), B-Y 69.
 *  Martin  : sync 4.862, porch 0.572 (1500), G, 0.572, B, 0.572, R, 0.572.
 *  Scottie : sep 1.5 (1500), G, sep 1.5, B, SYNC 9 (mid line), porch 1.5, R.
 *            Interpretation used here: the very first line is preceded by one extra
 *            9 ms start sync right after the VIS.
 *  PD      : sync 20, porch 2.08 (1500), Y(odd line), R-Y, B-Y, Y(even line); chroma
 *            is shared by the two lines.
 * Colour: Robot and PD carry studio-range BT.601 Y/Cr/Cb (16..235 / 16..240), levels
 * map 1500 Hz = 0 .. 2300 Hz = 255.  Martin and Scottie carry G, B, R directly. */
#include "sstv_modes.h"
#include "sstv.h"

#define SC(o, l, p, c) { (o), (l), (p), (c) }

const Sstv_ModeDef_t Sstv_Modes[] = {
    /* Robot 36 */
    { "Robot 36", 8, SK_ROBOT36, 320, 240, 240, 1, 9.0f, 150.0f, 150.0f, 0.0f, 2,
      { SC(12.0f, 88.0f, 320, 0), SC(106.0f, 44.0f, 160, 1) } },
    /* Robot 72 */
    { "Robot 72", 12, SK_ROBOT72, 320, 240, 240, 1, 9.0f, 300.0f, 300.0f, 0.0f, 3,
      { SC(12.0f, 138.0f, 320, 0), SC(156.0f, 69.0f, 160, 1), SC(231.0f, 69.0f, 160, 2) } },
    /* Martin M1: channel 0 = G, 1 = B, 2 = R */
    { "Martin M1", 44, SK_RGB, 320, 256, 256, 1, 4.862f, 446.446f, 445.874f, 0.0f, 3,
      { SC(5.434f, 146.432f, 320, 0), SC(152.438f, 146.432f, 320, 1),
        SC(299.442f, 146.432f, 320, 2) } },
    /* Martin M2 */
    { "Martin M2", 40, SK_RGB, 320, 256, 256, 1, 4.862f, 226.798f, 226.226f, 0.0f, 3,
      { SC(5.434f, 73.216f, 320, 0), SC(79.222f, 73.216f, 320, 1),
        SC(153.010f, 73.216f, 320, 2) } },
    /* Scottie S1: G and B precede the sync pulse of the same line */
    { "Scottie S1", 60, SK_RGB, 320, 256, 256, 1, 9.0f, 428.22f, 148.74f, 288.48f, 3,
      { SC(-277.98f, 138.24f, 320, 0), SC(-138.24f, 138.24f, 320, 1),
        SC(10.5f, 138.24f, 320, 2) } },
    /* Scottie S2 */
    { "Scottie S2", 56, SK_RGB, 320, 256, 256, 1, 9.0f, 277.692f, 98.564f, 188.128f, 3,
      { SC(-177.628f, 88.064f, 320, 0), SC(-88.064f, 88.064f, 320, 1),
        SC(10.5f, 88.064f, 320, 2) } },
    /* PD 90 */
    { "PD 90", 99, SK_PD, 320, 256, 128, 2, 20.0f, 703.04f, 703.04f, 0.0f, 4,
      { SC(22.08f, 170.24f, 320, 0), SC(192.32f, 170.24f, 320, 1),
        SC(362.56f, 170.24f, 320, 2), SC(532.80f, 170.24f, 320, 3) } },
    /* PD 120 (640 px per line natively, scaled to 320 by integrating 2 px per output px) */
    { "PD 120", 95, SK_PD, 640, 496, 248, 2, 20.0f, 508.48f, 508.48f, 0.0f, 4,
      { SC(22.08f, 121.6f, 320, 0), SC(143.68f, 121.6f, 320, 1),
        SC(265.28f, 121.6f, 320, 2), SC(386.88f, 121.6f, 320, 3) } },
    /* the other PD modes, also at 320 pixels per line */
    { "PD 50", 93, SK_PD, 320, 256, 128, 2, 20.0f, 388.16f, 388.16f, 0.0f, 4,
      { SC(22.080f, 91.52f, 320, 0), SC(113.600f, 91.52f, 320, 1), SC(205.120f, 91.52f, 320, 2), SC(296.640f, 91.52f, 320, 3) } },
    { "PD 160", 98, SK_PD, 512, 400, 200, 2, 20.0f, 804.416f, 804.416f, 0.0f, 4,
      { SC(22.080f, 195.584f, 320, 0), SC(217.664f, 195.584f, 320, 1), SC(413.248f, 195.584f, 320, 2), SC(608.832f, 195.584f, 320, 3) } },
    { "PD 180", 96, SK_PD, 640, 496, 248, 2, 20.0f, 754.24f, 754.24f, 0.0f, 4,
      { SC(22.080f, 183.04f, 320, 0), SC(205.120f, 183.04f, 320, 1), SC(388.160f, 183.04f, 320, 2), SC(571.200f, 183.04f, 320, 3) } },
    { "PD 240", 97, SK_PD, 640, 496, 248, 2, 20.0f, 1000.0f, 1000.0f, 0.0f, 4,
      { SC(22.080f, 244.48f, 320, 0), SC(266.560f, 244.48f, 320, 1), SC(511.040f, 244.48f, 320, 2), SC(755.520f, 244.48f, 320, 3) } },
    { "PD 290", 94, SK_PD, 800, 616, 308, 2, 20.0f, 937.28f, 937.28f, 0.0f, 4,
      { SC(22.080f, 228.8f, 320, 0), SC(250.880f, 228.8f, 320, 1), SC(479.680f, 228.8f, 320, 2), SC(708.480f, 228.8f, 320, 3) } },
    /* Scottie DX: like S1, much slower */
    { "Scottie DX", 76, SK_RGB, 320, 256, 256, 1, 9.0f, 1050.3f, 356.1f, 703.2f, 3,
      { SC(-692.7f, 345.6f, 320, 0), SC(-345.6f, 345.6f, 320, 1), SC(10.5f, 345.6f, 320, 2) } },
    /* Wraase SC2-180: R, G, B */
    { "SC2-180", 55, SK_RGB, 320, 256, 256, 1, 5.5225f, 711.0225f, 711.0225f, 0.0f, 3,
      { SC(6.0225f, 235.0f, 320, 2), SC(241.0225f, 235.0f, 320, 0), SC(476.0225f, 235.0f, 320, 1) } },
};

int Sstv_ModeFromVis(uint8_t vis)
{
    int i;
    for (i = 0; i < (int)SSTV_MODE_COUNT; i++) {
        if (Sstv_Modes[i].vis == vis) { return i; }
    }
    return -1;
}
