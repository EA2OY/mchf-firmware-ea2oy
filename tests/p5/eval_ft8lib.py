# -*- coding: utf-8 -*-
"""Evalúa decode_ft8 (ft8_lib original, 2x2) contra las referencias WSJT-X (.txt)."""
import glob, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import eval_wavs as ev

exe, wav_root = sys.argv[1], sys.argv[2]
wavs = (sorted(glob.glob(os.path.join(wav_root, "191111_*.wav")))
        + sorted(glob.glob(os.path.join(wav_root, "websdr_test*.wav")))
        + sorted(glob.glob(os.path.join(wav_root, "20m_busy", "*.wav"))))
tm = tr = td = te = 0
for w in wavs:
    txt = os.path.splitext(w)[0] + ".txt"
    if not os.path.exists(txt):
        continue
    ref = ev.parse_txt(txt)
    res = subprocess.run([exe, w], capture_output=True, text=True)
    got = set()
    for line in res.stdout.splitlines():
        m = ev.MSG_RE.match(line)
        if m:
            got.add(ev.normalize_msg(m.group(1)))
    refm = {ev.mask_hashes(x) for x in ref}
    gotm = {ev.mask_hashes(x) for x in got}
    matched = len(refm & gotm); extra = len(gotm - refm)
    tm += matched; tr += len(refm); td += len(gotm); te += extra
    print(f"  {os.path.basename(w):24s} {matched}/{len(refm)} decoded={len(gotm)} extra={extra}")
print(f"TOTAL decode_ft8 (2x2 upstream): {tm}/{tr} ({100.0*tm/tr:.1f}%), decoded={td}, extra={te}")
