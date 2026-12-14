/*  -*-  mode: c; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; coding: utf-8  -*-  */
/************************************************************************************
 **  EA2OY fork of UHSDR - P11 runtime instrumentation, hardware independent core    **
 **  Licence:        GNU GPLv3                                                       **
 ************************************************************************************/
#include "instr_core.h"

/* ------------------------------ stack scan ------------------------------ */

void InstrScan_Paint(volatile uint32_t* base, uint32_t words)
{
    for (uint32_t i = 0; i < words; i++)
    {
        base[i] = INSTR_STACK_PATTERN;
    }
}

void InstrScan_Init(InstrScan_t* s, const volatile uint32_t* base, uint32_t words)
{
    s->base = base;
    s->words = words;
    s->hwm = words;
    s->cursor = 0;
}

int InstrScan_Step(InstrScan_t* s, uint32_t first, uint32_t budget)
{
    if (s->cursor < first)
    {
        s->cursor = first;
    }
    while (budget > 0 && s->cursor < s->hwm)
    {
        if (s->base[s->cursor] != INSTR_STACK_PATTERN)
        {
            s->hwm = s->cursor;
            s->cursor = first;
            return 1;
        }
        s->cursor++;
        budget--;
    }
    if (s->cursor >= s->hwm)
    {
        s->cursor = first;   /* start the next verification pass */
    }
    return 0;
}

/* ------------------------------ CPU accounting ------------------------------ */

void Instr_Core_Start(InstrCpu_t* c, uint32_t cps, uint32_t now)
{
    c->cps = cps ? cps : 1u;
    c->win_start = now;
    c->last_tick = now;
    c->isr_snap = c->isr_total;
    c->psv_snap = c->psv_total;
    c->loops = 0;
    c->loop_max = 0;
    c->running = 1;
}

void Instr_Core_IsrEnter(InstrCpu_t* c, uint32_t now)
{
    c->isr_enter = now;
}

void Instr_Core_IsrExit(InstrCpu_t* c, uint32_t now)
{
    if (c->running)
    {
        c->isr_total += now - c->isr_enter;
    }
}

void Instr_Core_PsvEnter(InstrCpu_t* c, uint32_t now)
{
    c->psv_enter = now;
    c->psv_isr0 = c->isr_total;
}

void Instr_Core_PsvExit(InstrCpu_t* c, uint32_t now)
{
    if (c->running)
    {
        /* audio ISR preempts PendSV: remove its share so PSV shows own load */
        uint32_t d = (now - c->psv_enter) - (c->isr_total - c->psv_isr0);
        if (d > 0x80000000u) { d = 0; }
        c->psv_total += d;
    }
}

int Instr_Core_LoopTick(InstrCpu_t* c, uint32_t now)
{
    if (!c->running)
    {
        return 0;
    }
    uint32_t dt = now - c->last_tick;
    c->last_tick = now;
    c->loops++;
    if (dt > c->loop_max) { c->loop_max = dt; }
    if (dt > c->loop_peak_cyc) { c->loop_peak_cyc = dt; }

    uint32_t el = now - c->win_start;
    if (el < c->cps)
    {
        return 0;
    }
    c->isr_pm = (uint32_t)(((uint64_t)(c->isr_total - c->isr_snap) * 1000u) / el);
    c->psv_pm = (uint32_t)(((uint64_t)(c->psv_total - c->psv_snap) * 1000u) / el);
    c->loops_s = (uint32_t)(((uint64_t)c->loops * c->cps) / el);
    c->loop_max_cyc = c->loop_max;
    c->windows++;
    c->win_start = now;
    c->isr_snap = c->isr_total;
    c->psv_snap = c->psv_total;
    c->loops = 0;
    c->loop_max = 0;
    return 1;
}

void Instr_Core_NoteGap(InstrCpu_t* c, uint32_t gap)
{
    if (!c->gap_valid || gap < c->gap_min)
    {
        c->gap_min = gap;
        c->gap_valid = 1;
    }
}

/* ------------------------------ custom sections ------------------------------ */

void Instr_Core_MarkBegin(InstrMark_t* m, int id, uint32_t now)
{
    if (id >= 0 && id < INSTR_MARKS)
    {
        m[id].start = now;
    }
}

void Instr_Core_MarkEnd(InstrMark_t* m, int id, uint32_t now)
{
    if (id >= 0 && id < INSTR_MARKS)
    {
        uint32_t d = now - m[id].start;
        m[id].cnt++;
        m[id].sum += d;
        if (d > m[id].max) { m[id].max = d; }
    }
}

/* ------------------------------ formatting ------------------------------ */

typedef struct { char* p; int left; } Out_t;   /* left = remaining chars excluding terminator */

static void out_c(Out_t* o, char ch)
{
    if (o->left > 0)
    {
        *o->p++ = ch;
        o->left--;
    }
}

static void out_s(Out_t* o, const char* s)
{
    while (s && *s) { out_c(o, *s++); }
}

static void out_u(Out_t* o, uint32_t v)
{
    char tmp[10];
    int n = 0;
    do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v);
    while (n) { out_c(o, tmp[--n]); }
}

static uint32_t cyc_to_us(const InstrCpu_t* c, uint64_t cyc)
{
    uint32_t mhz = c->cps / 1000000u;
    if (mhz == 0) { mhz = 1; }
    return (uint32_t)(cyc / mhz);
}

int Instr_Core_FormatLine(const InstrCpu_t* c, const InstrMark_t* marks, const InstrMem_t* mem,
                          int idx, char* out, int max)
{
    if (max <= 0) { return 0; }
    Out_t o = { out, max - 1 };
    switch (idx)
    {
    case 0: out_s(&o, "Heap free "); out_u(&o, mem->heap_free); break;
    case 1: out_s(&o, "Heap used "); out_u(&o, mem->heap_used); break;
    case 2: out_s(&o, "Stack max "); out_u(&o, mem->stack_max); break;
    case 3: out_s(&o, "Gap min ");   out_u(&o, mem->gap_min); break;
    case 4:
        out_s(&o, "ISR "); out_u(&o, (c->isr_pm + 5u) / 10u);
        out_s(&o, "% PSV "); out_u(&o, (c->psv_pm + 5u) / 10u); out_c(&o, '%');
        break;
    case 5:
        out_s(&o, "Loop "); out_u(&o, c->loops_s);
        out_s(&o, "/s max "); out_u(&o, cyc_to_us(c, c->loop_max_cyc)); out_s(&o, "us");
        break;
    case 6:
        out_s(&o, "Loop peak "); out_u(&o, cyc_to_us(c, c->loop_peak_cyc)); out_s(&o, "us");
        break;
    default:
        if (idx >= 7 && idx < 7 + INSTR_MARKS)
        {
            const InstrMark_t* m = &marks[idx - 7];
            if (m->cnt > 0)
            {
                out_s(&o, m->name ? m->name : "Mark");
                out_s(&o, " avg "); out_u(&o, cyc_to_us(c, m->sum / m->cnt)); out_s(&o, "us");
                out_s(&o, " max "); out_u(&o, cyc_to_us(c, m->max)); out_s(&o, "us");
            }
        }
        break;
    }
    *o.p = 0;
    return (int)(o.p - out);
}
