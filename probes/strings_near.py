"""Shows the string constants a function refers to, to tell what it is doing.
For each offset (from the module base, as in a backtrace) it disassembles a
window before it and prints every rip-relative operand that points at text.
Usage: strings_near.py <pe file> <bytes before> <hex offset>..."""
import re, struct, subprocess, sys
path, before = sys.argv[1], int(sys.argv[2])
after = int(__import__('os').environ.get('AFTER', '16'))
d = open(path, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3c)[0]
nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]
opt = pe + 24; base = struct.unpack_from('<Q', d, opt+24)[0]
secs = [struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
def off(rva):
    for vs, va, rs, ro in secs:
        if va <= rva < va + max(vs, rs): return ro + rva - va
def text_at(va):
    o = off(va - base)
    if o is None: return None
    a = d[o:o+120].split(b'\0')[0]
    if len(a) >= 4 and all(32 <= c < 127 for c in a): return a.decode()
    w = d[o:o+240].decode('utf-16le', 'ignore').split('\0')[0]
    if len(w) >= 4 and all(32 <= ord(c) < 127 for c in w): return 'L"' + w + '"'
for a in sys.argv[3:]:
    rva = int(a, 16); start = base + rva - before
    out = subprocess.run(['x86_64-w64-mingw32-objdump', '-d', '-M', 'intel', f'--start-address={start:#x}',
                          f'--stop-address={base+rva+after:#x}', path], capture_output=True, text=True).stdout
    print(f'== +{rva:#x}')
    for line in out.splitlines():
        m = re.search(r'#\s*0x([0-9a-f]+)', line)
        if m:
            t = text_at(int(m.group(1), 16))
            if t: print('   ', line.split(':')[0].strip()[-8:], t[:100])
