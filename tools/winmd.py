# winmd.py <file.winmd> [type-name-substring ...]: lists the types of a Windows Runtime metadata file: for each
# interface its IID and methods in vtable order (after the 6 IInspectable slots), for each runtimeclass its interfaces
# and the default one, and for delegates the Invoke signature (parameter names). Read-only; used to write the COM
# calls of WXR's own hosts by hand (src\msa\ui) without a WinRT projection.
import sys, struct

data = open(sys.argv[1], 'rb').read()
filt = [a.lower() for a in sys.argv[2:]]
pe = struct.unpack_from('<I', data, 0x3C)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
opt = pe + 24
magic = struct.unpack_from('<H', data, opt)[0]
dd = opt + (112 if magic == 0x20b else 96)
secs = []
for i in range(nsec):
    s = pe + 24 + optsz + i * 40
    vs, va, rs, ra = struct.unpack_from('<IIII', data, s + 8)
    secs.append((va, max(vs, rs), ra))
def r2o(rva):
    for va, sz, ra in secs:
        if va <= rva < va + sz:
            return rva - va + ra
clr = struct.unpack_from('<I', data, dd + 14 * 8)[0]
cor = r2o(clr)
mdrva = struct.unpack_from('<I', data, cor + 8)[0]
md = r2o(mdrva)
assert data[md:md + 4] == b'BSJB'
vl = struct.unpack_from('<I', data, md + 12)[0]
ns = struct.unpack_from('<H', data, md + 16 + vl + 2)[0]
p = md + 16 + vl + 4
streams = {}
for i in range(ns):
    off, sz = struct.unpack_from('<II', data, p)
    p += 8
    e = data.index(b'\0', p)
    name = data[p:e].decode()
    p = (e + 4) & ~3
    streams[name] = (md + off, sz)
tb, tsz = streams['#~']
strs = streams['#Strings'][0]
blobs = streams['#Blob'][0]
def S(i):
    o = strs + i
    return data[o:data.index(b'\0', o)].decode('utf-8', 'replace')
def blob(i):
    o = blobs + i
    b0 = data[o]
    if b0 & 0x80 == 0: n, o = b0, o + 1
    elif b0 & 0xC0 == 0x80: n, o = ((b0 & 0x3F) << 8) | data[o + 1], o + 2
    else: n, o = ((b0 & 0x1F) << 24) | (data[o + 1] << 16) | (data[o + 2] << 8) | data[o + 3], o + 4
    return data[o:o + n]
heap = data[tb + 6]
valid = struct.unpack_from('<Q', data, tb + 8)[0]
rows = {}
q = tb + 24
for t in range(64):
    if valid >> t & 1:
        rows[t] = struct.unpack_from('<I', data, q)[0]
        q += 4
def hs(bit): return 4 if heap & bit else 2
SS, GS, BS = hs(1), hs(2), hs(4)
def idx(*tabs):
    m = max(rows.get(t, 0) for t in tabs)
    return 4 if m >= 65536 else 2
def coded(tabs):
    bits = (len(tabs) - 1).bit_length()
    m = max(rows.get(t, 0) for t in tabs if t is not None)
    return 4 if m >= (1 << (16 - bits)) else 2
TDOR = coded([2, 1, 27]); HC = coded([4, 8, 23]); HCA = coded([6, 4, 1, 2, 8, 9, 10, 0, 14, 23, 20, 17, 26, 27, 32, 35, 38, 39, 40, 42, 44, 43])
MDOR = coded([6, 10]); CAT = coded([None, None, 6, 10, None])
RS = coded([0, 26, 1, 2]); MRP = coded([2, 1, 26, 6, 27]); TOM = coded([2, 6]); IMPL = coded([38, 35, 39]); HS = coded([2, 6, 8]); MF = coded([4, 8]); RESOL = coded([0, 26, 35, 1])
def I(t): return idx(t)
schema = {
    0: [2, SS, GS, GS, GS], 1: [RS, SS, SS], 2: [4, SS, SS, TDOR, I(4), I(6)], 3: [I(4)], 4: [2, SS, BS], 5: [I(6)],
    6: [4, 2, 2, SS, BS, I(8)], 7: [I(8)], 8: [2, 2, SS], 9: [I(2), TDOR], 10: [MRP, SS, BS], 11: [2, 2, HC, BS],
    12: [HCA, CAT, BS], 13: [MF, BS], 14: [2, HS, BS], 15: [2, 4, I(2)], 16: [4, I(4)], 17: [BS], 18: [I(2), I(20)], 19: [I(20)],
    20: [2, SS, TDOR], 21: [I(2), I(23)], 22: [I(23)], 23: [2, SS, BS], 24: [2, I(6), TOM], 25: [I(2), MDOR, MDOR], 26: [SS],
    27: [BS], 28: [2, MF, SS, I(26)], 29: [4, I(4)], 30: [4, 4], 31: [4], 32: [4, 2, 2, 2, 2, 4, BS, SS, SS], 33: [4], 34: [4, 4, 4],
    35: [2, 2, 2, 2, 4, BS, SS, SS, BS], 36: [4, I(35)], 37: [4, 4, 4, I(35)], 38: [4, SS, BS], 39: [4, 4, SS, SS, IMPL],
    40: [4, 4, SS, IMPL], 41: [I(2), I(2)], 42: [2, 2, TOM, SS], 43: [MDOR, BS], 44: [I(2), TDOR],
}
tabs_off = {}
for t in range(64):
    if t in rows:
        tabs_off[t] = q
        q += rows[t] * sum(schema[t])
