#!/usr/bin/env python
"""EA2OY fork - FENIX phoenix mark: procedural geometry, SVG writer and PIL rasteriser.  GPLv3.

The mark is a phoenix whose wings are two fans of spectrum bars (pointed, flame-like),
rising out of a cyan sine tone (the FT8 tone it is born from).  Everything is built from
polygons in a 100x100 unit box so the SVG, the PNG exports and the 96 px on-device sprite
all come from the same description.
"""
import math

# ---------------------------------------------------------------- palette
def hexrgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))

# vertical gradients: (y_top, y_bottom, [(pos, colour)...]) in logo units
GRADS = {
    'wing': (16.0, 76.0, [(0.00, '#E01E1E'), (0.40, '#FF5A14'), (0.75, '#FFA526'), (1.00, '#FFD35C')]),
    'body': (2.0, 78.0, [(0.00, '#FFF4C4'), (0.30, '#FFD65A'), (0.70, '#FF9422'), (1.00, '#EE4A18')]),
    'tail': (72.0, 98.0, [(0.00, '#FF7A1C'), (1.00, '#C41A1A')]),
    'cyan': (0.0, 100.0, [(0.00, '#2BE0F2'), (1.00, '#12B8D0')]),
}
GRAD_ORDER = ['wing', 'body', 'tail', 'cyan']
BG = '#0A0C10'


def grad_color(name, y):
    y0, y1, stops = GRADS[name]
    s = min(1.0, max(0.0, (y - y0) / (y1 - y0)))
    for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
        if s <= p1:
            u = (s - p0) / (p1 - p0)
            a, b = hexrgb(c0), hexrgb(c1)
            return tuple(a[i] + (b[i] - a[i]) * u for i in range(3))
    return hexrgb(stops[-1][1])


# ---------------------------------------------------------------- geometry
def chaikin(pts, n):
    """Corner cutting on an open polyline (end points kept sharp)."""
    for _ in range(n):
        out = [pts[0]]
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            out.append((0.75 * x0 + 0.25 * x1, 0.75 * y0 + 0.25 * y1))
            out.append((0.25 * x0 + 0.75 * x1, 0.25 * y0 + 0.75 * y1))
        out.append(pts[-1])
        pts = out
    return pts


def mirror(pts):
    return [(100 - x, y) for x, y in pts]


