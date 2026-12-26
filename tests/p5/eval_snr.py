#!/usr/bin/env python3
"""Signal reports against synthetic signals of known SNR (dB in 2500 Hz).
Needs out/loopback_ft2.exe (real TX generator) and out/wav_decode.exe. Exit 1 if out of limits."""
import itertools, os, re, subprocess, sys, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
OPTS = {"ft8": ["-osr", "1", "1"], "ft8 fine": ["-fine"], "ft4": ["-ft4", "-osr", "2", "1"], "ft2": ["-ft2", "-osr", "2", "1"]}   # as in the firmware
SPS = {"ft8": 1920, "ft8 fine": 1920, "ft4": 576, "ft2": 288}
LEVELS = {"ft8": (-15, -10, -5, 0, 10, 20), "ft8 fine": (-18, -15, -10, -5, 0, 10, 20), "ft4": (-10, -5, 0, 10, 20), "ft2": (-6, 0, 10, 20)}
MSG = "CQ K1ABC FN42"


def main():
    seeds = range(2)
    with tempfile.TemporaryDirectory() as tmp:
        clean = {}
        for pr, car in itertools.product(OPTS, (1500, 1504, 1510)):
            f = os.path.join(tmp, "c.wav")
            subprocess.run([os.path.join(OUT, "loopback_ft2.exe"), "-proto", pr[:3], "-carrier", str(car),
                            "-msg", MSG, "-out", f], capture_output=True, check=True)
            with wave.open(f) as w:
                x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(float)[::4]
            clean[pr, car] = x / np.sqrt(np.mean(x[np.abs(x) > 50] ** 2))

        def one(job):
            pr, car, frac, snr, seed = job
            x = np.roll(clean[pr, car], int(frac * SPS[pr]))
            n = np.random.default_rng(seed + 100 * car).normal(0, np.sqrt(10 ** (-snr / 10) * 6000 / 2500), len(x))
            y = x + n
            f = os.path.join(tmp, "_".join(map(str, job)) + ".wav")
            with wave.open(f, "wb") as w:
                w.setparams((1, 2, 12000, 0, "NONE", ""))
                w.writeframes((y / np.abs(y).max() * 20000).astype("<i2").tobytes())
            o = subprocess.run([os.path.join(OUT, "wav_decode.exe")] + OPTS[pr] + [f], capture_output=True, text=True).stdout
            m = re.search(r"^\d+\s+(-?\d+)\s.*" + MSG.split()[1], o, re.M)
            return job, int(m[1]) if m else None

        jobs = [(p, c, fr, s, k) for p in OPTS for c in (1500, 1504, 1510) for fr in (0, .25, .5, .75)
                for s in LEVELS[p] for k in seeds]
        res = {}
        with ThreadPoolExecutor(6) as ex:
            for j, v in ex.map(one, jobs):
                res.setdefault((j[0], j[3]), []).append(v)
    bad = 0
    for (p, s), v in res.items():
        g = [q for q in v if q is not None]
        mean = np.mean(g) if g else float("nan")
        ok = bool(g) and abs(mean - s) <= 2.0
        bad += not ok
        print(f"{p:8s} real {s:+4d}  report {mean:+6.1f}  min {min(g, default=0):+3d} max {max(g, default=0):+3d}"
              f"  decoded {len(g):2d}/{len(v)}  {'ok' if ok else 'OUT OF LIMITS'}")
    print("eval_snr:", "PASSED" if not bad else f"{bad} FAILED")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
