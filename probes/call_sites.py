"""Finds where a PE file calls an imported function and prints the instructions
just before each call, to read the constant arguments it passes.
Usage: call_sites.py <pe file> <dll fragment> <function> [instructions before]"""
import struct, subprocess, sys, re
path, dllw, fn = sys.argv[1], sys.argv[2].lower(), sys.argv[3]; before = int(sys.argv[4]) if len(sys.argv) > 4 else 22
d = open(path, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]
opt = pe + 24; base = struct.unpack_from('<Q', d, opt+24)[0]
secs = [(d[opt+optsz+i*40:opt+optsz+i*40+8].rstrip(b'\0').decode(),) + struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
def off(rva):
    for n, vs, va, rs, ro in secs:
        if va <= rva < va + max(vs, rs): return ro + rva - va
def cstr(o): return d[o:d.index(b'\0', o)].decode('latin1')
imp = struct.unpack_from('<I', d, opt+120)[0]; o = off(imp); slot = None
while True:
    ilt, _, _, name, iat = struct.unpack_from('<5I', d, o)
    if not name: break
    if dllw in cstr(off(name)).lower():
        t = off(ilt or iat); i = 0
        while True:
            v = struct.unpack_from('<Q', d, t + 8*i)[0]
            if not v: break
            if not v >> 63 and cstr(off(v & 0x7fffffff) + 2) == fn: slot = iat + 8*i
            i += 1
    o += 20
if slot is None: sys.exit('import not found')
text = next(s for s in secs if s[0] == '.text'); t_va, t_off, t_size = text[2], text[4], text[1]
sites = []
for m in re.finditer(rb'\xff[\x15\x25]', d[t_off:t_off+t_size]):       # call/jmp [rip+disp32]
    p = m.start(); rva = t_va + p
    if rva + 6 + struct.unpack_from('<i', d, t_off + p + 2)[0] == slot: sites.append(rva)
print(f'{fn}: IAT slot +{slot:#x}, {len(sites)} call site(s)')
for rva in sites[:4]:
    out = subprocess.run(['x86_64-w64-mingw32-objdump', '-d', '-M', 'intel', f'--start-address={base+rva-before*6:#x}',
                          f'--stop-address={base+rva+6:#x}', path], capture_output=True, text=True).stdout
    lines = [l.split('\t') for l in out.splitlines() if re.match(r'\s+[0-9a-f]+:\t', l)]
    print(f'-- call at +{rva:#x}')
    for l in lines[-before:]:
        if len(l) >= 3: print('   ', l[0].strip()[-9:], l[2][:70])
