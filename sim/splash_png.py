#!/usr/bin/env python
"""EA2OY fork - convert sim/out/splash_*.ppm to PNG (1x + 2x) and build the animation contact sheet."""
import glob
import os
import sys
from PIL import Image

d = sys.argv[1]
frames = []
for p in sorted(glob.glob(os.path.join(d, 'splash_*.ppm'))):
    im = Image.open(p).convert('RGB')
    base = p[:-4]
    im.save(base + '.png')
    im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(base + '_2x.png')
    if os.path.basename(base).startswith('splash_f') and os.path.basename(base)[8:].isdigit():
        frames.append(im)
    os.remove(p)
if frames:
    cols = 4
    rows = (len(frames) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * 324 + 4, rows * 244 + 4), (60, 60, 60))
    for i, f in enumerate(frames):
        sheet.paste(f, (4 + (i % cols) * 324, 4 + (i // cols) * 244))
    sheet.save(os.path.join(d, 'splash_anim_sheet.png'))
