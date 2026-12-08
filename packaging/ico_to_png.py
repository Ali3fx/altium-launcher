"""Writes the largest image of an .ico file as a PNG (handles PNG and 24/32-bit bitmap entries).
Usage: ico_to_png.py <in.ico> <out.png>"""
import struct, sys, zlib
d = open(sys.argv[1], 'rb').read()
count = struct.unpack_from('<H', d, 4)[0]
best = None
for i in range(count):
    w, h, _, _, _, bpp, size, offset = struct.unpack_from('<BBBBHHII', d, 6 + 16*i)
    img = d[offset:offset+size]; w = w or 256
    is_png = img[:8] == b'\x89PNG\r\n\x1a\n'
    if not is_png:
        bpp = struct.unpack_from('<H', img, 14)[0]
    key = (w, bpp, is_png)
    if best is None or key > best[0]: best = (key, img, is_png)
(w, bpp, is_png), img, _ = best
print(f'using {w}px, {bpp}-bit, {"PNG" if is_png else "bitmap"}')
if is_png:
    open(sys.argv[2], 'wb').write(img); sys.exit()
hdr = struct.unpack_from('<I', img, 0)[0]
width, height2 = struct.unpack_from('<ii', img, 4); height = height2 // 2
pix = hdr; stride = ((width * bpp + 31) // 32) * 4
mask = pix + stride * height; mstride = ((width + 31) // 32) * 4
rows = []
for y in range(height):
    src = pix + (height - 1 - y) * stride; m = mask + (height - 1 - y) * mstride
    row = bytearray([0])
    for x in range(width):
        if bpp == 32:
            b, g, r, a = img[src+4*x:src+4*x+4]
        else:
            b, g, r = img[src+3*x:src+3*x+3]
            a = 0 if (img[m + x//8] >> (7 - x%8)) & 1 else 255
        row += bytes((r, g, b, a))
    rows.append(bytes(row))
def chunk(t, c): return struct.pack('>I', len(c)) + t + c + struct.pack('>I', zlib.crc32(t + c))
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) \
    + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')
open(sys.argv[2], 'wb').write(png)
