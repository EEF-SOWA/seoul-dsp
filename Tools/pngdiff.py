#!/usr/bin/env python3
"""Compare two PNG renders of the SEOUL DSP editor and report where the
pixels differ. Used to prove that a design-token refactor did not change
anything it was not supposed to change.

Usage: pngdiff.py <before.png> <after.png> [--grid 40]
"""
import struct
import sys
import zlib
from collections import Counter


def read_png(path):
    data = open(path, 'rb').read()
    pos = 8
    idat = b''
    width = height = depth = colour_type = interlace = None
    while pos < len(data):
        length = struct.unpack('>I', data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        if kind == b'IHDR':
            width, height, depth, colour_type, _comp, _filt, interlace = \
                struct.unpack('>IIBBBBB', chunk[:13])
        elif kind == b'IDAT':
            idat += chunk
        pos += 12 + length

    # Palettes (type 3), tRNS, sub-8-bit depths and interlacing are decoded
    # as raw sample bytes below, not as rendered RGB, so comparing those files
    # here could report identical/diff against the wrong pixels. Refuse them
    # instead of producing a misleading verdict.
    if depth != 8 or colour_type not in (2, 6) or interlace != 0:
        sys.stderr.write(
            f"pngdiff: unsupported PNG {path} "
            f"(bit_depth={depth}, colour_type={colour_type}, interlace={interlace}); "
            "only 8-bit RGB/RGBA, non-interlaced files are compared faithfully\n")
        sys.exit(2)

    raw = zlib.decompress(idat)
    channels = {2: 3, 6: 4}[colour_type]
    stride = width * channels
    out = bytearray()
    prev = bytearray(stride)
    i = 0
    for _ in range(height):
        filt = raw[i]
        i += 1
        line = bytearray(raw[i:i + stride])
        i += stride
        if filt == 1:
            for x in range(channels, stride):
                line[x] = (line[x] + line[x - channels]) & 255
        elif filt == 2:
            for x in range(stride):
                line[x] = (line[x] + prev[x]) & 255
        elif filt == 3:
            for x in range(stride):
                a = line[x - channels] if x >= channels else 0
                line[x] = (line[x] + ((a + prev[x]) >> 1)) & 255
        elif filt == 4:
            for x in range(stride):
                a = line[x - channels] if x >= channels else 0
                b = prev[x]
                c = prev[x - channels] if x >= channels else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        out += line
        prev = line
    return width, height, channels, bytes(out)


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    before_path, after_path = sys.argv[1], sys.argv[2]
    grid = 40
    if '--grid' in sys.argv:
        grid = int(sys.argv[sys.argv.index('--grid') + 1])

    w1, h1, n1, a = read_png(before_path)
    w2, h2, n2, b = read_png(after_path)
    if (w1, h1) != (w2, h2):
        print(f"SIZE MISMATCH {w1}x{h1} vs {w2}x{h2}")
        return 1
    if n1 != n2:
        print(f"CHANNEL MISMATCH ({n1} vs {n2} channels); normalise both files to the same 8-bit RGB/RGBA PNG first")
        return 1

    diff = 0
    regions = Counter()
    rows = Counter()
    for y in range(h1):
        for x in range(w1):
            o = (y * w1 + x) * n1
            if a[o:o + n1] != b[o:o + n1]:
                diff += 1
                regions[(x // grid * grid, y // grid * grid)] += 1
                rows[y] += 1

    total = w1 * h1
    print(f"{before_path} vs {after_path}")
    print(f"size {w1}x{h1}, diff pixels {diff} ({diff * 100.0 / total:.3f}%)")
    if diff:
        print("top differing regions (x,y)->pixels:")
        for (x, y), count in regions.most_common(12):
            print(f"   ({x},{y}) {count}")
        print("rows with most differences:")
        for y, count in rows.most_common(6):
            print(f"   y={y} {count}")
    return 0 if diff == 0 else 3


if __name__ == '__main__':
    sys.exit(main())
