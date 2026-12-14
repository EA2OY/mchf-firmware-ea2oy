#!/usr/bin/env python
"""EA2OY fork - font converter for UI v2 (GfxFont, 4 bpp alpha, proportional).  GPLv3.

Modes
  --from-uhsdr   Build interim fonts from the 1 bpp / 8 bpp bitmap fonts in
                 mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28_fonts.c (area-average / bilinear
                 resampling + light smoothing). Needs only the Python standard library.
  --from-ttf     Rasterise TrueType fonts with Pillow (imported lazily; clear error if absent).

Output is a C file (default mchf-eclipse/drivers/ui/v2/gfx_fonts_gen.c) plus gfx_fonts_gen.h.

Examples
  python -I tools/fontconv.py --from-uhsdr
  python -I tools/fontconv.py --from-ttf --ttf DejaVuSans.ttf --vfo-ttf DejaVuSansMono-Bold.ttf
"""
import argparse
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEF_SRC = os.path.join(ROOT, "mchf-eclipse", "drivers", "ui", "lcd", "ui_lcd_hy28_fonts.c")
DEF_OUT = os.path.join(ROOT, "mchf-eclipse", "drivers", "ui", "v2", "gfx_fonts_gen.c")

TEXT_FIRST, TEXT_LAST = 0x20, 0x7E
VFO_CHARS = " -.0123456789:"          # glyph range 0x20..0x3A, unused entries stay empty


# --------------------------------------------------------------------------- parsing

def strip_comments(txt):
    txt = re.sub(r"/\*.*?\*/", "", txt, flags=re.S)
    txt = re.sub(r"//[^\n]*", "", txt)
    return preprocess(txt)


DEFINED = {"USE_8bit_FONT"}   # as in the firmware build; MFONT24NUM/ALF/MFONT12 stay undefined


def preprocess(txt):
    """Minimal #ifdef/#ifndef/#if/#else/#endif evaluation for the macros in DEFINED."""
    out, stack = [], []          # stack of (branch_active, parent_active)
    active = True
    for line in txt.split("\n"):
        t = line.strip()
        if t.startswith("#"):
            d = t[1:].split()
            key = d[0] if d else ""
            if key == "ifdef":
                stack.append(active); active = active and (d[1] in DEFINED)
                continue
            if key == "ifndef":
                stack.append(active); active = active and (d[1] not in DEFINED)
                continue
            if key == "if":
                stack.append(active); active = active and (len(d) > 1 and d[1] == "1")
                continue
            if key == "else":
                parent = stack[-1]
                # branch taken before = `active and parent`... recompute: flip relative to parent
                active = parent and not active
                continue
            if key == "endif":
                active = stack.pop()
                continue
        if active:
            out.append(line)
    return "\n".join(out)


def parse_array(txt, name):
    m = re.search(r"\b" + re.escape(name) + r"\s*\[\s*\]\s*=\s*\{(.*?)\n\s*\};", txt, flags=re.S)
    if not m:
        sys.exit("array %s not found" % name)
    return [int(v, 16) for v in re.findall(r"0[xX][0-9a-fA-F]+", m.group(1))]


def bitmap_glyphs_1bpp(vals, cell_w, cell_h, lsb_left=False):
    """vals: one integer per row (MSB = left pixel, or LSB = left with lsb_left).
    Returns {ascii: rows[h][w] of 0/1}."""
    bits = 16 if max(vals) > 255 or cell_w > 8 else 8
    n = len(vals) // cell_h
    out = {}
    for g in range(n):
        rows = []
        for r in range(cell_h):
            v = vals[g * cell_h + r]
            rows.append([(v >> (c if lsb_left else bits - 1 - c)) & 1 for c in range(cell_w)])
        out[0x20 + g] = rows
    return out


