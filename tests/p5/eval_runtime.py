# -*- coding: utf-8 -*-
"""Mide el tiempo de ejecución del decodificador (µs reales vía -v) por OSR.
Uso: python eval_runtime.py <wav_decode.exe> <corpus> "[("(1,1),"(2,2)]"
Métrica firmware-relevante: max_step_us (peor ráfaga CPU por Ftx_Step) y µs totales por slot."""
import glob, os, re, subprocess, sys

exe, wav_root = sys.argv[1], sys.argv[2]
osrs = eval(sys.argv[3]) if len(sys.argv) > 3 else [(1, 1), (2, 2)]
wavs = (sorted(glob.glob(os.path.join(wav_root, "191111_*.wav")))
        + sorted(glob.glob(os.path.join(wav_root, "websdr_test*.wav")))
        + sorted(glob.glob(os.path.join(wav_root, "20m_busy", "*.wav"))))
RE = re.compile(r"max_step=(\d+) us cap=(\d+) srch=(\d+) dec_us=(\d+)")

print(f"corpus: {len(wavs)} WAVs")
for osr in osrs:
    worst = 0; cap = srch = dec = 0; n = 0; per_slot = []
    for w in wavs:
        r = subprocess.run([exe, "-osr", str(osr[0]), str(osr[1]), "-v", w],
                           capture_output=True, text=True)
        m = RE.search(r.stderr)
        if m:
            ms, c, s, d = (int(m.group(i)) for i in (1, 2, 3, 4))
            worst = max(worst, ms); cap += c; srch += s; dec += d
            per_slot.append(c + s + d); n += 1
    if n:
        avg_slot = sum(per_slot) / n
        print(f"OSR {osr[0]}x{osr[1]}: n={n}  peor_step={worst} us  "
              f"media/slot={avg_slot/1000:.1f} ms  "
              f"total cap={cap/1e6:.2f}s srch={srch/1e6:.2f}s dec={dec/1e6:.2f}s")
    else:
        print(f"OSR {osr[0]}x{osr[1]}: sin datos")
