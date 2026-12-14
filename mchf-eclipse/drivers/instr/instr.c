/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
 **  EA2OY fork of UHSDR - P11 runtime instrumentation (heap/stack/CPU load)         **
 **  Licence:        GNU GPLv3                                                       **
 ************************************************************************************/
#include "instr.h"
#include <malloc.h>
#include <unistd.h>

#define INSTR_HEAP_GUARD   512u    /* bytes kept unpainted above the heap top at init */
#define INSTR_SP_GUARD     256u    /* bytes kept unpainted below the init-time SP */
#define INSTR_SCAN_BUDGET  64u     /* words examined per main loop tick */

#define INSTR_DWT_CTRL     ((volatile uint32_t*)0xE0001000u)
#define INSTR_DWT_CYCCNT   ((volatile uint32_t*)0xE0001004u)
#define INSTR_DEMCR        ((volatile uint32_t*)0xE000EDFCu)

extern uint32_t SystemCoreClock;
extern char _estack;        /* top of stack (linker) */
extern char __StackLimit;   /* lower bound of reserved stack (linker; == top while .co_stack is empty) */

static InstrCpu_t   cpu;
static InstrMark_t  marks[INSTR_MARKS];
static InstrScan_t  scan;
static uint32_t     scan_ready;

static inline uint32_t now_cyc(void)
{
    return *INSTR_DWT_CYCCNT;
}

static inline uintptr_t scan_base_addr(void)
{
    return (uintptr_t)scan.base;
}

void Instr_Init(void)
{
    *INSTR_DEMCR |= 0x01000000u;     /* TRCENA */
    *INSTR_DWT_CTRL |= 1u;           /* CYCCNTENA */

    uintptr_t brk = (uintptr_t)sbrk(0);
    uintptr_t lo = (brk + INSTR_HEAP_GUARD + 7u) & ~(uintptr_t)7u;
    uintptr_t sp;
    __asm volatile ("mov %0, sp" : "=r" (sp));
    uintptr_t hi = (sp - INSTR_SP_GUARD) & ~(uintptr_t)7u;

    if (hi > lo)
    {
        uint32_t words = (uint32_t)((hi - lo) / 4u);
        InstrScan_Paint((volatile uint32_t*)lo, words);
        InstrScan_Init(&scan, (const volatile uint32_t*)lo, words);
        scan_ready = 1;
    }
}

void Instr_Start(void)
{
    Instr_Core_Start(&cpu, SystemCoreClock, now_cyc());
}

void Instr_IsrEnter(void)   { Instr_Core_IsrEnter(&cpu, now_cyc()); }
void Instr_IsrExit(void)    { Instr_Core_IsrExit(&cpu, now_cyc()); }
void Instr_PendSvEnter(void){ Instr_Core_PsvEnter(&cpu, now_cyc()); }
void Instr_PendSvExit(void) { Instr_Core_PsvExit(&cpu, now_cyc()); }

static void scan_update(void)
{
    if (!scan_ready) { return; }
    uintptr_t brk = (uintptr_t)sbrk(0);
    uintptr_t first_addr = (brk + INSTR_HEAP_GUARD + 3u) & ~(uintptr_t)3u;
    uint32_t first = (first_addr > scan_base_addr()) ? (uint32_t)((first_addr - scan_base_addr()) / 4u) : 0u;
    if (first > scan.words) { first = scan.words; }
    InstrScan_Step(&scan, first, INSTR_SCAN_BUDGET);
    uintptr_t low = scan_base_addr() + (uintptr_t)scan.hwm * 4u;
    Instr_Core_NoteGap(&cpu, (low > brk) ? (uint32_t)(low - brk) : 0u);
}

void Instr_MainLoopTick(void)
{
    Instr_Core_LoopTick(&cpu, now_cyc());
    scan_update();
}

void Instr_MarkName(int id, const char* name)
{
    if (id >= 0 && id < INSTR_MARKS) { marks[id].name = name; }
}
void Instr_MarkBegin(int id) { Instr_Core_MarkBegin(marks, id, now_cyc()); }
void Instr_MarkEnd(int id)   { Instr_Core_MarkEnd(marks, id, now_cyc()); }

static uintptr_t lowest_stack_addr(void)
{
    if (!scan_ready) { return (uintptr_t)&_estack; }
    return scan_base_addr() + (uintptr_t)scan.hwm * 4u;
}

uint32_t Instr_HeapUsed(void)
{
    struct mallinfo mi = mallinfo();
    return (uint32_t)mi.uordblks;
}

uint32_t Instr_HeapFree(void)
{
    struct mallinfo mi = mallinfo();
    uintptr_t brk = (uintptr_t)sbrk(0);
    uintptr_t lim = lowest_stack_addr();
    if ((uintptr_t)&__StackLimit < lim) { lim = (uintptr_t)&__StackLimit; }
    uint32_t untouched = (lim > brk) ? (uint32_t)(lim - brk) : 0u;
    return (uint32_t)mi.fordblks + untouched;
}

uint32_t Instr_StackMaxUsed(void)
{
    return (uint32_t)((uintptr_t)&_estack - lowest_stack_addr());
}

uint32_t Instr_StackHeapGapMin(void)
{
    scan_update();
    return cpu.gap_valid ? cpu.gap_min : 0u;
}

int Instr_LineCount(void)
{
    return INSTR_LINE_COUNT;
}

int Instr_FormatLine(int idx, char* out, int max)
{
    InstrMem_t mem;
    mem.heap_used = Instr_HeapUsed();
    mem.heap_free = Instr_HeapFree();
    mem.stack_max = Instr_StackMaxUsed();
    mem.gap_min = Instr_StackHeapGapMin();
    return Instr_Core_FormatLine(&cpu, marks, &mem, idx, out, max);
}

/* FENIX debug: last published CPU window (per mille of the window; loop_max in us) */
void Instr_GetLoad(uint32_t* isr_pm, uint32_t* psv_pm, uint32_t* loops_s, uint32_t* loop_max_us, uint32_t* loop_peak_us)
{
    const uint32_t mhz = (cpu.cps >= 1000000u) ? cpu.cps / 1000000u : 1u;
    if (isr_pm)       { *isr_pm = cpu.isr_pm; }
    if (psv_pm)       { *psv_pm = cpu.psv_pm; }
    if (loops_s)      { *loops_s = cpu.loops_s; }
    if (loop_max_us)  { *loop_max_us = cpu.loop_max_cyc / mhz; }
    if (loop_peak_us) { *loop_peak_us = cpu.loop_peak_cyc / mhz; }
}
