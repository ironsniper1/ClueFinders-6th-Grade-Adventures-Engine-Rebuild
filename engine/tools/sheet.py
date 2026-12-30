"""Puts 8-bit BMPs side by side in one PNG: sheet.py out.png columns scale-divisor a.bmp b.bmp ... (no libraries needed)"""
import sys, struct, zlib
def bmp(p):
    d = open(p, 'rb').read()
    off = struct.unpack_from('<I', d, 10)[0]; hs = struct.unpack_from('<I', d, 14)[0]
    w, h = struct.unpack_from('<ii', d, 18); bpp = struct.unpack_from('<H', d, 28)[0]
    up = h > 0; h = abs(h); st = (w * bpp // 8 + 3) & ~3; rows = []
    pal = [bytes((d[14 + hs + i * 4 + 2], d[14 + hs + i * 4 + 1], d[14 + hs + i * 4])) for i in range(256)] if bpp == 8 else None
    for y in range(h):
        r = d[off + (h - 1 - y if up else y) * st:][:w * bpp // 8]
        rows.append([pal[c] for c in r] if pal else [bytes((r[i + 2], r[i + 1], r[i])) for i in range(0, len(r), bpp // 8)])
    return w, h, rows
out, cols, k = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
im = [bmp(p) for p in sys.argv[4:]]
W, H = im[0][0] // k, im[0][1] // k
lines = []
for r in range(0, len(im), cols):
    for y in range(H):
        l = b''
        for c in range(cols):
            l += b''.join(im[r + c][2][y * k][::k][:W]) if r + c < len(im) else bytes(W * 3)
            l += b'\xff\0\xff'
        lines.append(b'\0' + l)
    lines.append(b'\0' + b'\xff\0\xff' * ((W + 1) * cols))
def ch(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', (W + 1) * cols, len(lines), 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(b''.join(lines))) + ch(b'IEND', b''))
