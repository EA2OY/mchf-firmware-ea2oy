#!/usr/bin/env python3
"""FENIX (EA2OY mcHF) USB debug client.

Talks to the radio's text debug mode on the CAT USB serial port (see FENIX-DEBUG.md).

  fenix_dbg.py                      interactive console (help inside)
  fenix_dbg.py run "perf" "mem"     run commands and print the answers
  fenix_dbg.py watch cpu.isr_pm,cpu.psv_pm,ts.dsp.active 4
  fenix_dbg.py shot pantalla.png    screenshot
  fenix_dbg.py cap iq 4096 iq.wav   sample capture to WAV (iq | iq96 | audio)
  fenix_dbg.py profile 3            CPU profiler, function names from the .elf
  fenix_dbg.py crash                last fault / hang with function names
  fenix_dbg.py cfg-export cfg.txt   configuration as text (names from ui_configuration.h)
  fenix_dbg.py cfg-import cfg.txt   load values (RAM) - then 'unlock danger' + 'cfg save'
  fenix_dbg.py ee-dump 0 8192 ee.bin
  fenix_dbg.py report informe.zip   everything useful for a bug report
  fenix_dbg.py emergency ping|pc|perf|state|trace|safe|reset|dfu   (works with a hung main loop)

Options: --port COM5  --elf path/to/fw-mchf.elf  --timeout 10
Requires pyserial. Pure Python otherwise (PNG/WAV writers included).
"""
import argparse, base64, binascii, io, os, re, struct, subprocess, sys, time, zipfile, zlib

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial no instalado: pip install pyserial")

HERE = os.path.dirname(os.path.abspath(__file__))
DEF_ELF = os.path.join(HERE, "..", "mchf-eclipse", "build-f4", "fw-mchf.elf")
CFG_H = os.path.join(HERE, "..", "mchf-eclipse", "drivers", "ui", "ui_configuration.h")


def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


class Radio:
    def __init__(self, port=None, timeout=10.0):
        self.port = port or self.find_port()
        self.timeout = timeout
        self.ser = serial.Serial(self.port, 115200, timeout=0.2)
        self.ser.dtr = True
        self.events = []

    @staticmethod
    def find_port():
        cands = [p for p in serial.tools.list_ports.comports() if p.vid == 0x0483]
        if not cands:
            cands = list(serial.tools.list_ports.comports())
        if not cands:
            sys.exit("no se encuentra ningun puerto serie; usa --port")
        return cands[0].device

    def readline(self, deadline):
        buf = b""
        while time.time() < deadline:
            c = self.ser.readline()
            if c:
                buf += c
                if buf.endswith(b"\n"):
                    return buf.decode("latin-1").rstrip("\r\n")
        raise TimeoutError("sin respuesta de la radio")

    def open_session(self):
        self.ser.reset_input_buffer()
        self.ser.write(b"hello\n")
        out = self.collect(None)
        return out

    def collect(self, cmd, raw_cb=None, timeout=None):
        """send cmd (or not) and return the data lines up to OK; raise on ERR"""
        if cmd is not None:
            self.ser.write((cmd + "\n").encode())
        lines = []
        deadline = time.time() + (timeout or self.timeout)
        while True:
            ln = self.readline(deadline)
            deadline = time.time() + (timeout or self.timeout)
            if ln.startswith("!"):
                self.events.append(ln)
                continue
            if ln == "OK" or ln.startswith("OK #"):
                return lines
            if ln.startswith("ERR"):
                raise RuntimeError(ln)
            if ln.startswith("=") and raw_cb is not None and not ln.startswith("=end"):
                raw_cb(ln)
                continue
            lines.append(ln)

    def binary(self, cmd, timeout=None):
        """command that answers with '=<off> <crc> <b64>' chunks; returns (header_lines, bytes)"""
        chunks = {}

        def cb(ln):
            off, crc, b64 = ln[1:].split(" ", 2)
            data = base64.b64decode(b64)
            if crc16(data) != int(crc, 16):
                raise RuntimeError("CRC erroneo en offset %s" % off)
            chunks[int(off)] = data

        hdr = self.collect(cmd, raw_cb=cb, timeout=timeout)
        out = bytearray()
        for off in sorted(chunks):
            if off > len(out):
                out.extend(b"\0" * (off - len(out)))
            out[off:off + len(chunks[off])] = chunks[off]
        return hdr, bytes(out)

    def close(self):
        try:
            self.ser.write(b"exit\n")
            time.sleep(0.2)
        finally:
            self.ser.close()


