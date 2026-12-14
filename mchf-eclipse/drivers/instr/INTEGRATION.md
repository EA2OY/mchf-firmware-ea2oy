# P11 instrumentation: integration (all edits are OUTSIDE drivers/instr/)

All snippets below were applied to a scratch copy of this tree and built with `tools/build-arm.sh clean`:
BUILD_EXIT=0, WARNINGS=0, .text +1776, .data 0, .bss +148, .ccm 0 (vs. 285080/2352/31660/62000).
Without the hooks the code is garbage-collected by the linker, so the baseline stays unchanged.

IMPORTANT: do not `#include <stdbool.h>` from headers pulled in before `ui_menu_internal.h`
(it changes `bool` and triggers -Wlto-type-mismatch). `instr.h` deliberately does not.

## 1. Early init: basesw/mcHF/Src/main.c

```c
#include "instr.h"      /* with the other includes, before main() */

int main(void)
{
#ifndef BOOTLOADER_BUILD
  Instr_Init();         /* FIRST statement: paints free stack, enables DWT cycle counter */
#endif
  ...
```
Instr_Init paints from (sbrk(0) + 512 B) up to (SP - 256 B) with 0xA5C3A5C3. Interrupts that fire
later push below SP, i.e. into the painted area, which is exactly what is measured. Call it before
interrupts are enabled (first statement of main is safe: HAL_Init comes later).

## 2. Start CPU accounting: src/uhsdr_main.c

`profileTimedEventInit()` resets DWT->CYCCNT, so accounting must start after it:

```c
	profileTimedEventInit();
	Instr_Start();            /* new */
```
and add `#include "instr.h"`.

## 3. Main loop: src/uhsdr_main.c

```c
    for(;;)
    {
        UiDriver_TaskHandler_MainTasks();
        Instr_MainLoopTick();     /* new: loop timing + bounded stack scan (64 words) */
    }
```
Loop times are wall clock: they include time stolen by the audio ISR and PendSV. That is the
latency the FT8 sliced decoder has to live with.

## 4. Audio ISR: drivers/audio/codec/uhsdr_hw_i2s.c, MchfHw_Codec_HandleBlock

```c
    Instr_IsrEnter();                       /* first statement after the profiling #ifdef */
    ts.audio_int_counter++;
    ...
    AudioDriver_I2SCallback(audio, iq, audioDst, sz);
    Instr_IsrExit();                        /* directly after the callback */
```
(`#include "instr.h"`.) Independent of PROFILE_EVENTS / ProfileAudioInterrupt.

## 5. PendSV: basesw/mcHF/Src/stm32f4xx_it.c

```c
void PendSV_Handler(void)
{
#ifndef BOOTLOADER_BUILD
    Instr_PendSvEnter();
    UiDriver_TaskHandler_HighPrioTasks();
    Instr_PendSvExit();
#endif
```
The audio ISR preempts PendSV; its share is subtracted, so "PSV" is PendSV's own load.

## 6. System Info menu

drivers/ui/menu/ui_menu.h, end of `enum MENU_INFO_ITEM`:
```c
    INFO_CODEC_TWINPEAKS,
    INFO_INSTR_FIRST,                        /* 7 consecutive items */
    INFO_INSTR_LAST = INFO_INSTR_FIRST + 6,
```
drivers/ui/menu/ui_menu.c: `#include "instr.h"` after `#include "ui_menu.h"`, and in
`UiMenu_GetSystemInfo` switch (e.g. before `case INFO_RAM:`):
```c
    case INFO_INSTR_FIRST: case INFO_INSTR_FIRST + 1: case INFO_INSTR_FIRST + 2: case INFO_INSTR_FIRST + 3:
    case INFO_INSTR_FIRST + 4: case INFO_INSTR_FIRST + 5: case INFO_INSTR_LAST:
            Instr_FormatLine(info_item - INFO_INSTR_FIRST, out, sizeof(out));
            break;
```
(`out` is `static char out[48]`; longest line is ~30 chars.)

drivers/ui/menu/ui_menu_structure.c, after the INFO_HWLICENCE row of the System Info group:
```c
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST,     NULL,"Heap free", UiMenuDesc("Free malloc chunks plus untouched memory up to the deepest stack use seen") },
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST + 1, NULL,"Heap used", UiMenuDesc("Bytes currently allocated with malloc") },
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST + 2, NULL,"Stack max", UiMenuDesc("Deepest stack use seen since power on, bytes") },
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST + 3, NULL,"Heap/Stack gap min", UiMenuDesc("Smallest distance between heap top and deepest stack use seen: the real safety margin") },
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST + 4, NULL,"CPU load", UiMenuDesc("Audio interrupt and PendSV (NR etc.) load of the last second") },
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST + 5, NULL,"Main loop", UiMenuDesc("Main loop iterations per second and longest iteration in the last second") },
    { MENU_SYSINFO, MENU_INFO, INFO_INSTR_FIRST + 6, NULL,"Main loop peak", UiMenuDesc("Longest main loop iteration since power on") },
```
Custom sections (lines 7..14 of Instr_FormatLine, empty until used) can be added the same way
by extending the enum/rows; they print e.g. `FT8 step avg 4100us max 9800us`.

