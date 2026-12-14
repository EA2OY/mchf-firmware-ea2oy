#!/usr/bin/env python
"""EA2OY fork - FENIX wordmark rasteriser (DejaVu Sans Bold, own tracking/shear, cyan accent).  GPLv3.
DejaVu fonts are free (Bitstream Vera / public domain changes); only the glyph shapes are used."""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FONT_DIRS = [
    os.path.join(ROOT, 'third_party', 'fonts', 'dejavu-fonts-ttf-2.37', 'ttf'),
    r'C:\Users\Jesus\Documents\mchf-firmware-ea2oy\third_party\fonts\dejavu-fonts-ttf-2.37\ttf',
]


def font_path(name='DejaVuSans-Bold.ttf'):
    for d in FONT_DIRS:
        p = os.path.join(d, name)
        if os.path.exists(p):
            return p
    raise SystemExit('DejaVu font not found: ' + name)


SS = 4


def render_word(cap_px=28, track_px=6.0, shear=0.20, font='DejaVuSans-Bold.ttf', text='FENIX'):
    """Returns (letters_mask, accent_mask, width, height, baseline_row): 'L' images at 1x.
    The accent (acute) is drawn over the 'E' (index 1) and is returned separately (cyan)."""
    f = ImageFont.truetype(font_path(font), 100)
    # find the size giving the requested cap height
    capbox = f.getbbox('H')
    size = 100.0 * cap_px / (capbox[3] - capbox[1])
    f = ImageFont.truetype(font_path(font), int(round(size * SS)))
    asc, desc = f.getmetrics()
    capb = f.getbbox('H')
    cap_top, cap_bot = capb[1], capb[3]
    acc_h = int(11 * SS)
    H = (cap_bot - cap_top) + acc_h + 6 * SS
    # advance positions
    xs, x = [], 4 * SS
    for ch in text:
        xs.append(x)
        x += f.getlength(ch) + track_px * SS
    W = int(x + 8 * SS + shear * H)
    let = Image.new('L', (W, H), 0)
    acc = Image.new('L', (W, H), 0)
    dl, da = ImageDraw.Draw(let), ImageDraw.Draw(acc)
    y_text = acc_h + 3 * SS - cap_top
    for ch, px in zip(text, xs):
        dl.text((px, y_text), ch, font=f, fill=255)
    # acute accent over the E (own geometry: slanted parallelogram)
    ei = 1
    ew = f.getlength('E')
    cx = xs[ei] + ew * 0.52
    yb = 2 * SS + 8.6 * SS
    yt = 2 * SS
    t = 8.0 * SS
    sl = 3.0 * SS
    da.polygon([(cx - t * 0.5 - sl * 0.5, yb), (cx + t * 0.5 - sl * 0.5, yb),
                (cx + t * 0.5 + sl * 0.5 + 1.5 * SS, yt), (cx - t * 0.5 + sl * 0.5 + 1.5 * SS, yt)], fill=255)
    base = H - 3 * SS   # baseline row
    # shear about the baseline: x' = x + shear*(base - y)
    def sh(im):
        return im.transform(im.size, Image.AFFINE, (1, shear, -shear * base, 0, 1, 0), resample=Image.BICUBIC)
    let, acc = sh(let), sh(acc)
    w, h = W // SS, H // SS
    let = let.resize((w, h), Image.BOX)
    acc = acc.resize((w, h), Image.BOX)
    return let, acc, w, h, base / SS


def crop_to_content(let, acc):
    from PIL import ImageChops
    u = ImageChops.lighter(let, acc)
    bb = u.getbbox()
    return let.crop(bb), acc.crop(bb)


if __name__ == '__main__':
    import sys
    let, acc, w, h, b = render_word()
    let, acc = crop_to_content(let, acc)
    im = Image.new('RGB', let.size, (10, 12, 16))
    im.paste((255, 200, 80), mask=let)
    im.paste((40, 224, 242), mask=acc)
    im = im.resize((im.width * 3, im.height * 3), Image.NEAREST)
    im.save(sys.argv[1])
    print(let.size)
