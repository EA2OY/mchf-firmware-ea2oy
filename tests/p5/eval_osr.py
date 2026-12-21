# -*- coding: utf-8 -*-
"""Compara OSR 1x1 vs 2x2 (y variantes) del decodificador EA2OY vs referencias WSJT-X (.txt)."""
import glob, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import eval_wavs as ev

exe = sys.argv[1]
wav_root = sys.argv[2]
osrs = eval(sys.argv[3]) if len(sys.argv) > 3 else [(1, 1), (2, 2)]

s191 = sorted(w for w in glob.glob(os.path.join(wav_root, "191111_*.wav"))
              if os.path.exists(os.path.splitext(w)[0] + ".txt"))
sweb = sorted(w for w in glob.glob(os.path.join(wav_root, "websdr_test*.wav"))
              if os.path.exists(os.path.splitext(w)[0] + ".txt"))
sbusy = sorted(w for w in glob.glob(os.path.join(wav_root, "20m_busy", "*.wav"))
               if os.path.exists(os.path.splitext(w)[0] + ".txt"))
print(f"corpus: 191111={len(s191)} websdr={len(sweb)} busy={len(sbusy)}")

grand = {}
for osr in osrs:
    print(f"\n===== OSR {osr[0]}x{osr[1]} =====")
    a = ev.run_group(exe, s191, keep_hash=True, osr=osr)
    b = ev.run_group(exe, sweb, keep_hash=False, osr=osr)
    c = ev.run_group(exe, sbusy, keep_hash=True, osr=osr)
    m = a[0] + b[0] + c[0]; r = a[1] + b[1] + c[1]
    d = a[2] + b[2] + c[2]; e = a[3] + b[3] + c[3]
    grand[osr] = (m, r, d, e)
    print(f"TOTAL OSR {osr[0]}x{osr[1]}: {m}/{r} ({100.0*m/r:.1f}%), decoded={d}, extra={e}")

print("\n===== RESUMEN =====")
for osr, (m, r, d, e) in grand.items():
    print(f"OSR {osr[0]}x{osr[1]}: recall {m}/{r} ({100.0*m/r:.1f}%), decoded={d}, extra={e}")
