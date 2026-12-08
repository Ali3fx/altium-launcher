"""Names the exported function nearest below each offset in a PE DLL.
Usage: symbolize.py <dll> <hex offset>...   (offsets relative to the module base)"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]
opt = pe + 24; magic = struct.unpack_from('<H', d, opt)[0]
secs = [struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
def off(rva):
    for vs, va, rs, ro in secs:
        if va <= rva < va + max(vs, rs): return ro + rva - va
erva = struct.unpack_from('<I', d, opt + (112 if magic == 0x20b else 96))[0]
e = off(erva); nnames, afun, anames, aord = struct.unpack_from('<IIII', d, e+24)
syms = []
for i in range(nnames):
    n = off(struct.unpack_from('<I', d, off(anames)+4*i)[0]); name = d[n:d.index(b'\0', n)].decode()
    o = struct.unpack_from('<H', d, off(aord)+2*i)[0]
    syms.append((struct.unpack_from('<I', d, off(afun)+4*o)[0], name))
syms.sort()
for a in sys.argv[2:]:
    x = int(a, 16); below = [s for s in syms if s[0] <= x]
    print(f'+{x:#x}: {below[-1][1]}+{x-below[-1][0]:#x}' if below else f'+{x:#x}: ?')
