"""Writes the first icon group of a Windows .exe as an .ico file.
Usage: extract_icon.py <exe> <out.ico>   (prints the image sizes it found)"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]
opt = pe + 24; magic = struct.unpack_from('<H', d, opt)[0]
secs = [struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
def off(rva):
    for vs, va, rs, ro in secs:
        if va <= rva < va + max(vs, rs): return ro + rva - va
    raise ValueError(hex(rva))
rsrc = off(struct.unpack_from('<I', d, opt + (112 if magic == 0x20b else 96) + 16)[0])
def entries(diroff):
    named, ids = struct.unpack_from('<HH', d, rsrc + diroff + 12)
    for i in range(named + ids):
        name, o = struct.unpack_from('<II', d, rsrc + diroff + 16 + 8*i)
        yield name, o
def leaf(o):                      # follow down to the first data entry
    while o & 0x80000000:
        o = next(entries(o & 0x7fffffff))[1]
    rva, size = struct.unpack_from('<II', d, rsrc + o)
    return d[off(rva):off(rva)+size]
types = dict(entries(0))
icons = {name: leaf(o) for name, o in entries(types[3] & 0x7fffffff)}        # RT_ICON by id
group = leaf(next(entries(types[14] & 0x7fffffff))[1])                        # first RT_GROUP_ICON
count = struct.unpack_from('<H', group, 4)[0]
out = bytearray(struct.pack('<HHH', 0, 1, count)); data = bytearray(); sizes = []
for i in range(count):
    w, h, colors, res, planes, bpp, size, ident = struct.unpack_from('<BBBBHHIH', group, 6 + 14*i)
    img = icons[ident]; sizes.append(f'{w or 256}px/{bpp}bit')
    out += struct.pack('<BBBBHHII', w, h, colors, res, planes, bpp, len(img), 6 + 16*count + len(data))
    data += img
open(sys.argv[2], 'wb').write(out + data)
print(count, 'images:', ' '.join(sizes))
