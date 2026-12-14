/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
 **  EA2OY fork of UHSDR - P11 runtime instrumentation, hardware independent core    **
 **  Licence:        GNU GPLv3                                                       **
 ************************************************************************************/
#ifndef INSTR_CORE_H
#define INSTR_CORE_H

#include <stdint.h>
#include <stddef.h>

#define INSTR_MARKS        8
#define INSTR_STACK_PATTERN 0xA5C3A5C3u

/* ---- stack high-water scan over a painted memory region ---- */
typedef struct {
    const volatile uint32_t* base;  /* lowest painted word */
    uint32_t words;                 /* size of painted region in words */
    uint32_t hwm;                   /* index of lowest touched word; == words if none touched */
    uint32_t cursor;                /* next word to examine */
} InstrScan_t;

void     InstrScan_Init(InstrScan_t* s, const volatile uint32_t* base, uint32_t words);
/* Examine at most 'budget' words, never below index 'first' (used to skip memory
 * the heap has grown into). Returns 1 if the high-water mark moved. */
int      InstrScan_Step(InstrScan_t* s, uint32_t first, uint32_t budget);
void     InstrScan_Paint(volatile uint32_t* base, uint32_t words);

/* ---- CPU accounting (all times in core cycles, 32 bit wrap-safe) ---- */
typedef struct {
    uint32_t cps;                 /* cycles per second */
    uint32_t running;
    uint32_t win_start, last_tick;
    /* written by hooks, monotonic */
    uint32_t isr_total, psv_total;
    uint32_t isr_enter, psv_enter, psv_isr0;
    /* window bookkeeping (main context only) */
    uint32_t isr_snap, psv_snap, loops, loop_max;
    /* published results of the last full window */
    uint32_t isr_pm, psv_pm;      /* per mille of window */
    uint32_t loops_s;             /* iterations per second */
    uint32_t loop_max_cyc;        /* longest iteration in last window */
    uint32_t loop_peak_cyc;       /* longest iteration since start */
    uint32_t windows;             /* number of completed windows */
    /* memory */
    uint32_t gap_min;
    uint32_t gap_valid;
} InstrCpu_t;

typedef struct {
    uint32_t start, cnt, max;
    uint64_t sum;
    const char* name;
} InstrMark_t;

void Instr_Core_Start(InstrCpu_t* c, uint32_t cps, uint32_t now);
void Instr_Core_IsrEnter(InstrCpu_t* c, uint32_t now);
void Instr_Core_IsrExit(InstrCpu_t* c, uint32_t now);
void Instr_Core_PsvEnter(InstrCpu_t* c, uint32_t now);
void Instr_Core_PsvExit(InstrCpu_t* c, uint32_t now);
/* returns 1 when a 1 s window was closed by this tick */
int  Instr_Core_LoopTick(InstrCpu_t* c, uint32_t now);
void Instr_Core_NoteGap(InstrCpu_t* c, uint32_t gap);

void Instr_Core_MarkBegin(InstrMark_t* m, int id, uint32_t now);
void Instr_Core_MarkEnd(InstrMark_t* m, int id, uint32_t now);

/* ---- formatting ---- */
typedef struct {
    uint32_t heap_used, heap_free, stack_max, gap_min;
} InstrMem_t;

#define INSTR_LINE_COUNT (7 + INSTR_MARKS)
/* returns string length (0 if line unused / idx out of range); out always terminated */
int Instr_Core_FormatLine(const InstrCpu_t* c, const InstrMark_t* marks, const InstrMem_t* mem,
                          int idx, char* out, int max);

#endif