def parse_digit_font(txt):
    """The 8 bpp 15x24 digit font. Returns {ascii: rows[24][w] of 0..1 floats}."""
    m = re.search(r"SY_ASCII16x24_8b_Square\s*\[\s*\]\s*=\s*\{(.*)", txt, flags=re.S)
    if not m:
        sys.exit("SY_ASCII16x24_8b_Square not found")
    body = m.group(1)
    syms = re.findall(r"\.width\s*=\s*(\d+)\s*,\s*\.data\s*=\s*\(void\*\)\s*\(const uint8_t\[\]\)\s*\{(.*?)\}", body, flags=re.S)
    # offsets: 0x20 -> 0, 0x2E -> 1, '0'..'9' -> 2..11 (see SY_Font16x24_8b_Square_Offset)
    order = [0x20, 0x2E] + [0x30 + i for i in range(10)]
    out = {}
    for ch, (w, data) in zip(order, syms):
        w = int(w)
        vals = [int(v, 16) for v in re.findall(r"0[xX][0-9a-fA-F]+", data)]
        rows = [[vals[r * w + c] / 255.0 for c in range(w)] for r in range(len(vals) // w)]
        out[ch] = rows
    return out


# --------------------------------------------------------------------------- resampling

def weights(src_n, dst_n, shift=0.0):
    """Per output sample: list of (src_index, weight). Box filter down, bilinear up."""
    res = []
    ratio = dst_n / float(src_n)
    for i in range(dst_n):
        if ratio <= 1.0:
            a, b = (i - shift) / ratio, (i + 1 - shift) / ratio
            a, b = max(a, 0.0), min(b, float(src_n))
            ws = []
            j = int(math.floor(a))
            while j < b and j < src_n:
                ov = min(b, j + 1) - max(a, j)
                if ov > 0:
                    ws.append((j, ov))
                j += 1
            tot = sum(w for _, w in ws) or 1.0
            res.append([(j, w / tot) for j, w in ws])
        else:
            p = (i + 0.5 - shift) / ratio - 0.5
            j = int(math.floor(p))
            f = p - j
            j0, j1 = max(0, min(src_n - 1, j)), max(0, min(src_n - 1, j + 1))
            res.append([(j0, 1 - f), (j1, f)])
    return res


def resample(img, dw, dh, yshift=0.0):
    sh, sw = len(img), len(img[0])
    wy = weights(sh, dh, yshift)
    tmp = [[sum(img[j][x] * w for j, w in ws) for x in range(sw)] for ws in wy]
    wx = weights(sw, dw)
    return [[sum(row[j] * w for j, w in ws) for ws in wx] for row in tmp]


def blur_h(img, a):
    """Horizontal [a, 1-2a, a] smoothing; output is 2 px wider (1 px margin each side)."""
    out = []
    for row in img:
        r = [0.0] + list(row) + [0.0]
        o = []
        for x in range(len(r)):
            l = r[x - 1] if x > 0 else 0.0
            rr = r[x + 1] if x + 1 < len(r) else 0.0
            o.append(a * l + (1 - 2 * a) * r[x] + a * rr)
        out.append(o)
    return out


def quant(img, gain):
    return [[max(0, min(15, int(round(min(1.0, v * gain) * 15)))) for v in row] for row in img]


def ink_cols(img, thr=0.05):
    cols = [c for c in range(len(img[0])) if any(row[c] > thr for row in img)]
    return (cols[0], cols[-1]) if cols else None


# --------------------------------------------------------------------------- font model

class Font:
    def __init__(self, ident, height, baseline, first, last):
        self.ident, self.height, self.baseline = ident, height, baseline
        self.first, self.last = first, last
        self.glyphs = {}      # ascii -> (xoff, adv, rows(list of list of 0..15) or None)

    def pack(self):
        data, table = bytearray(), []
        for ch in range(self.first, self.last + 1):
            g = self.glyphs.get(ch)
            if g is None:
                table.append((0, 0, 0, 0))
                continue
            xoff, adv, rows = g
            if rows is None:
                table.append((0, 0, 0, adv))
                continue
            w = len(rows[0])
            off = len(data)
            for row in rows:
                for c in range(0, w, 2):
                    hi = row[c]
                    lo = row[c + 1] if c + 1 < w else 0
                    data.append((hi << 4) | lo)
            table.append((off, w, xoff, adv))
        if len(data) > 65535:
            sys.exit("font %s too large (%d bytes)" % (self.ident, len(data)))
        return bytes(data), table


def build_from_bitmap(ident, glyphs, tgt_h, gap, space_frac, gain, blur, base_char="H"):
    """glyphs: {ascii: rows[h][w] floats 0..1}. Proportional, trimmed, scaled to tgt_h."""
    src_h = len(glyphs[ord(base_char)])
    s = tgt_h / float(src_h)
    # baseline from the bottom of the reference capital
    ref = glyphs[ord(base_char)]
    bottom = max(r for r in range(src_h) if any(v > 0.5 for v in ref[r]))
    # shift the vertical sampling phase so the source baseline lands on a whole output row
    # (keeps '.' and letter bottoms crisp instead of straddling two rows)
    yshift = round((bottom + 1) * s) - (bottom + 1) * s
    f = Font(ident, tgt_h, int(round((bottom + 1) * s)), TEXT_FIRST, TEXT_LAST)
    for ch in range(TEXT_FIRST, TEXT_LAST + 1):
        rows = glyphs.get(ch)
        if rows is None:
            continue
        span = ink_cols(rows)
        if span is None:
            f.glyphs[ch] = (0, int(round(len(rows[0]) * s * space_frac)), None)
            continue
        if ch == 0x2E:
            # '.' is a 2x2 source dot: after scaling it would smear into a comma-like tick,
            # so draw a crisp solid square sitting on the baseline instead
            d = max(2, int(round(2.5 * s)))
            base = f.baseline
            sq = [[15 if (base - d <= y < base) else 0 for _ in range(d)] for y in range(tgt_h)]
            f.glyphs[ch] = (0, d + gap + 1, sq)
            continue
        c0, c1 = span
        sub = [r[c0:c1 + 1] for r in rows]
        tw = max(1, int(round(len(sub[0]) * s)))
        img = resample(sub, tw, tgt_h, yshift)
        img = blur_h(img, blur)
        f.glyphs[ch] = (-1, tw + gap, quant(img, gain))
    return f


def build_vfo(ident, digits, tgt_h, gain):
    """Large fixed-pitch digit font from the 8 bpp 15x24 glyphs (bilinear upscale)."""
    src_h = 24
    s = tgt_h / float(src_h)
    # synthesise ':' and '-' in source space
    dot = digits[0x2E]
    dw = len(dot[0])
    colon = [[0.0] * dw for _ in range(src_h)]
    for r in range(src_h):
        if 4 <= r <= 7 or 16 <= r <= 19:        # two square dots
            colon[r] = list(dot[20 + (r % 4)])
    dash = [[0.0] * 15 for _ in range(src_h)]
    for r in (11, 12):
        for c in range(3, 12):
            dash[r][c] = 1.0
    digits = dict(digits)
    digits[ord(":")] = colon
    digits[ord("-")] = dash
    f = Font(ident, tgt_h, int(round(src_h * s)), 0x20, 0x3A)
    for ch in VFO_CHARS:
        rows = digits[ord(ch)]
        sw = len(rows[0])
        if ch == " ":
            f.glyphs[0x20] = (0, int(round(16 * s)), None)
            continue
        tw = int(round(sw * s))
        img = resample(rows, tw, tgt_h)
        adv = int(round((sw + 1) * s)) if ch in ".:" else int(round(16 * s))
        xoff = 0 if ch in ".:" else int(round(0.5 * s))
        f.glyphs[ord(ch)] = (xoff, adv, quant(img, gain))
    return f


# --------------------------------------------------------------------------- TTF mode

def ttf_fonts(args):
    try:
        from PIL import Image, ImageDraw, ImageFont   # noqa: F401  (lazy on purpose)
    except ImportError:   # also raised when sys.modules['PIL'] is None
        sys.exit("error: --from-ttf needs Pillow (pip install pillow), which is not available. "
                 "Use --from-uhsdr for the interim fonts.")
    if not args.ttf:
        sys.exit("error: --from-ttf needs --ttf FILE.ttf (proportional text font)")
    for p in (args.ttf, args.vfo_ttf):
        if p and not os.path.isfile(p):
            sys.exit("error: font file not found: %s" % p)
    fonts = []

    def raster(path, size, ch):
        fnt = ImageFont.truetype(path, size)
        asc, desc = fnt.getmetrics()
        h = asc + desc
        img = Image.new("L", (size * 3, h), 0)
        ImageDraw.Draw(img).text((size, 0), ch, font=fnt, fill=255)
        adv = int(round(fnt.getlength(ch)))
        px = img.load()
        rows = [[px[x, y] / 255.0 for x in range(img.size[0])] for y in range(h)]
        return rows, adv, asc, h

    def build(ident, path, size, chars, fixed_adv=None):
        first, last = min(chars), max(chars)
        _, _, asc, h = raster(path, size, "H")
        f = Font(ident, h, asc, first, last)
        for ch in chars:
            rows, adv, _, _ = raster(path, size, chr(ch))
            span = ink_cols(rows)
            if fixed_adv:
                adv = fixed_adv
            if span is None:
                f.glyphs[ch] = (0, adv, None)
                continue
            # glyph was drawn at x = size; bearing relative to the pen position
            c0, c1 = max(0, span[0] - 1), min(len(rows[0]) - 1, span[1] + 1)
            sub = [r[c0:c1 + 1] for r in rows]
            f.glyphs[ch] = (c0 - size, adv, quant(sub, 1.0))
        return f

    for sz in args.sizes:
        fonts.append(build("Gfx_Font%d" % sz, args.ttf, sz, range(TEXT_FIRST, TEXT_LAST + 1)))
    if args.vfo_ttf:
        vf = ImageFont.truetype(args.vfo_ttf, args.vfo_size)
        fonts.append(build("Gfx_FontVfo%d" % args.vfo_size, args.vfo_ttf, args.vfo_size,
                           [ord(c) for c in VFO_CHARS], fixed_adv=int(round(vf.getlength("0")))))
    return fonts


# --------------------------------------------------------------------------- output

def emit(fonts, out_c, src_note):
    out_h = os.path.splitext(out_c)[0] + ".h"
    total = 0
    c = ['/* GENERATED by tools/fontconv.py (%s) - do not edit. GPLv3. */' % src_note,
         '#include "gfx_font.h"', '#include "gfx_fonts_gen.h"', '']
    h = ['/* GENERATED by tools/fontconv.py - do not edit. */', '#ifndef GFX_FONTS_GEN_H',
         '#define GFX_FONTS_GEN_H', '#include "gfx_font.h"', '']
    for f in fonts:
        data, table = f.pack()
        total += len(data) + 6 * len(table) + 8 + 2 * 4
        c.append("static const uint8_t %s_data[%d] = {" % (f.ident, len(data)))
        for i in range(0, len(data), 16):
            c.append("    " + ",".join("0x%02X" % b for b in data[i:i + 16]) + ",")
        c.append("};")
        c.append("static const GfxGlyph %s_glyphs[%d] = {" % (f.ident, len(table)))
        for i, (off, w, xo, adv) in enumerate(table):
            ch = f.first + i
            c.append("    {%d, %d, %d, %d}, /* 0x%02X */" % (off, w, adv, xo, ch))
        c.append("};")
        c.append("const GfxFont %s = {%d, %d, 0x%02X, 0x%02X, %s_glyphs, %s_data};"
                 % (f.ident, f.height, f.baseline, f.first, f.last, f.ident, f.ident))
        c.append("")
        h.append("extern const GfxFont %s;   /* height %d px, %d bytes of bitmap */"
                 % (f.ident, f.height, len(data)))
    h += ["", "#endif", ""]
    with open(out_c, "w", newline="\n") as fh:
        fh.write("\n".join(c))
    with open(out_h, "w", newline="\n") as fh:
        fh.write("\n".join(h))
    return total


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--from-uhsdr", action="store_true")
    ap.add_argument("--from-ttf", action="store_true")
    ap.add_argument("--src", default=DEF_SRC, help="uhsdr fonts .c (default: in-tree)")
    ap.add_argument("--out", default=DEF_OUT)
    ap.add_argument("--ttf", help="text TTF (from-ttf)")
    ap.add_argument("--vfo-ttf", help="TTF for the large digit font (from-ttf)")
    ap.add_argument("--sizes", type=lambda s: [int(v) for v in s.split(",")], default=[10, 12, 16])
    ap.add_argument("--vfo-size", type=int, default=32)
    args = ap.parse_args()
    if args.from_uhsdr == args.from_ttf:
        ap.error("choose exactly one of --from-uhsdr / --from-ttf")

    if args.from_uhsdr:
        with open(args.src, encoding="utf-8", errors="replace") as fh:
            txt = strip_comments(fh.read())
        g8x12 = bitmap_glyphs_1bpp(parse_array(txt, "GL_ASCII8x12_Table"), 8, 12)
        g16x24 = bitmap_glyphs_1bpp(parse_array(txt, "GL_ASCII16x24_Table"), 16, 24, lsb_left=True)
        digits = parse_digit_font(txt)
        fonts = [
            build_from_bitmap("Gfx_Font10", g8x12, 10, gap=1, space_frac=0.5, gain=1.35, blur=0.10),
            build_from_bitmap("Gfx_Font12", g16x24, 12, gap=1, space_frac=0.5, gain=1.5, blur=0.0),
            build_from_bitmap("Gfx_Font16", g16x24, 16, gap=1, space_frac=0.5, gain=1.3, blur=0.0),
            build_vfo("Gfx_FontVfo32", digits, 32, 1.0),
        ]
        note = "--from-uhsdr"
    else:
        fonts = ttf_fonts(args)
        note = "--from-ttf"
    total = emit(fonts, args.out, note)
    for f in fonts:
        print("%-16s height %2d  glyph data %5d bytes" % (f.ident, f.height, len(f.pack()[0])))
    print("approx. flash total: %d bytes" % total)


if __name__ == "__main__":
    main()