## 7. Custom timed sections (e.g. future FT8)

```c
Instr_MarkName(0, "FT8 step");     /* once, at init; literal string */
...
Instr_MarkBegin(0);  ft8_decode_slice();  Instr_MarkEnd(0);
```
Ids 0..7. Use one id from one context only (no ISR/main sharing).

## 8. Optional on-screen debug line: drivers/ui/ui_driver.c, STATE_LO_TEMPERATURE

Next to the existing `snprintf(str,20,"L%3u%%",...)` (only drawn when `ts.show_debug_info`):
```c
    char istr[24];
    Instr_FormatLine(4, istr, sizeof(istr));         /* "ISR 38% PSV 12%" */
    UiLcdHy28_PrintText(ts.Layout->LOAD_X, ts.Layout->LOADANDDEBUG_Y, istr, White, Black, 0);
```
Check the field width on the small layouts (the existing text is 5 characters); on 320x240 it may
need a shorter string or a different Y.

## 9. Real stack reservation (linker)

Current state (from the map of this tree): `end = __HeapLimit = 0x20008570`, `_estack = 0x2001FFF8`,
`.co_stack` has size 0, so `__StackLimit = __StackTop = 0x20020000` and
`ASSERT(__StackLimit >= __HeapLimit)` only fails if static data exceeds all of RAM. Free space
between static data and the stack top is 0x17A88 = 96904 bytes shared by heap (grows up) and stack (grows down).

Edit mchf-eclipse/linker/arm-gcc-link_f4_main.ld (and the same block in the other main/bootloader
scripts if wanted):
```
	.co_stack (NOLOAD):
	{
		. = ALIGN(8);
		*(.co_stack .co_stack.*)
		. = . + 0x4000;          /* reserve 16 KB for the main/interrupt stack */
	} > ram
```
`__StackLimit = __StackTop - SIZEOF(.co_stack)` becomes 0x2001C000 and the existing ASSERT now means
"static data + heap start + 16 KB stack fit in RAM" (build fails otherwise). The section is NOLOAD, so
flash image size is unchanged; it is placed right behind .heap, so it also shows up in the map.

Impact: no change to .text/.data/.bss. Maximum usable heap shrinks on paper from 96904 to
80520 bytes (`__StackLimit - end`). Today's real heap use is small (AGC, canary, display spectrum,
USB classes), so check "Heap used" / "Heap/Stack gap min" in System Info first; if the gap
stays above 16 KB after a long session the reservation costs nothing.

The ASSERT only checks the link-time layout. To make the heap respect the limit at run time, override
`_sbrk` (libnosys's version has no limit); this is optional and NOT compiled by default:
```c
#include <errno.h>
#include <stddef.h>
extern char end, __StackLimit;
void* _sbrk(ptrdiff_t incr)
{
    static char* brk = &end;
    char* prev = brk;
    if (brk + incr > &__StackLimit) { errno = ENOMEM; return (void*)-1; }
    brk += incr;
    return prev;
}
```
(malloc then returns NULL instead of silently growing into the stack.) Instr_HeapFree already
accounts for `__StackLimit`: free = malloc free chunks + (min(__StackLimit, deepest stack use) - heap top).

## Notes / caveats

* newlib-nano of gcc-arm-none-eabi 8-2019-q3 provides `mallinfo()` (lib_a-nano-mallinfor.o); verified linked.
  `_sbrk` comes from libnosys; `sbrk(0)` is the heap top.
* Stack measurement is a high-water mark of words differing from the pattern; a frame that leaves
  pattern-valued words untouched is still caught by the word above it. The reported value is a
  lower bound until the scan completes a pass (full pass = painted words/64 loop ticks).
* The painted region starts 512 B above the heap top at init. If the stack ever reaches that
  boundary "Gap min" reads ~512 or less: treat as overflow danger. Heap growth after init is handled
  (scan start follows the current heap top).
* CYCCNT is 32 bit (25 s at 168 MHz). The accounting needs one MainLoopTick at least every 25 s.
