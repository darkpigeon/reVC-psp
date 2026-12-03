#!/usr/bin/env python3
# Checks a model converted for the PSP's GE (utils/pspconv/modelconv.cpp,
# format in vendor/librw/src/psp/pspmodel.h) against the original .dff:
# every chunk but the geometries unchanged; each converted geometry's
# struct, mesh list and GE copy (vertices decoded and compared with the PC
# arrays, indices, per-mesh ranges and vertex alpha).
#   usage: checkdff.py original.dff converted.dff   (prints a summary, exit 1 on a problem)
import math, struct, sys

NATIVE = 0x01000000
PRELIT, NORMALS, TEXTURED, TEXTURED2 = 0x08, 0x10, 0x04, 0x80
GU_TRIANGLES, GU_TRIANGLE_STRIP = 3, 4

def chunks(d, p, end):
    out = []
    while p + 12 <= end:
        t, s, v = struct.unpack_from('<III', d, p)
        if t == 0 and s == 0:
            break
        out.append((t, p + 12, s, v))
        p += 12 + s
    return out

def find(cs, t):
    for c in cs:
        if c[0] == t:
            return c
    return None

def geometries(d):
    res, rest = [], []
    for t, p, s, v in chunks(d, 0, len(d)):
        if t != 0x10:
            rest.append(d[p - 12:p + s]); continue
        for t2, p2, s2, v2 in chunks(d, p, p + s):
            if t2 != 0x1A:
                rest.append(d[p2 - 12:p2 + s2]); continue
            for t3, p3, s3, v3 in chunks(d, p2, p2 + s2):
                if t3 == 0x0F:
                    res.append((p3, s3))
                else:
                    rest.append(d[p3 - 12:p3 + s3])
    return res, rest

def read_pc(d, p, s):
    cs = chunks(d, p, p + s)
    st = find(cs, 1)
    flags, ntri, nv, nmt = struct.unpack_from('<IIII', d, st[1])
    ver = st[3]
    q = st[1] + 16 + (12 if ((ver >> 14 & 0x3FF00) + 0x30000 | (ver >> 16 & 0x3F)) < 0x34000 else 0)
    nts = (flags >> 16) & 0xFF or (2 if flags & TEXTURED2 else 1 if flags & TEXTURED else 0)
    g = {'flags': flags, 'nv': nv, 'ntri': ntri, 'nmt': nmt, 'nts': nts}
    if not flags & NATIVE:
        if flags & PRELIT:
            g['col'] = [d[q + 4 * i:q + 4 * i + 4] for i in range(nv)]; q += 4 * nv
        g['uv'] = [struct.unpack_from('<ff', d, q + 8 * i) for i in range(nv)] if nts else None
        q += 8 * nv * nts + 8 * ntri
    g['spheres'] = []
    for m in range(nmt):
        g['spheres'].append(d[q:q + 16])
        hv, hn = struct.unpack_from('<II', d, q + 16); q += 24
        if hv:
            if m == 0: g['pos'] = [struct.unpack_from('<fff', d, q + 12 * i) for i in range(nv)]
            q += 12 * nv
        if hn:
            if m == 0: g['nrm'] = [struct.unpack_from('<fff', d, q + 12 * i) for i in range(nv)]
            q += 12 * nv
    g['matlist'] = d[find(cs, 8)[1] - 12:find(cs, 8)[1] + find(cs, 8)[2]]
    ext = find(cs, 3)
    g['ext'] = chunks(d, ext[1], ext[1] + ext[2])
    bm = find(g['ext'], 0x50E)
    mflags, nmesh, tot = struct.unpack_from('<III', d, bm[1])
    q, meshes = bm[1] + 12, []
    for i in range(nmesh):
        ni, mi = struct.unpack_from('<II', d, q); q += 8
        if not flags & NATIVE:
            idx = list(struct.unpack_from('<%dI' % ni, d, q)); q += 4 * ni
        else:
            idx = None
        meshes.append((ni, mi, idx))
    g['mesh'] = (mflags, nmesh, tot, meshes)
    return g

