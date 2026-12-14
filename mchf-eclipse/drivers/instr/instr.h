/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
 **  EA2OY fork of UHSDR - P11 runtime instrumentation (heap/stack/CPU load)         **
 **  Licence:        GNU GPLv3                                                       **
 ************************************************************************************/
#ifndef INSTR_H
#define INSTR_H

#include <stdint.h>
#include "instr_core.h"

/* Early in main(), before interrupts that matter are running: paints free stack. */
void Instr_Init(void);
/* After profileTimedEventInit() (which resets the cycle counter): starts CPU accounting. */
void Instr_Start(void);

/* Hooks (cheap, no-ops until Instr_Start) */
void Instr_IsrEnter(void);
void Instr_IsrExit(void);
void Instr_PendSvEnter(void);
void Instr_PendSvExit(void);
void Instr_MainLoopTick(void);   /* once per main loop iteration; also does bounded stack scan */

/* Custom timed sections, id 0..INSTR_MARKS-1, begin/end from one context only */
void Instr_MarkName(int id, const char* name);   /* name must be a string literal */
void Instr_MarkBegin(int id);
void Instr_MarkEnd(int id);

/* Memory */
uint32_t Instr_HeapUsed(void);       /* bytes currently allocated by malloc */
uint32_t Instr_HeapFree(void);       /* free chunks + untouched space up to the stack */
uint32_t Instr_StackMaxUsed(void);   /* bytes below _estack ever touched (>= value at init) */
uint32_t Instr_StackHeapGapMin(void);/* smallest distance heap top -> deepest stack seen */

/* Report lines for the System Info menu: idx 0..Instr_LineCount()-1.
 * Returns length; 0 for lines that currently have nothing to show. */
int Instr_LineCount(void);
int Instr_FormatLine(int idx, char* out, int max);

void Instr_GetLoad(uint32_t* isr_pm, uint32_t* psv_pm, uint32_t* loops_s, uint32_t* loop_max_us, uint32_t* loop_peak_us);
#endif