def row(t, i):
    o = tabs_off[t] + (i - 1) * sum(schema[t])
    out = []
    for w in schema[t]:
        out.append(int.from_bytes(data[o:o + w], 'little'))
        o += w
    return out
def tdor(v):
    t = [2, 1, 27][v & 3]; i = v >> 2
    if t == 2:
        r = row(2, i); return S(r[2]) + '.' + S(r[1]) if S(r[2]) else S(r[1])
    if t == 1:
        r = row(1, i); return S(r[2]) + '.' + S(r[1])
    return '?'
# custom attributes: GuidAttribute on TypeDef
guids = {}
for i in range(1, rows.get(12, 0) + 1):
    parent, typ, val = row(12, i)
    if parent & 31 != 3: continue
    td = parent >> 5
    tt, ti = typ & 7, typ >> 3
    if tt == 3:
        mr = row(10, ti)
        cls = mr[0] >> 3
        r = row(1, cls)
        if S(r[1]) == 'GuidAttribute':
            b = blob(val)
            g = b[2:18]
            guids[td] = '{%08X-%04X-%04X-%02X%02X-%s}' % (struct.unpack_from('<IHH', g) + (g[8], g[9], g[10:16].hex().upper()))
def typesig(b, p):
    t = b[p]; p += 1
    names = {1: 'void', 2: 'bool', 3: 'char', 4: 'i1', 5: 'u1', 6: 'i2', 7: 'u2', 8: 'i4', 9: 'u4', 10: 'i8', 11: 'u8', 12: 'f4', 13: 'f8', 14: 'HSTRING', 0x1c: 'object'}
    if t in names: return names[t], p
    if t in (0x11, 0x12):
        v, p = cint(b, p); return tdor(v), p
    if t == 0x15:
        g, p = typesig(b, p); n = b[p]; p += 1; a = []
        for _ in range(n):
            x, p = typesig(b, p); a.append(x)
        return g + '<' + ','.join(a) + '>', p
    if t == 0x1d:
        x, p = typesig(b, p); return x + '[]', p
    if t == 0x10:
        x, p = typesig(b, p); return x + '&', p
    if t == 0x0f:
        x, p = typesig(b, p); return x + '*', p
    if t == 0x13:
        return '!%d' % b[p], p + 1
    return '?%02x' % t, p
def cint(b, p):
    c = b[p]
    if c & 0x80 == 0: return c, p + 1
    if c & 0xC0 == 0x80: return ((c & 0x3F) << 8) | b[p + 1], p + 2
    return ((c & 0x1F) << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3], p + 4
def msig(b):
    p = 1
    if b[0] & 0x10: p += 1
    n, p = cint(b, p)
    ret, p = typesig(b, p)
    a = []
    for _ in range(n):
        x, p = typesig(b, p); a.append(x)
    return ret, a
nT = rows[2]
for i in range(1, nT + 1):
    r = row(2, i)
    flags, name, nsp, ext, fl, ml = r
    full = (S(nsp) + '.' if S(nsp) else '') + S(name)
    if filt and not any(f in full.lower() for f in filt): continue
    mend = row(2, i + 1)[5] if i < nT else rows[6] + 1
    iface = flags & 0x20
    kind = 'interface' if iface else ('delegate' if tdor(ext) == 'System.MulticastDelegate' else 'class' if tdor(ext) == 'System.Object' else 'struct/enum')
    print('%s %s %s' % (kind, full, guids.get(i, '')))
    for k in range(i if False else 1, 0): pass
    if kind == 'class':
        for j in range(1, rows.get(9, 0) + 1):
            c, it = row(9, j)
            if c == i: print('    implements', tdor(it))
    for m in range(ml, mend):
        mr = row(6, m)
        ret, a = msig(blob(mr[4]))
        pn = []
        pe_ = row(6, m + 1)[5] if m < rows[6] else rows[8] + 1
        for pi in range(mr[5], pe_):
            if pi <= rows[8]:
                prr = row(8, pi)
                if prr[1] != 0: pn.append(S(prr[2]))
        if kind == 'interface' or kind == 'delegate' or 1:
            print('    %s %s(%s)' % (ret, S(mr[3]), ', '.join('%s %s' % (x, pn[k] if k < len(pn) else '') for k, x in enumerate(a))))