def main(orig_path, conv_path):
    a, b = open(orig_path, 'rb').read(), open(conv_path, 'rb').read()
    ga, ra = geometries(a)
    gb, rb = geometries(b)
    bad = []
    def expect(c, w):
        if not c: bad.append(w)
    expect(ra == rb, 'chunks other than the geometries changed')
    expect(len(ga) == len(gb), 'geometry count %d -> %d' % (len(ga), len(gb)))
    conv = kept = 0
    for gi, ((pa, sa), (pb, sb)) in enumerate(zip(ga, gb)):
        A, B = read_pc(a, pa, sa), read_pc(b, pb, sb)
        if not B['flags'] & NATIVE:
            expect(a[pa:pa + sa] == b[pb:pb + sb], 'geometry %d kept but changed' % gi)
            kept += 1; continue
        conv += 1
        w = 'geometry %d: ' % gi
        expect(B['flags'] == A['flags'] | NATIVE and B['nv'] == A['nv'] and B['nmt'] == A['nmt'], w + 'struct counts/flags')
        expect(B['spheres'] == A['spheres'], w + 'bounding spheres')
        expect(B['matlist'] == A['matlist'], w + 'material list changed')
        other_a = [a[p - 12:p + s] for t, p, s, v in A['ext'] if t not in (0x50E, 0x253F2F9)]
        other_b = [b[p - 12:p + s] for t, p, s, v in B['ext'] if t not in (0x50E, 0x510)]
        expect(other_a == other_b, w + 'other extension chunks changed')
        ma, mb = A['mesh'], B['mesh']
        expect(ma[:3] == mb[:3] and [(n, m) for n, m, _ in ma[3]] == [(n, m) for n, m, _ in mb[3]], w + 'mesh list')
        nd = find(B['ext'], 0x510)
        st = chunks(b, nd[1], nd[1] + nd[2])[0]
        q = st[1]
        plat, ver = struct.unpack_from('<II', b, q); q += 8
        prim, vtype, stride, nv, ni, nm = struct.unpack_from('<6I', b, q); q += 24
        offUV, offCol, offNrm, offPos, cpos, cuv = struct.unpack_from('<4b2B', b, q); q += 8
        step, cx, cy, cz, uo0, uo1, ur0, ur1 = struct.unpack_from('<8f', b, q); q += 32
        expect(plat == 10 and ver == 1, w + 'platform/version')
        expect(prim == (GU_TRIANGLE_STRIP if ma[0] == 1 else GU_TRIANGLES), w + 'primitive type')
        expect(nv == A['nv'] and ni == ma[2] and nm == ma[1], w + 'native counts')
        meshes = [struct.unpack_from('<6I', b, q + 24 * i) for i in range(nm)]; q += 24 * nm
        idx = list(struct.unpack_from('<%dH' % ni, b, q)); q += (ni * 2 + 3) // 4 * 4
        verts = b[q:q + nv * stride]
        expect(len(verts) == nv * stride and q + nv * stride == st[1] + st[2], w + 'sizes')
        off = 0
        for i, (mat, mn, mcount, mni, mio, valpha) in enumerate(meshes):
            orig = ma[3][i][2]
            expect(mat == ma[3][i][1] and mni == len(orig) and mio == off, w + 'mesh %d info' % i)
            expect(idx[mio:mio + mni] == orig, w + 'mesh %d indices' % i)
            if orig:
                expect(mn == min(orig) and mcount == max(orig) - min(orig) + 1, w + 'mesh %d range' % i)
                if 'col' in A:
                    va = any(A['col'][mn + j][3] != 255 for j in range(mcount))
                    expect(bool(valpha) == va, w + 'mesh %d vertex alpha' % i)
            off += mni
        # layout: what the GE reads
        expect((vtype & (3 << 7)) == ((2 if cpos else 3) << 7), w + 'position format bits')
        expect(not cpos or not (A['flags'] & NORMALS), w + 'compact positions with normals')
        worst = [0, 0, 0, 0]
        for i in range(nv):
            v = verts[i * stride:(i + 1) * stride]
            if cpos:
                p = [c + qv * step for c, qv in zip((cx, cy, cz), struct.unpack_from('<3h', v, offPos))]
                tol = step * 0.5001 + 1e-6
            else:
                p = struct.unpack_from('<3f', v, offPos); tol = 0
            e = max(abs(x - y) for x, y in zip(p, A['pos'][i]))
            worst[0] = max(worst[0], e)
            expect(e <= tol, w + 'vertex %d position off by %g' % (i, e))
            if offUV >= 0:
                if cuv:
                    qu, qv = struct.unpack_from('<2H', v, offUV)
                    uv = (uo0 + qu / 32767.0 * ur0, uo1 + qv / 32767.0 * ur1)
                    tu = max(ur0, ur1) / 32767.0 * 0.5001 + 1e-6
                else:
                    uv = struct.unpack_from('<2f', v, offUV); tu = 0
                e = max(abs(uv[0] - A['uv'][i][0]), abs(uv[1] - A['uv'][i][1]))
                worst[1] = max(worst[1], e)
                expect(e <= tu, w + 'vertex %d UV off by %g' % (i, e))
            if offCol >= 0:
                expect(v[offCol:offCol + 4] == A['col'][i], w + 'vertex %d colour' % i)
            if offNrm >= 0:
                n = struct.unpack_from('<3b', v, offNrm)
                e = max(abs(qn - f * 127) for qn, f in zip(n, A['nrm'][i]))
                worst[2] = max(worst[2], e)
                expect(e < 1.0001, w + 'vertex %d normal' % i)
        if len(bad) > 20:
            break
    print('%s: %d -> %d bytes (%d%%), %d geometries converted, %d kept%s' % (
        conv_path.split('/')[-1], len(a), len(b), 100 * len(b) // max(len(a), 1), conv, kept,
        '' if bad else ', all checks passed'))
    for x in bad[:20]:
        print('  FAIL ' + x)
    return 1 if bad else 0

sys.exit(main(sys.argv[1], sys.argv[2]))
