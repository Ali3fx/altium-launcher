"""Lists delay-loaded Windows functions that an app needs but this Wine lacks.

A missing one raises exception C06D007F ("procedure not found") the first time
the app calls it.   Usage: delay_imports.py <app dir> <wine x86_64-windows dir>
"""
import collections, os, struct, sys

def pe(path):
    d = open(path, 'rb').read()
    if d[:2] != b'MZ': return None
    o = struct.unpack_from('<I', d, 0x3c)[0]
    if d[o:o+4] != b'PE\0\0': return None
    nsec, optsz = struct.unpack_from('<H', d, o+6)[0], struct.unpack_from('<H', d, o+20)[0]
    opt = o + 24; magic = struct.unpack_from('<H', d, opt)[0]
    if magic != 0x20b: return None                      # 64-bit only
    secs = [struct.unpack_from('<IIII', d, opt+optsz+i*40+8) for i in range(nsec)]
    def off(rva):
        for vs, va, rs, ro in secs:
            if va <= rva < va + max(vs, rs): return ro + rva - va
    dirs = [struct.unpack_from('<II', d, opt+112+i*8) for i in range(16)]
    return d, off, dirs

def cstr(d, o): return d[o:d.index(b'\0', o)].decode('latin1')

def exports(path):
    p = pe(path)
    if not p: return None
    d, off, dirs = p
    if not dirs[0][0]: return set()
    e = off(dirs[0][0]); n, names = struct.unpack_from('<I', d, e+24)[0], struct.unpack_from('<I', d, e+32)[0]
    return {cstr(d, off(struct.unpack_from('<I', d, off(names)+4*i)[0])) for i in range(n)}

def delay_imports(path):
    p = pe(path)
    if not p: return
    d, off, dirs = p
    rva = dirs[13][0]
    if not rva: return
    o = off(rva)
    while o is not None:
        attrs, name, hmod, iat, int_, *_ = struct.unpack_from('<8I', d, o)
        if not name: break
        dll = cstr(d, off(name)).lower(); t = off(int_)
        while t is not None:
            v = struct.unpack_from('<Q', d, t)[0]
            if not v: break
            if not v >> 63: yield dll, cstr(d, off(v & 0x7fffffff) + 2)
            t += 8
        o += 32

app, wine = sys.argv[1], sys.argv[2]
cache, missing = {}, collections.defaultdict(set)
for dp, _, files in os.walk(app):
    for f in files:
        if not f.lower().endswith(('.exe', '.dll')): continue
        try:
            for dll, fn in delay_imports(os.path.join(dp, f)):
                if dll not in cache:
                    w = os.path.join(wine, dll)
                    cache[dll] = exports(w) if os.path.exists(w) else None
                if cache[dll] is None:
                    if not os.path.exists(os.path.join(dp, dll)) and not os.path.exists(os.path.join(app, dll)):
                        missing[(dll, '<whole DLL absent from Wine>')].add(f)
                elif fn not in cache[dll]:
                    missing[(dll, fn)].add(f)
        except Exception:
            pass
for (dll, fn), users in sorted(missing.items(), key=lambda kv: -len(kv[1])):
    print(f'{len(users):4d} modules  {dll}!{fn}   e.g. {sorted(users)[:3]}')
print('total missing:', len(missing))
