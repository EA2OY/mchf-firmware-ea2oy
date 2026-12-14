# drivers/instr - runtime instrumentation (P11)

Heap, stack and CPU-load instrumentation for the EA2OY fork of UHSDR.

* `instr_core.[ch]` - hardware independent logic (stack-pattern scan, 1 s window accounting, marks,
  line formatting). Host-testable.
* `instr.[ch]` - Cortex-M glue: DWT cycle counter, `sbrk`/`mallinfo`, linker symbols.
* `INTEGRATION.md` - exact edits for the files outside this directory, including the linker change
  that reserves 16 KB of real stack.

API summary: `Instr_Init()` (early in main), `Instr_Start()`, hooks `Instr_IsrEnter/Exit`,
`Instr_PendSvEnter/Exit`, `Instr_MainLoopTick()`, custom sections `Instr_MarkName/Begin/End`,
queries `Instr_HeapUsed/HeapFree/StackMaxUsed/StackHeapGapMin`, and `Instr_FormatLine(idx,out,max)` for
the System Info menu (lines: Heap free, Heap used, Stack max, Gap min, ISR/PSV load, Loop rate/max,
Loop peak, then up to 8 custom sections).

Footprint: about 150 B .bss, ~1.8 KB .text including menu strings, 0 B CCM. Nothing is linked until the hooks
are added.

Host test: `tests/p11/test_instr.c`, build with
`cmd //c "$(cygpath -w tools/hostcc.bat)" -nologo -std:c11 -W3 tests/p11/test_instr.c -Fe:tests/p11/out/test_instr.exe`.