def plume(spine, w0):
    """Tapered flame tongue around a polyline spine (width w0 at the root, 0 at the tip)."""
    n = len(spine)
    left, right = [], []
    for i, (x, y) in enumerate(spine):
        a = spine[max(i - 1, 0)]
        b = spine[min(i + 1, n - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        l = math.hypot(dx, dy) or 1.0
        nx, ny = -dy / l, dx / l
        w = w0 * (1 - i / (n - 1)) ** 0.8 / 2
        left.append((x + nx * w, y + ny * w))
        right.append((x - nx * w, y - ny * w))
    return left + right[::-1]


def wave(small):
    """Cyan sine tone: a ribbon polygon, tapered at both ends."""
    pts = []
    n = 48
    amp = 3.4 if not small else 4.2
    th = 2.4 if not small else 4.0
    for i in range(n + 1):
        u = i / n
        x = 5 + 90 * u
        y = 90 + amp * math.sin(2 * math.pi * 2.0 * u)
        pts.append((x, y))
    up, dn = [], []
    for i, (x, y) in enumerate(pts):
        a = pts[max(i - 1, 0)]
        b = pts[min(i + 1, n)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        l = math.hypot(dx, dy)
        nx, ny = -dy / l, dx / l
        u = i / n
        w = th / 2 * (math.sin(math.pi * u) ** 0.5)
        up.append((x + nx * w, y + ny * w))
        dn.append((x - nx * w, y - ny * w))
    return up + dn[::-1]


# wing feather table (inner -> outer): base x, base y, tip x, tip y, base width
FEATHERS = [
    (57.5, 72.0, 59.5, 52.0, 4.6),
    (62.4, 70.8, 65.2, 44.0, 4.6),
    (67.3, 69.0, 71.2, 37.0, 4.6),
    (72.2, 66.6, 77.4, 31.0, 4.6),
    (77.1, 63.6, 83.2, 26.0, 4.6),
    (82.0, 60.2, 88.4, 22.0, 4.6),
    (86.9, 56.4, 92.6, 19.5, 4.6),
]
SMALL_FEATHERS = [1, 3, 5, 6]          # which feathers survive in the icon variant


def feather_poly(f, wscale=1.0):
    bx, by, tx, ty, w = f
    w *= wscale
    return [(bx - w / 2, by), (bx + w / 2, by), (tx + 0.3, ty + 1.2), (tx, ty)]


def build(small=False, detail=True):
    """List of shapes: dict(poly, grad, fade) drawn back to front."""
    S = []
    S.append(dict(poly=wave(small), grad='cyan', fade=None))
    # tail plumes (behind the body, in front of the tone)
    tail = [
        plume([(50, 70 + i * 1.9) for i in range(9)], 8.0 if not small else 9.0),
        plume([(47, 70), (44, 75), (40.5, 79), (37, 82), (33.5, 83.5)], 5.5 if not small else 6.5),
        plume([(53, 70), (56, 75), (59.5, 79), (63, 82), (66.5, 83.5)], 5.5 if not small else 6.5),
    ]
    for p in tail:
        S.append(dict(poly=p, grad='tail', fade=None))
    # wings
    idx = SMALL_FEATHERS if small else range(len(FEATHERS))
    ws = 1.55 if small else 1.0
    for i in idx:
        f = FEATHERS[i]
        p = feather_poly(f, ws)
        S.append(dict(poly=p, grad='wing', fade=None))
        S.append(dict(poly=mirror(p), grad='wing', fade=None))
    # body: head, neck, torso
    right = chaikin([(50, 2.0), (53.2, 9), (55.0, 16), (53.2, 23), (57.5, 31), (60.5, 43), (58.5, 57), (54.0, 69), (50, 80)], 3)
    body = right + mirror(right)[::-1][1:-1]
    S.append(dict(poly=body, grad='body', fade=None))
    if detail and not small:
        S.append(dict(poly=[(51.4, 13.2), (53.2, 12.6), (53.0, 14.6)], grad='cyan', fade=None))
        S.append(dict(poly=mirror([(51.4, 13.2), (53.2, 12.6), (53.0, 14.6)]), grad='cyan', fade=None))
    return S


# bar geometry used by the boot animation (centre x offsets and heights from the baseline, in units)
def bar_table():
    out = []
    for f in FEATHERS:
        bx, by, tx, ty, w = f
        out.append((bx - 50.0, by, ty))
    return out


# ---------------------------------------------------------------- SVG
def svg(small=False, size=512, bg=None):
    S = build(small)
    defs = []
    for name in GRAD_ORDER:
        y0, y1, stops = GRADS[name]
        defs.append('<linearGradient id="g_%s" gradientUnits="userSpaceOnUse" x1="0" y1="%g" x2="0" y2="%g">' % (name, y0, y1))
        for p, c in stops:
            defs.append('<stop offset="%g" stop-color="%s"/>' % (p, c))
        defs.append('</linearGradient>')
    defs.append('<linearGradient id="g_tailfade" gradientUnits="userSpaceOnUse" x1="0" y1="72" x2="0" y2="94">'
                '<stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0.25"/></linearGradient>')
    body = []
    if bg:
        body.append('<rect width="100" height="100" fill="%s"/>' % bg)
    for s in S:
        pts = ' '.join('%.2f,%.2f' % p for p in s['poly'])
        op = ''
        if s['fade']:
            op = ' opacity="0.8"'
        body.append('<polygon points="%s" fill="url(#g_%s)"%s/>' % (pts, s['grad'], op))
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<!-- FENIX phoenix mark (EA2OY fork of UHSDR), generated by tools/logo/fenix_logo.py. GPLv3. -->\n'
            '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" width="%d" height="%d">\n<defs>\n%s\n</defs>\n%s\n</svg>\n'
            % (size, size, '\n'.join(defs), '\n'.join(body)))


# ---------------------------------------------------------------- raster
SS = 4


def render_masks(px, small=False, detail=True):
    """Yield (shape, alpha_mask 'L' image px x px, colour function) back to front.
    The mask is supersampled SSx and reduced with a box filter."""
    from PIL import Image, ImageDraw
    S = build(small, detail)
    k = px / 100.0
    for s in S:
        big = Image.new('L', (px * SS, px * SS), 0)
        d = ImageDraw.Draw(big)
        d.polygon([(x * k * SS, y * k * SS) for x, y in s['poly']], fill=255)
        m = big.resize((px, px), Image.BOX)
        yield s, m


def fade_at(s, y):
    if not s['fade']:
        return 1.0
    y0, y1, a0, a1 = s['fade']
    u = min(1.0, max(0.0, (y - y0) / (y1 - y0)))
    return a0 + (a1 - a0) * u


def shape_layer(s, mask, px):
    """RGBA layer for one shape: vertical gradient (+fade) masked by the shape coverage."""
    from PIL import Image, ImageChops
    col = Image.new('RGBA', (1, px))
    k = 100.0 / px
    for r in range(px):
        y = (r + 0.5) * k
        c = grad_color(s['grad'], y)
        a = int(round(255 * fade_at(s, y)))
        col.putpixel((0, r), (int(c[0] + .5), int(c[1] + .5), int(c[2] + .5), a))
    layer = col.resize((px, px), Image.NEAREST)
    al = ImageChops.multiply(layer.getchannel('A'), mask)
    layer.putalpha(al)
    return layer


def render_rgba(px, small=False, bg=None, detail=True):
    from PIL import Image
    out = Image.new('RGBA', (px, px), hexrgb(bg) + (255,) if bg else (0, 0, 0, 0))
    for s, m in render_masks(px, small, detail):
        out = Image.alpha_composite(out, shape_layer(s, m, px))
    return out


if __name__ == '__main__':
    import sys
    o = sys.argv[1] if len(sys.argv) > 1 else 'logo_test.png'
    render_rgba(512, bg=BG).save(o)
