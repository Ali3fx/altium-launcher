"""Summarises winedbg 'bt all' snapshots: for threads of X2.exe that were not waiting,
which modules were on the stack (innermost first)."""
import re, sys, collections
WAIT = re.compile(r'ZwWait|NtWait|ZwRemoveIoCompletion|NtRemoveIoCompletion|ZwDelayExecution|NtDelayExecution|'
                  r'NtUserGetMessage|NtUserMsgWait|NtUserWaitMessage|ZwWaitForAlert|ZwSignalAndWait|ZwReplyWaitReceive|NtUserPeekMessage')
import struct, bisect, os, glob
def exports(path):
    d = open(path, 'rb').read(); pe = struct.unpack_from('<I', d, 0x3c)[0]
    nsec, optsz = struct.unpack_from('<H', d, pe+6)[0], struct.unpack_from('<H', d, pe+20)[0]; opt = pe + 24
    secs = [struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
    def off(rva):
        for vs, va, rs, ro in secs:
            if va <= rva < va + max(vs, rs): return ro + rva - va
    e = off(struct.unpack_from('<I', d, opt+112)[0]); nfun, nnam, afun, anam, aord = struct.unpack_from('<IIIII', d, e+20)
    out = []
    for i in range(nnam):
        n = off(struct.unpack_from('<I', d, off(anam)+4*i)[0]); name = d[n:d.index(b'\0', n)].decode()
        out.append((struct.unpack_from('<I', d, off(afun)+4*struct.unpack_from('<H', d, off(aord)+2*i)[0])[0], name))
    return sorted(out)
dist = os.path.expanduser('~/altium-wine/dist/lib/wine/x86_64-windows/')
syms = {m: exports(dist + m + '.dll') for m in ('ntdll', 'win32u')}
def name(mod, offset):
    if mod not in syms: return ''
    ex = syms[mod]; i = bisect.bisect_right([r for r, _ in ex], offset) - 1
    return ex[i][1] if i >= 0 else ''
running = collections.Counter(); chains = collections.Counter(); leaf = collections.Counter(); total = 0; snaps = 0
for path in sys.argv[1:]:
    txt = open(path, errors='replace').read(); snaps += 1
    for b in re.split(r'\n(?=Backtracing for thread)', txt):
        head = b.split('\n')[0]
        if not re.search(r'x2\.exe', head, re.I): continue
        fr = re.findall(r'^\s*=?>?\s*\d+ (0x[0-9a-f]+) (?:in )?(\S+)(?: \(\+(0x[0-9a-f]+)\))?', b, flags=re.M)
        if not fr: continue
        total += 1
        addr, mod, off = fr[0]
        top = name(mod, int(off, 16)) if off else ''
        if WAIT.search(top): continue
        mods = []
        for a, m, o in fr:
            m = m if o else 'jit/unknown'
            if not mods or mods[-1] != m: mods.append(m)
        running[head.split(' in process')[0][-4:]] += 1
        leafname = f'{mod}!{top}' if top else (mod if off else 'jit/unknown')
        leaf[leafname] += 1
        chains[' < '.join(mods[:5])] += 1
print(f'{snaps} snapshots, {total} thread stacks, {sum(leaf.values())} of them running')
print('innermost frame of running threads:')
for k, v in leaf.most_common(14): print(f'  {v:3d}  {k}')
print('module chains (innermost first):')
for k, v in chains.most_common(16): print(f'  {v:3d}  {k[:150]}')