# ---------------------------------------------------------------- helpers
def addr2line(elf, addrs):
    tool = os.path.join(HERE, "..", "..", "tools", "gcc-arm-8-2019-q3", "bin", "arm-none-eabi-addr2line")
    if not os.path.exists(tool) and not os.path.exists(tool + ".exe"):
        tool = "arm-none-eabi-addr2line"
    try:
        out = subprocess.run([tool, "-f", "-C", "-e", elf] + ["0x%08X" % a for a in addrs],
                             capture_output=True, text=True, timeout=30).stdout.splitlines()
        return {a: out[2 * i] + " (" + os.path.basename(out[2 * i + 1]) + ")" for i, a in enumerate(addrs)}
    except Exception as e:  # noqa
        return {a: "?" for a in addrs}


def write_png(path, w, h, rgb565):
    rows = []
    for y in range(h):
        row = bytearray(b"\0")
        for x in range(w):
            v = rgb565[2 * (y * w + x)] | (rgb565[2 * (y * w + x) + 1] << 8)
            row += bytes(((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31))
        rows.append(bytes(row))
    raw = zlib.compress(b"".join(rows), 9)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", binascii.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", raw) + chunk(b"IEND", b""))


def write_wav(path, rate, data_s16x2):
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data_s16x2)) + b"WAVEfmt "
                + struct.pack("<IHHIIHH", 16, 1, 2, rate, rate * 4, 4, 16) + b"data"
                + struct.pack("<I", len(data_s16x2)) + data_s16x2)


def cfg_names():
    names = {}
    try:
        for ln in open(CFG_H, encoding="latin-1"):
            m = re.match(r"\s*#define\s+(EEPROM_\w+)\s+(\d+)", ln)
            if m:
                names.setdefault(int(m.group(2)), m.group(1))
    except OSError:
        pass
    return names


def hexaddrs(text):
    return [int(x, 16) for x in re.findall(r"\b([0-9A-F]{8})\b", text) if 0x08000000 <= int(x, 16) < 0x08100000]


# ---------------------------------------------------------------- actions
def do_shell(r):
    print("Conectado a %s. 'help' = comandos de la radio, 'quit' = salir." % r.port)
    while True:
        try:
            ln = input("fenix> ").strip()
        except (EOFError, KeyboardInterrupt):
            break
        if ln in ("quit", "q"):
            break
        if not ln:
            continue
        try:
            for x in r.collect(ln, raw_cb=lambda l: print(l[:100] + ("..." if len(l) > 100 else ""))):
                print(x)
            print("OK")
        except Exception as e:
            print(e)
        for e in r.events:
            print(e)
        r.events.clear()


def do_watch(r, names, hz):
    r.collect("watch %s %s" % (names, hz))
    print("Ctrl+C para parar")
    try:
        while True:
            ln = r.readline(time.time() + 5)
            if ln.startswith("!"):
                print(ln)
    except KeyboardInterrupt:
        pass
    r.collect("watch off")


def do_shot(r, path):
    hdr, data = r.binary("lcd shot", timeout=30)
    m = re.search(r"w=(\d+) h=(\d+)", " ".join(hdr))
    w, h = (int(m.group(1)), int(m.group(2))) if m else (320, 240)
    write_png(path, w, h, data.ljust(w * h * 2, b"\0"))
    print("captura guardada en", path)


