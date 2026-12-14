#!/usr/bin/env python3
"""Evaluate EA2OY Ftx_* decoder against WSJT-X reference .txt files in third_party/ft8_lib/test/wav."""
import glob
import os
import re
import subprocess
import sys

MSG_RE = re.compile(r"^.*~\s+(.*?)(?:\s{2,}.*)?$")


def normalize_msg(s):
    # Collapse spaces and normalize <CALL> vs <...> only if needed; track both exact and <...> normalized
    return " ".join(s.strip().split())


def parse_txt(path):
    msgs = []
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if not line.strip():
                continue
            m = MSG_RE.match(line)
            if m:
                msgs.append(normalize_msg(m.group(1)))
    return set(msgs)


def mask_hashes(s):
    return re.sub(r"<[^>]+>", "<...>", s)


def run_group(exe, wavs, keep_hash=False, osr=None):
    total_ref = 0
    total_dec = 0
    total_match = 0
    total_extra = 0

    if keep_hash:
        # Run all wavs in a single wav_decode invocation? Separate by slot_utc_s printed as first col!
        # Easier: run each group one by one or parse by slot index.
        cmd = [exe, "-keep"]
        if osr:
            cmd += ["-osr", str(osr[0]), str(osr[1])]
        cmd += wavs
        res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
        by_slot = {}
        for line in res.stdout.splitlines():
            if not line.strip():
                continue
            parts = line.split(None, 1)
            slot_idx = int(parts[0]) // 15
            m = MSG_RE.match(line)
            if m:
                by_slot.setdefault(slot_idx, set()).add(normalize_msg(m.group(1)))

        for idx, wav in enumerate(wavs):
            txt = os.path.splitext(wav)[0] + ".txt"
            ref = parse_txt(txt)
            got = by_slot.get(idx, set())
            ref_m = {mask_hashes(x) for x in ref}
            got_m = {mask_hashes(x) for x in got}
            matched = len(ref_m & got_m)
            extra = len(got_m - ref_m)
            total_ref += len(ref_m)
            total_dec += len(got_m)
            total_match += matched
            total_extra += extra
            print(f"  {os.path.basename(wav):24s}  {matched:2d}/{len(ref_m):2d}  (decoded={len(got_m):2d}, extra={extra})")
    else:
        for wav in wavs:
            txt = os.path.splitext(wav)[0] + ".txt"
            ref = parse_txt(txt)
            cmd = [exe]
            if osr:
                cmd += ["-osr", str(osr[0]), str(osr[1])]
            cmd.append(wav)
            res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, check=True)
            got = set()
            for line in res.stdout.splitlines():
                m = MSG_RE.match(line)
                if m:
                    got.add(normalize_msg(m.group(1)))
            ref_m = {mask_hashes(x) for x in ref}
            got_m = {mask_hashes(x) for x in got}
            matched = len(ref_m & got_m)
            extra = len(got_m - ref_m)
            total_ref += len(ref_m)
            total_dec += len(got_m)
            total_match += matched
            total_extra += extra
            print(f"  {os.path.basename(wav):24s}  {matched:2d}/{len(ref_m):2d}  (decoded={len(got_m):2d}, extra={extra})")

    recall = 100.0 * total_match / total_ref if total_ref else 0.0
    print(f"  SUBTOTAL: {total_match}/{total_ref} ({recall:.1f}% recall), decoded={total_dec}, extra={total_extra}\n")
    return total_match, total_ref, total_dec, total_extra


def main():
    exe = sys.argv[1]
    wav_root = sys.argv[2]

    set_191111 = sorted(w for w in glob.glob(os.path.join(wav_root, "191111_*.wav")) if os.path.exists(os.path.splitext(w)[0] + ".txt"))
    set_websdr = sorted(w for w in glob.glob(os.path.join(wav_root, "websdr_test*.wav")) if os.path.exists(os.path.splitext(w)[0] + ".txt"))
    set_busy = sorted(w for w in glob.glob(os.path.join(wav_root, "20m_busy", "*.wav")) if os.path.exists(os.path.splitext(w)[0] + ".txt"))

    print(f"--- Group A: 191111_* ({len(set_191111)} files, OSR 1x1, keep_hash) ---")
    a = run_group(exe, set_191111, keep_hash=True)

    print(f"--- Group B: websdr_test1..13 ({len(set_websdr)} files, OSR 1x1) ---")
    b = run_group(exe, set_websdr, keep_hash=False)

    print(f"--- Group C: 20m_busy ({len(set_busy)} files, OSR 1x1, keep_hash) ---")
    c = run_group(exe, set_busy, keep_hash=True)

    # Also check websdr_test14..20 (without .txt) just to see if any decode as FT8 or FT4
    extra_wavs = sorted(glob.glob(os.path.join(wav_root, "websdr_test1[4-9]*.wav")) + glob.glob(os.path.join(wav_root, "websdr_test20.wav")))
    if extra_wavs:
        print(f"--- Extra WAVs without .txt ({len(extra_wavs)} files, checking FT8 decode) ---")
        for w in extra_wavs:
            res = subprocess.run([exe, w], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            lines = [l for l in res.stdout.splitlines() if l.strip()]
            print(f"  {os.path.basename(w):24s}  decoded={len(lines)}")
        print()

    tot_m = a[0] + b[0] + c[0]
    tot_r = a[1] + b[1] + c[1]
    tot_d = a[2] + b[2] + c[2]
    tot_e = a[3] + b[3] + c[3]
    print(f"=== OVERALL OSR 1x1 ({len(set_191111)+len(set_websdr)+len(set_busy)} WAVs): {tot_m}/{tot_r} ({100.0*tot_m/tot_r:.1f}% recall), total_decoded={tot_d}, extra={tot_e} ===")

    if tot_m == 0:
        sys.exit(1)


if __name__ == "__main__":
    main()
