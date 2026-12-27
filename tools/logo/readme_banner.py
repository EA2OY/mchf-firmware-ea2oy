"""README banner (docs/img/banner.gif): FENIX lockup + PC-simulator screens cycling in a frame.
Run from the repository root:  python tools/logo/readme_banner.py"""
import math
import random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H, HOLD, FADE, MS = 1200, 460, 10, 3, 190
SCREENS = ["pantalla_principal", "ft8", "analizador_roe", "panel_aguja", "panel_relieve", "nocturno_rojo"]
F = "C:/Windows/Fonts/segoeui%s.ttf"

def base():
    im = Image.new("RGB", (W, H), (8, 8, 16))
    glow = Image.new("RGB", (W, H), (0, 0, 0))
    ImageDraw.Draw(glow).ellipse((70, -60, 550, 330), fill=(105, 38, 8))
    glow = glow.filter(ImageFilter.GaussianBlur(90))
    return Image.composite(Image.new("RGB", (W, H), (92, 30, 8)), im, glow.convert("L").point(lambda v: min(255, int(v * 2.6))))

def bars(im, n, i):
    d = ImageDraw.Draw(im, "RGBA")
    rnd = random.Random(7)
    for k in range(W // 10):
        c = math.exp(-((k - 30) / 9) ** 2) + .7 * math.exp(-((k - 78) / 4) ** 2) + .5 * math.exp(-((k - 104) / 3) ** 2)
        p, s = rnd.random() * 6.28, rnd.choice((1, 2, 3))
        h = 8 + 44 * c * (.75 + .25 * math.sin(p + 6.283 * s * i / n)) + 5 * math.sin(p * 3 + 6.283 * s * i / n)
        d.rectangle((k * 10 + 1, H - h, k * 10 + 7, H), fill=(43, 224, 242, 95))

def main():
    bg = base()
    bird = Image.open("docs/brand/fenix_logo_512.png").convert("RGBA").resize((232, 232), Image.LANCZOS)
    word = Image.open("docs/brand/fenix_wordmark.png").convert("RGBA")
    word = word.resize((330, 330 * word.height // word.width), Image.LANCZOS)
    cx = 310
    bg.paste(bird, (cx - 116, 22), bird)
    bg.paste(word, (cx - 165, 246), word)
    d = ImageDraw.Draw(bg)
    d.text((cx, 356), "segunda vida para tu mcHF", font=ImageFont.truetype(F % "b", 27), fill=(255, 244, 196), anchor="mm")
    d.text((cx, 390), "a second life for your mcHF", font=ImageFont.truetype(F % "", 19), fill=(150, 200, 208), anchor="mm")
    x, y, sw, sh = 640, 34, 480, 360
    d.rounded_rectangle((x - 16, y - 16, x + sw + 16, y + sh + 16), 20, fill=(26, 28, 34), outline=(255, 120, 30), width=2)
    scr = [Image.open("docs/img/%s.png" % s).convert("RGB").resize((sw, sh), Image.LANCZOS) for s in SCREENS]
    n = len(scr) * (HOLD + FADE)
    fr = []
    for i in range(n):
        s, k = divmod(i, HOLD + FADE)
        a = scr[s]
        if k >= HOLD:
            a = Image.blend(a, scr[(s + 1) % len(scr)], (k - HOLD + 1) / (FADE + 1))
        f = bg.copy()
        bars(f, n, i)
        f.paste(a, (x, y))
        fr.append(f)
    pal = Image.new("RGB", (W, H * len(scr)))
    for s in range(len(scr)):
        pal.paste(fr[s * (HOLD + FADE)], (0, H * s))
    pal = pal.quantize(255, method=Image.MEDIANCUT)
    q = [f.quantize(palette=pal, dither=Image.NONE) for f in fr]
    q[0].save("docs/img/banner.gif", save_all=True, append_images=q[1:], duration=MS, loop=0, optimize=True, disposal=1)

main()
