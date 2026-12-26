#!/usr/bin/env python3
"""Whole corpus with any options of wav_decode. eval_corpus.py EXE [options...]; prints one line. With -list FILE the messages go there."""
import glob, os, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from eval_wavs import MSG_RE, mask_hashes, normalize_msg, parse_txt

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.join(here, "..", "..", "..", "third_party", "ft8_lib", "test", "wav")
exe, opts, out = os.path.abspath(sys.argv[1]), sys.argv[2:], None
if "-list" in opts:
    k = opts.index("-list"); out = opts[k + 1]; del opts[k:k + 2]
tot = [0, 0, 0]
lines, ms, step = [], [], 0
for pat, keep in (("191111_*.wav", 1), ("websdr_test*.wav", 0), ("20m_busy/*.wav", 1)):
    wavs = sorted(w for w in glob.glob(os.path.join(root, pat)) if os.path.exists(w[:-4] + ".txt"))
    got = [set() for _ in wavs]
    for first in ([0] if keep else range(len(wavs))):
        batch = wavs if keep else [wavs[first]]
        r = subprocess.run([exe, "-v"] + (["-keep"] if keep else []) + opts + batch, capture_output=True, text=True, check=True)
        for l in r.stdout.splitlines():
            m = MSG_RE.match(l)
            if m:
                got[first + int(l.split()[0]) // 15].add(mask_hashes(normalize_msg(m.group(1))))
        for m in re.finditer(r"max_step=(\d+) us cap=(\d+) srch=(\d+) dec_us=(\d+)", r.stderr):
            step = max(step, int(m.group(1))); ms.append([int(x) for x in m.groups()[1:]])
    for w, g in zip(wavs, got):
        ref = {mask_hashes(x) for x in parse_txt(w[:-4] + ".txt")}
        tot[0] += len(ref & g); tot[1] += len(ref); tot[2] += len(g - ref)
        lines += [os.path.basename(w) + " " + x for x in sorted(g)]
if out:
    open(out, "w").write("\n".join(lines))
avg = [sum(x[i] for x in ms) / len(ms) / 1000 for i in range(3)]
print("%d/%d extra %d | ms per slot: capture %.1f search %.1f decode %.1f | longest step %.1f ms  %s"
      % (*tot, *avg, step / 1000, " ".join(opts)))
