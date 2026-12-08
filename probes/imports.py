"""Lists the functions a PE file imports from the named DLLs (all DLLs if none given).
Usage: imports.py <pe file> [dll name fragment]..."""
import struct, sys
d = open(sys.argv[1], 'rb').read(); want = [w.lower() for w in sys.argv[2:]]
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]
opt = pe + 24; pe64 = struct.unpack_from('<H', d, opt)[0] == 0x20b
secs = [struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
def off(rva):
    for vs, va, rs, ro in secs:
        if va <= rva < va + max(vs, rs): return ro + rva - va
def cstr(o): return d[o:d.index(b'\0', o)].decode('latin1')
imp = struct.unpack_from('<I', d, opt + (120 if pe64 else 104))[0]; o = off(imp)
while True:
    ilt, _, _, name, iat = struct.unpack_from('<5I', d, o)
    if not name: break
    dll = cstr(off(name)); t = off(ilt or iat); fns = []
    while True:
        v = struct.unpack_from('<Q' if pe64 else '<I', d, t)[0]
        if not v: break
        fns.append(f'#{v & 0xffff}' if v >> (63 if pe64 else 31) else cstr(off(v & 0x7fffffff) + 2))
        t += 8 if pe64 else 4
    if not want or any(w in dll.lower() for w in want): print(f'{dll}: ' + ' '.join(sorted(fns)))
    o += 20
