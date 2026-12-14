#!/usr/bin/env python
"""EA2OY fork - generate the FENIX splash assets (C) and the brand exports (SVG/PNG).  GPLv3.

  python -I tools/logo/gen_splash_assets.py            # C assets + docs/brand/*
Outputs
  mchf-eclipse/drivers/ui/v2/splash_assets_gen.c/.h    (sprites: indexed colour + 4 bit alpha, RLE)
  docs/brand/fenix_logo.svg, fenix_logo_{512,128,32}.png (+ _dark), fenix_icon_24.png, fenix_lockup.png

Sprite format (see splash.c): per row, tokens of 3 bytes {run, palette_index, alpha 0..15}; a row
always sums to exactly w pixels.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fenix_logo as L   # noqa: E402
import fenix_word as W   # noqa: E402
from PIL import Image    # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
V2 = os.path.join(ROOT, 'mchf-eclipse', 'drivers', 'ui', 'v2')
BRAND = os.path.join(ROOT, 'docs', 'brand')
NSTEP = 32            # palette steps per gradient

LOGO_PX = 96
ICON_PX = 24

# wordmark gradient (rows): pale gold -> gold -> orange
WORD_STOPS = [(0.0, '#FFF0B8'), (0.45, '#FFC548'), (1.0, '#FF8A1E')]


def rgb565(c):
    r, g, b = [max(0, min(255, int(round(v)))) for v in c]
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def lerp_stops(stops, s):
    s = max(0.0, min(1.0, s))
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        if s <= p1:
            u = (s - p0) / (p1 - p0)
            a, b = L.hexrgb(c0), L.hexrgb(c1)
            return tuple(a[i] + (b[i] - a[i]) * u for i in range(3))
    return L.hexrgb(stops[-1][1])


# ------------------------------------------------------------ RLE sprite encoder
def encode(rows, w):
    """rows: list of lists of (idx, alpha). Returns bytes."""
    out = bytearray()
    for r in rows:
        assert len(r) == w
        i = 0
        while i < w:
            j = i
            while j < w and r[j] == r[i] and j - i < 255:
                j += 1
            idx, a = r[i]
            if a == 0:
                idx = 0
            out += bytes((j - i, idx, a))
            i = j
    return bytes(out)


def composite(layers, w, h):
    """layers: list of (mask L image, idx_of_row(y)->int, fade_of_row(y)->float). Back to front."""
    A = [[0.0] * w for _ in range(h)]
    I = [[0] * w for _ in range(h)]
    for mask, idx_row, fade_row in layers:
        px = mask.load()
        for y in range(h):
            f = fade_row(y)
            ix = idx_row(y)
            for x in range(w):
                b = px[x, y] / 255.0 * f
                if b <= 0:
                    continue
                a = A[y][x]
                if b >= 0.5 or a == 0:
                    I[y][x] = ix
                A[y][x] = b + a * (1 - b)
    return [[(I[y][x], int(round(A[y][x] * 15))) for x in range(w)] for y in range(h)]


def logo_sprite(px, small):
    base = {n: i * NSTEP for i, n in enumerate(L.GRAD_ORDER)}
    pal = []
    for n in L.GRAD_ORDER:
        y0, y1, _ = L.GRADS[n]
        for j in range(NSTEP):
            pal.append(rgb565(L.grad_color(n, y0 + (y1 - y0) * j / (NSTEP - 1))))
    layers = []
    k = 100.0 / px
    for s, m in L.render_masks(px, small):
        y0, y1, _ = L.GRADS[s['grad']]
        def idx_row(y, s=s, y0=y0, y1=y1):
            u = ((y + .5) * k - y0) / (y1 - y0)
            return base[s['grad']] + int(round(max(0.0, min(1.0, u)) * (NSTEP - 1)))
        layers.append((m, idx_row, lambda y, s=s: L.fade_at(s, (y + .5) * k)))
    return pal, composite(layers, px, px)


def word_sprite():
    let, acc, w, h, base = W.render_word()
    let, acc = W.crop_to_content(let, acc)
    w, h = let.size
    pal = [rgb565(lerp_stops(WORD_STOPS, j / (NSTEP - 1))) for j in range(NSTEP)]
    pal += [rgb565(L.hexrgb('#2BE0F2')), rgb565(L.hexrgb('#12B8D0'))]
    # the glyph gradient spans the cap height only (rows below the accent)
    cap_top = next(y for y in range(h) if any(let.getpixel((x, y)) > 64 for x in range(w)))
    cap_bot = max(y for y in range(h) if any(let.getpixel((x, y)) > 64 for x in range(w)))
    def idx_let(y):
        u = (y - cap_top) / max(1, cap_bot - cap_top)
        return int(round(max(0.0, min(1.0, u)) * (NSTEP - 1)))
    layers = [(let, idx_let, lambda y: 1.0), (acc, lambda y: NSTEP, lambda y: 1.0)]
    return pal, composite(layers, w, h), w, h


# ------------------------------------------------------------ C output
def carr(name, data, ctype, per=16, fmt='0x%02X,'):
    lines = ['static const %s %s[%d] = {' % (ctype, name, len(data))]
    for i in range(0, len(data), per):
        lines.append('    ' + ''.join(fmt % v for v in data[i:i + per]))
    lines.append('};')
    return '\n'.join(lines)


def main():
    os.makedirs(BRAND, exist_ok=True)
    out = []
    total = 0
    sprites = []
    for name, (pal, rows, w, h) in [
        ('logo', logo_sprite(LOGO_PX, False) + (LOGO_PX, LOGO_PX)),
        ('icon24', logo_sprite(ICON_PX, True) + (ICON_PX, ICON_PX)),
        ('word', word_sprite()),
    ]:
        rle = encode(rows, w)
        total += len(rle) + 2 * len(pal)
        out.append(carr('splash_%s_rle' % name, rle, 'uint8_t'))
        out.append(carr('splash_%s_pal' % name, pal, 'uint16_t', 8, '0x%04X,'))
        out.append('const SplashSprite splash_%s = { %d, %d, splash_%s_pal, splash_%s_rle };' % (name, w, h, name, name))
        sprites.append((name, w, h, len(rle), len(pal)))
    # animation bars in 96 px sprite pixels: x offset of the bar centre from the logo centre (x10 not needed),
    # base row and tip row, all relative to the sprite
    k = LOGO_PX / 100.0
    bt = L.bar_table()
    dx = [int(round(b[0] * k)) for b in bt]
    by = [int(round(b[1] * k)) for b in bt]
    ty = [int(round(b[2] * k)) for b in bt]
    out.append(carr('splash_bar_dx_', dx, 'int8_t', 16, '%d,'))
    out.append('const int8_t* const splash_bar_dx = splash_bar_dx_;')
    out.append(carr('splash_bar_base_', by, 'uint8_t', 16, '%d,'))
    out.append('const uint8_t* const splash_bar_base = splash_bar_base_;')
    out.append(carr('splash_bar_tip_', ty, 'uint8_t', 16, '%d,'))
    out.append('const uint8_t* const splash_bar_tip = splash_bar_tip_;')
    total += 3 * len(bt)
    hdr = '''/* GENERATED by tools/logo/gen_splash_assets.py - do not edit. FENIX boot splash assets (GPLv3).
 * Sprite = indexed colour + 4 bit alpha, row-wise RLE of {run, index, alpha} triplets. */
#ifndef SPLASH_ASSETS_GEN_H
#define SPLASH_ASSETS_GEN_H
#include <stdint.h>

typedef struct SplashSprite {
    uint8_t w, h;
    const uint16_t* pal;   /* RGB565 palette */
    const uint8_t*  rle;
} SplashSprite;

#define SPLASH_NBARS %d            /* wing bars per side, inner -> outer */
extern const SplashSprite splash_logo;     /* %dx%d phoenix mark */
extern const SplashSprite splash_icon24;   /* 24x24 simplified mark (status/icon use) */
extern const SplashSprite splash_word;     /* "FENIX" wordmark with cyan accent */
/* wing bar geometry for the rising-spectrum animation, in splash_logo pixels:
 * x offset of the bar centre from the sprite centre, base row, tip row */
extern const int8_t*  const splash_bar_dx;
extern const uint8_t* const splash_bar_base;
extern const uint8_t* const splash_bar_tip;
#endif
''' % (len(bt), LOGO_PX, LOGO_PX)
    with open(os.path.join(V2, 'splash_assets_gen.h'), 'w', newline='\n') as f:
        f.write(hdr)
    with open(os.path.join(V2, 'splash_assets_gen.c'), 'w', newline='\n') as f:
        f.write('/* GENERATED by tools/logo/gen_splash_assets.py - do not edit. GPLv3. */\n#include "splash_assets_gen.h"\n\n')
        f.write('\n\n'.join(out) + '\n')
    for s in sprites:
        print('sprite %-7s %3dx%-3d rle=%5d B  pal=%3d entries' % s)
    print('total asset bytes: %d' % total)
    exports()


def exports():
    svg = L.svg(False)
    open(os.path.join(BRAND, 'fenix_logo.svg'), 'w', newline='\n').write(svg)
    open(os.path.join(BRAND, 'fenix_logo_dark.svg'), 'w', newline='\n').write(L.svg(False, bg=L.BG))
    open(os.path.join(BRAND, 'fenix_icon.svg'), 'w', newline='\n').write(L.svg(True, size=64))
    for px in (512, 128, 32):
        L.render_rgba(px, small=(px <= 32)).save(os.path.join(BRAND, 'fenix_logo_%d.png' % px))
    L.render_rgba(512, bg=L.BG).save(os.path.join(BRAND, 'fenix_logo_512_dark.png'))
    L.render_rgba(24, small=True, bg=L.BG).save(os.path.join(BRAND, 'fenix_icon_24.png'))
    # wordmark PNG (transparent) and a lockup preview
    pal, rows, w, h = word_sprite()
    let, acc, _, _, _ = W.render_word()
    let, acc = W.crop_to_content(let, acc)
    S = 4
    big = Image.new('RGBA', (w * S, h * S), (0, 0, 0, 0))
    for y in range(h):
        for x in range(w):
            idx, a = rows[y][x]
            if a:
                c = pal[idx]
                col = (((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31, a * 255 // 15)
                for yy in range(S):
                    for xx in range(S):
                        big.putpixel((x * S + xx, y * S + yy), col)
    big.save(os.path.join(BRAND, 'fenix_wordmark.png'))
    lock = Image.new('RGBA', (900, 520), L.hexrgb(L.BG) + (255,))
    lock.alpha_composite(L.render_rgba(360), (270, 0))
    lock.alpha_composite(big.resize((w * 4, h * 4), Image.LANCZOS) if w * 4 < 880 else big, (450 - (w * S) // 2, 370))
    lock.save(os.path.join(BRAND, 'fenix_lockup.png'))


if __name__ == '__main__':
    main()
