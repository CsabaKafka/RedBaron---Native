"""Fasst PNGs aus --export-images oder --render-model zu Kontaktboegen zusammen (nur Pruefhilfe).

Aufruf: python kontaktbogen.py <Ziel.png> <Breite> <Hoehe> <Verkleinerung> <Datei.png> ...
Versteht nur die 8-Bit-Paletten-PNGs dieses Programms.
"""
import struct
import sys
import zlib


def read(fn):
    d = open(fn, "rb").read()
    p, idat, pal = 8, b"", b""
    while p < len(d):
        n, t = struct.unpack(">I4s", d[p:p + 8])
        b = d[p + 8:p + 8 + n]
        if t == b"IHDR":
            w, h = struct.unpack(">II", b[:8])
        if t == b"PLTE":
            pal = b
        if t == b"IDAT":
            idat += b
        p += 12 + n
    raw = zlib.decompress(idat)
    rgb = [pal[3 * i:3 * i + 3] for i in range(256)]
    return w, h, [raw[y * (w + 1) + 1:(y + 1) * (w + 1)] for y in range(h)], rgb


def write(fn, w, h, buf):
    def c(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    rows = b"".join(b"\0" + bytes(buf[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    open(fn, "wb").write(b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                         + c(b"IDAT", zlib.compress(rows)) + c(b"IEND", b""))


def main():
    out, W, H, k = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
    buf = bytearray(b"\x40\x40\x60" * (W * H))
    x = y = row = lost = 0
    for fn in sys.argv[5:]:
        w, h, px, rgb = read(fn)
        w2, h2 = (w + k - 1) // k, (h + k - 1) // k
        if x and x + w2 > W:
            x, y, row = 0, y + row + 4, 0
        if y + h2 > H or w2 > W:
            lost += 1
            continue
        for j in range(h2):
            a = ((y + j) * W + x) * 3
            buf[a:a + w2 * 3] = b"".join(rgb[c] for c in px[j * k][::k])
        x += w2 + 4
        row = max(row, h2)
    write(out, W, H, buf)
    print("fertig", "nicht dargestellt:", lost)


main()
