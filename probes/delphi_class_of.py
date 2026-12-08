"""Names the Delphi class whose virtual-method table points at the function
containing each address. Addresses are offsets from the module base, as a
debugger backtrace prints them (x2+0x1bad160 -> 1bad160).
Usage: delphi_class_of.py <delphi exe/dll> <hex offset>..."""
import struct, sys, re
d = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]
opt = pe + 24; base = struct.unpack_from('<Q', d, opt+24)[0]
secs = [(d[opt+optsz+i*40:opt+optsz+i*40+8].rstrip(b'\0').decode(),) + struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
def off(rva):
    for n, vs, va, rs, ro in secs:
        if va <= rva < va + max(vs, rs): return ro + rva - va
def q(o): return struct.unpack_from('<Q', d, o)[0]
text = next(s for s in secs if s[0] == '.text')
t_off, t_va, t_size = text[4], text[2], text[1]

def func_start(rva):
    o = off(rva)
    for back in range(0, 0x4000):          # previous "push rbp" that follows padding/ret
        p = o - back
        if d[p] == 0x55 and d[p-1] in (0xcc, 0xc3, 0x00, 0x90) and (rva - back) % 16 == 0: return rva - back
    return None

def classes_with(target_va):
    out = []; needle = struct.pack('<Q', target_va); pos = t_off
    while True:
        pos = d.find(needle, pos, t_off + t_size)
        if pos < 0: break
        slot_va = base + t_va + (pos - t_off)
        for k in range(0, 400):             # walk back to the VMT: vmtSelfPtr sits at VMT-176
            a = pos - 8*k - 176
            if a < t_off: break
            vmt_va = base + t_va + (a + 176 - t_off)
            if q(a) == vmt_va:
                name_va = q(a + 176 - 112); n = off(name_va - base)
                if n: out.append((d[n+1:n+1+d[n]].decode('latin1'), k))
                break
        pos += 8
    return out

for a in sys.argv[2:]:
    rva = int(a, 16); fs = func_start(rva)
    names = classes_with(base + fs) if fs else []
    print(f'+{rva:#x}: function at +{fs:#x}' if fs else f'+{rva:#x}: start not found', '->', ', '.join(f'{n} (vmt slot {k})' for n, k in names[:6]) or 'not a virtual method')
