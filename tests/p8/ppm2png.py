"""Tiny PPM(P6) -> PNG converter, python stdlib only. Usage: python -I ppm2png.py DIR_OR_FILES..."""
import os, struct, sys, zlib


def read_ppm(path):
    with open(path, 'rb') as f:
        data = f.read()
    parts = []
    pos = 0
    while len(parts) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b'#':
            while data[pos:pos + 1] != b'\n':
                pos += 1
            continue
        s = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        parts.append(data[s:pos])
    pos += 1
    assert parts[0] == b'P6'
    w, h = int(parts[1]), int(parts[2])
    return w, h, data[pos:pos + w * h * 3]


def write_png(path, w, h, rgb):
    raw = b''.join(b'\x00' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)

    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


def main(args):
    files = []
    for a in args or ['out']:
        if os.path.isdir(a):
            files += [os.path.join(a, n) for n in sorted(os.listdir(a)) if n.endswith('.ppm')]
        else:
            files.append(a)
    for p in files:
        w, h, rgb = read_ppm(p)
        write_png(p[:-4] + '.png', w, h, rgb)
        print('wrote', p[:-4] + '.png')


if __name__ == '__main__':
    main(sys.argv[1:])