def do_cap(r, src, n, path):
    r.collect("cap start %s %d" % (src, n))
    for _ in range(100):
        st = " ".join(r.collect("cap status"))
        if "state=done" in st:
            break
        time.sleep(0.05)
    hdr, data = r.binary("cap get", timeout=30)
    m = re.search(r"rate=(\d+)", " ".join(hdr))
    write_wav(path, int(m.group(1)) if m else 48000, data)
    print("captura guardada en", path, "(%d muestras)" % (len(data) // 4))


def do_profile(r, secs, elf):
    lines = r.collect("perf profile %d" % secs, timeout=secs + 15)
    pairs = [(int(a, 16), int(c)) for a, c in (l.split() for l in lines if re.match(r"^[0-9A-F]{8} \d+$", l))]
    total = sum(c for _, c in pairs) or 1
    names = addr2line(elf, [a for a, _ in pairs]) if os.path.exists(elf) else {}
    byfn = {}
    for a, c in pairs:
        fn = names.get(a, "%08X" % a).split(" (")[0]
        byfn[fn] = byfn.get(fn, 0) + c
    print(lines[0] if lines else "")
    for fn, c in sorted(byfn.items(), key=lambda x: -x[1])[:40]:
        print("%5.1f%%  %s" % (100.0 * c / total, fn))


def do_crash(r, elf):
    text = "\n".join(r.collect("crash") + r.collect("crash history"))
    print(text)
    addrs = sorted(set(hexaddrs(text)))
    if addrs and os.path.exists(elf):
        print("\n-- direcciones --")
        for a, n in addr2line(elf, addrs).items():
            print("%08X  %s" % (a, n))


def do_cfg_export(r, path):
    names = cfg_names()
    with open(path, "w", encoding="utf-8") as f:
        for ln in r.collect("cfg export", timeout=30):
            m = re.match(r"^(\d+)=(-?\d+)$", ln)
            if m:
                i = int(m.group(1))
                f.write("%s=%s  # %s\n" % (i, m.group(2), names.get(i, "")))
            else:
                f.write(ln + "\n")
    print("configuracion guardada en", path)


def do_cfg_import(r, path):
    r.collect("unlock control")
    n = 0
    for ln in open(path, encoding="utf-8"):
        m = re.match(r"^\s*(\d+)\s*=\s*(-?\d+)", ln)
        if m:
            try:
                r.collect("cfg set %s %s" % (m.group(1), m.group(2)))
                n += 1
            except RuntimeError as e:
                print("id", m.group(1), e)
    print("%d valores cargados en RAM. Para guardarlos: unlock danger + cfg save" % n)


def do_report(r, path, elf):
    parts = {}
    for name, cmd, to in [("hello", "hello", 10), ("sys", "sys", 10), ("perf", "perf", 10), ("mem", "mem", 10),
                          ("crash", "crash", 10), ("crash_history", "crash history", 20), ("trace", "trace 64", 10),
                          ("log", "log show", 10), ("snapshot", "snapshot", 20), ("cfg_diff", "cfg diff", 30),
                          ("selftest", "selftest", 30), ("feature", "feature", 10), ("ui", "ui", 10)]:
        try:
            parts[name + ".txt"] = "\n".join(r.collect(cmd, timeout=to)) + "\n"
        except Exception as e:
            parts[name + ".txt"] = "ERROR %s\n" % e
    if os.path.exists(elf):
        addrs = sorted(set(hexaddrs(parts.get("crash.txt", "") + parts.get("crash_history.txt", ""))))
        if addrs:
            parts["crash_symbols.txt"] = "\n".join("%08X  %s" % kv for kv in addr2line(elf, addrs).items()) + "\n"
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for k, v in parts.items():
            z.writestr(k, v)
        try:
            hdr, data = r.binary("lcd shot", timeout=30)
            buf = io.BytesIO()
            tmp = path + ".png"
            write_png(tmp, 320, 240, data.ljust(320 * 240 * 2, b"\0"))
            z.write(tmp, "pantalla.png")
            os.remove(tmp)
        except Exception as e:
            z.writestr("pantalla_error.txt", str(e))
    print("informe guardado en", path)


def do_emergency(port, cmd):
    s = serial.Serial(port or Radio.find_port(), 115200, timeout=1)
    s.dtr = True
    s.write(("!!%s\n" % cmd).encode())
    t = time.time() + 2
    while time.time() < t:
        ln = s.readline().decode("latin-1").strip()
        if ln.startswith("!!"):
            print(ln)
            break
    s.close()


def main():
    ap = argparse.ArgumentParser(description="FENIX USB debug client")
    ap.add_argument("--port")
    ap.add_argument("--elf", default=DEF_ELF)
    ap.add_argument("--timeout", type=float, default=10.0)
    ap.add_argument("action", nargs="?", default="shell")
    ap.add_argument("args", nargs="*")
    a = ap.parse_args()

    if a.action == "emergency":
        return do_emergency(a.port, a.args[0] if a.args else "ping")

    r = Radio(a.port, a.timeout)
    try:
        for ln in r.open_session():
            print(ln)
        act, args = a.action, a.args
        if act == "shell":
            do_shell(r)
        elif act == "run":
            for c in args:
                print("> " + c)
                for ln in r.collect(c, raw_cb=lambda l: None, timeout=60):
                    print(ln)
        elif act == "watch":
            do_watch(r, args[0], args[1] if len(args) > 1 else "2")
        elif act == "shot":
            do_shot(r, args[0] if args else "pantalla.png")
        elif act == "cap":
            do_cap(r, args[0], int(args[1]), args[2])
        elif act == "profile":
            do_profile(r, int(args[0]) if args else 3, a.elf)
        elif act == "crash":
            do_crash(r, a.elf)
        elif act == "cfg-export":
            do_cfg_export(r, args[0])
        elif act == "cfg-import":
            do_cfg_import(r, args[0])
        elif act == "ee-dump":
            hdr, data = r.binary("ee read %s %s" % (args[0], args[1]), timeout=120)
            open(args[2], "wb").write(data)
            print("%d bytes en %s" % (len(data), args[2]))
        elif act == "report":
            do_report(r, args[0] if args else "informe_fenix.zip", a.elf)
        else:
            sys.exit("accion desconocida: " + act)
    finally:
        r.close()


if __name__ == "__main__":
    main()
