/* EA2OY fork - FENIX boot splash (brand mark, short animation, boot progress, problem panel). GPLv3.
 * Drawn only through Gfx_* (Fill/Text/Blit): no new LCD driver code, no malloc, no float. */
#ifndef SPLASH_H
#define SPLASH_H
#include <stdint.h>
#include <stdbool.h>

/* All pointers are used only during the call that receives them (strings are copied or drawn at once),
 * except the four hooks, which must stay valid until Splash_End(). Every field may be NULL/0. */
typedef struct SplashInfo {
    const char* uhsdr_version;   /* UiMenu_GetSystemInfo(&clr, INFO_FW_VERSION), e.g. "2.12.4" */
    const char* fw_version;      /* EA2OY firmware tag, e.g. "Beta 2" (NULL: omitted) */
    const char* hw_line;         /* e.g. "mcHF v0.6 | Si570 | 24LC1025" */
    uint16_t    anim_ms;         /* boot animation length (0 = no animation, max 1500); typical 1200 */
    void     (*backlight_on)(void);       /* called once the background is drawn, before the animation */
    uint32_t (*now_ms)(void);             /* optional ms clock (HAL_GetTick): animation is then time based */
    void     (*delay_ms)(uint32_t ms);    /* optional, used by Splash_End() hold (HAL_Delay) */
    bool     (*skip)(void);               /* optional: return true to skip animation / hold (touch, key) */
} SplashInfo;

/* Background + animation + static info block + empty progress bar. Call once, first. */
void Splash_Begin(const SplashInfo* info);
/* Replace the skip hook (e.g. once the touch screen is initialised, after Splash_Begin). */
void Splash_SetSkip(bool (*skip)(void));

/* Problem report (native UiDriver_StartupScreen_LogIfProblem text); amber/red panel under the info block.
 * '\n' in text is shown as a space. The panel shows the two latest entries, numbered. */
void Splash_LogProblem(const char* text);
/* Non-problem notice (e.g. "Firmware change detected - please review settings"); cyan panel line,
 * does not count as a problem. */
void Splash_Notice(const char* text);
/* true once Splash_LogProblem() has been called (native: startUpError). */
bool Splash_HasProblems(void);
/* Boot progress 0..100 and optional stage name (NULL keeps the previous stage text). Cheap: draws only the delta. */
void Splash_SetProgress(int pct, const char* stage);
/* Completes the bar, shows the final status ("Starting up" / "Check warnings") and holds the splash
 * for hold_ms (needs the delay_ms hook; ends early if the skip hook returns true). hold_ms = 0: just finish. */
void Splash_End(uint32_t hold_ms);

/* Rendering of one animation frame, t = 0..256 (256 = final state). Used by Splash_Begin and by the PC
 * simulator to produce review images; Splash_Begin() must have been called (hooks may be NULL). */
void Splash_RenderFrame(int t);
/* 24x24 brand icon on a flat background colour (status bar / about screens). */
void Splash_DrawIcon24(int x, int y, uint16_t bg);

#endif
