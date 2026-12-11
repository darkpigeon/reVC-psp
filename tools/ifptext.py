#!/usr/bin/env python3
"""IFP (GTA III / Vice City "ANPK" animations) to text and back.

    ifptext.py totext  ped.ifp  ped.txt
    ifptext.py toifp   ped.txt  ped.ifp

A file turned into text and back comes out byte for byte the same: the
text keeps whatever the binary had (section sizes that don't follow the
usual rule, bytes after a name's end, data after the last animation),
but only where it differs from the usual, so a plain file reads plainly.

The binary, as CAnimManager::LoadAnimFile reads it (little endian; a
section is a 4 byte ident and a 32 bit size; names end with a 0 byte and
INFO / NAME / ANIM data is padded to 4 bytes):

    ANPK                          size: the rest of the file
      INFO  int32 animations, block name
      per animation:
        NAME  animation name
        DGAN                      size: its INFO and objects
          INFO  int32 objects, a name (usually empty)
          per object (a bone):
            CPAN                  size: its ANIM and key frames
              ANIM  char name[28], int32 frames, unknown, next, bone id
              KR00 | KRT0 | KRTS  frames x key frame (none if 0 frames)

Key frames, floats: KR00 rotation (x y z w) and time; KRT0 adds a
translation (x y z) before the time; KRTS adds a scale (x y z) after the
translation. Time is absolute, in seconds. Rotations are stored as the
game's inverse (the loader inverts them); the text keeps them as in the
file. In the text the time comes first on each line.

The text, one item per line ('#' starts a comment; names in quotes):

    IFP ANPK
    BLOCK "ped"
    ANIMATION "walk_civi"
      INFO ""
      OBJECT "Bip01" unknown 0 next 1 bone 0
        KRT0 3
        # time  rot x y z w  trans x y z
        0   0 0 0 1   0 0 1.1
        ...

The counts (animations, objects, key frames) come from what's listed;
the number after KR00 / KRT0 / KRTS is checked against the lines.

Optional words, written only where the file differs from the usual:
"size N" (that section's size field), "tail HEX" (the bytes after a
name's text up to the end of its padded field, usually a 0 byte and
zeros), "dgan N" / "cpan N" (those sections' sizes), "ints A B ... ;"
(an ANIM with other than 4 numbers after the name, the frame count
left out), "ANPKSIZE N" and "TRAILING HEX" (bytes after the last
animation). A number written 0x... is a float's exact 32 bits.
"""
import shlex, struct, sys

STRIDE = {'KR00': 20, 'KRT0': 32, 'KRTS': 44}
COLUMNS = {'KR00': 'time  rot x y z w',
           'KRT0': 'time  rot x y z w  trans x y z',
           'KRTS': 'time  rot x y z w  trans x y z  scale x y z'}


def r4(n):
    return (n + 3) & ~3


def enc(s):
    return s.encode('latin-1')


class Reader:
    def __init__(self, data):
        self.d, self.p = data, 0

    def take(self, n):
        if self.p + n > len(self.d):
            raise ValueError('file ends too early (at byte %d, %d more wanted)' % (self.p, n))
        b = self.d[self.p:self.p + n]
        self.p += n
        return b

    def header(self, want=None):
        ident, size = struct.unpack('<4sI', self.take(8))
        ident = ident.decode('latin-1')
        if want and ident != want:
            raise ValueError('expected %s at byte %d, found %r' % (want, self.p - 8, ident))
        return ident, size


def split_name(field):
    """a name field: its text and the bytes after it"""
    end = field.find(b'\0')
    if end < 0:
        end = len(field)
    return field[:end].decode('latin-1'), field[end:]


def usual_tail(name, length):
    """what usually follows a name in a field of this length: its 0 byte and zeros"""
    return b'\0' * max(0, length - len(enc(name)))


# --- floats: the shortest text that gives back the same 32 bits

def ftext(b):
    v = struct.unpack('<f', b)[0]
    if v == v and abs(v) != float('inf'):
        for p in range(1, 10):
            s = '%.*g' % (p, v)
            if struct.pack('<f', float(s)) == b:
                return s
    return '0x%08x' % struct.unpack('<I', b)[0]


def fbin(s):
    if s.lower().startswith('0x'):
        return struct.pack('<I', int(s, 16))
    return struct.pack('<f', float(s))


def quote(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def name_words(name, size, tail, base, field_len):
    """the optional words of a name section: size (usual: base + text + 0
    byte) and tail (usual: 0 byte and zeros to the field's end)"""
    w = []
    if size != base + len(enc(name)) + 1:
        w += ['size', str(size)]
    if tail != usual_tail(name, field_len):
        w += ['tail', tail.hex()]
    return w


# --- binary to text

def totext(data):
    r = Reader(data)
    out = ['# GTA III / Vice City animations (IFP, ANPK): "ifptext.py toifp" turns this back',
           'IFP ANPK']
    _, anpk_size = r.header('ANPK')

    _, size = r.header('INFO')
    field = r.take(r4(size))
    if len(field) < 4:
        raise ValueError('block INFO too short')
    nanims = struct.unpack('<i', field[:4])[0]
    name, tail = split_name(field[4:])
    out.append(' '.join(['BLOCK', quote(name)] + name_words(name, size, tail, 4, len(field) - 4)))
    out.append('# %d animations' % nanims)

    for a in range(nanims):
        _, size = r.header('NAME')
        field = r.take(r4(size))
        aname, tail = split_name(field)
        anim_line = ['ANIMATION', quote(aname)] + name_words(aname, size, tail, 0, len(field))

        dgan_at = r.p
        _, dgan_size = r.header('DGAN')
        _, size = r.header('INFO')
        field = r.take(r4(size))
        if len(field) < 4:
            raise ValueError('animation %s: INFO too short' % aname)
        nobjs = struct.unpack('<i', field[:4])[0]
        iname, itail = split_name(field[4:])
        body = ['  ' + ' '.join(['INFO', quote(iname)] + name_words(iname, size, itail, 4, len(field) - 4))]

        for o in range(nobjs):
            cpan_at = r.p
            _, cpan_size = r.header('CPAN')
            _, asize = r.header('ANIM')
            field = r.take(r4(asize))
            if len(field) < 32:
                raise ValueError('animation %s: ANIM too short' % aname)
            oname, otail = split_name(field[:28])
            nints = (len(field) - 28) // 4
            ints = list(struct.unpack('<%di' % nints, field[28:28 + 4 * nints]))
            frames = ints[0]
            words = ['OBJECT', quote(oname)]
            if nints == 4:
                words += ['unknown', str(ints[1]), 'next', str(ints[2]), 'bone', str(ints[3])]
            else:
                words += ['ints'] + [str(i) for i in ints[1:]] + [';']
            if asize != 28 + 4 * nints:
                words += ['size', str(asize)]
            if otail != usual_tail(oname, 28):
                words += ['tail', otail.hex()]
            lines = []
            if frames < 0:
                raise ValueError('animation %s, %s: %d frames' % (aname, oname, frames))
            if frames > 0:
                kind, ksize = r.header()
                if kind not in STRIDE:
                    raise ValueError('animation %s, %s: unknown key frames %r' % (aname, oname, kind))
                stride = STRIDE[kind]
                kw = [kind, str(frames)]
                if ksize != frames * stride:
                    kw += ['size', str(ksize)]
                lines.append('    ' + ' '.join(kw))
                lines.append('    # ' + COLUMNS[kind])
                nf = stride // 4
                for f in range(frames):
                    rec = r.take(stride)
                    v = [ftext(rec[i*4:i*4+4]) for i in range(nf)]
                    groups = [v[-1], ' '.join(v[0:4])]
                    if nf > 5:
                        groups.append(' '.join(v[4:7]))
                    if nf > 8:
                        groups.append(' '.join(v[7:10]))
                    lines.append('    ' + '   '.join(groups))
            if cpan_size != r.p - cpan_at - 8:
                words += ['cpan', str(cpan_size)]
            body.append('  ' + ' '.join(words))
            body += lines

        if dgan_size != r.p - dgan_at - 8:
            anim_line += ['dgan', str(dgan_size)]
        out.append('')
        out.append(' '.join(anim_line))
        out += body

    out.append('')
    if anpk_size != r.p - 8:
        out.append('ANPKSIZE %d' % anpk_size)
    if r.p < len(data):
        out.append('TRAILING ' + data[r.p:].hex())
    return '\n'.join(out) + '\n'


# --- text to binary

def section(ident, size, payload):
    return enc(ident) + struct.pack('<I', size) + payload


def name_field(name, size, tail, base):
    """a name section's payload after its base bytes: text and tail"""
    b = enc(name)
    if tail is None:
        tail = usual_tail(name, r4(size) - base)
    if len(b) + len(tail) != r4(size) - base:
        raise TextError('name %r: with its tail %d bytes, but its size (%d) makes room for %d'
                        % (name, len(b) + len(tail), size, r4(size) - base))
    return b + tail


class TextError(ValueError):
    pass


def options(tokens, allowed, where):
    """the optional 'word value' pairs at the end of a line"""
    opts = {}
    i = 0
    while i < len(tokens):
        w = tokens[i]
        if w not in allowed:
            raise TextError('%s: unexpected word %r' % (where, w))
        if w == 'ints':
            j = tokens.index(';', i) if ';' in tokens[i:] else None
            if j is None:
                raise TextError('%s: "ints" needs a ";" after its numbers' % where)
            opts['ints'] = [int(t, 0) for t in tokens[i+1:j]]
            i = j + 1
            continue
        if i + 1 >= len(tokens):
            raise TextError('%s: %r needs a value' % (where, w))
        v = tokens[i + 1]
        opts[w] = bytes.fromhex(v) if w == 'tail' else int(v, 0)
        i += 2
    return opts


def toifp(text):
    # parse into a tree
    block = None
    anims = []
    anpk_size = None
    trailing = b''
    cur_anim = cur_obj = None
    seen_ifp = False
    for ln, raw in enumerate(text.splitlines(), 1):
        where = 'line %d' % ln
        try:
            tok = shlex.split(raw, comments=True, posix=True)
        except ValueError as e:
            raise TextError('%s: %s' % (where, e))
        if not tok:
            continue
        key = tok[0]
        if key == 'IFP':
            if tok[1:] != ['ANPK']:
                raise TextError('%s: only "IFP ANPK" (III / Vice City) is known' % where)
            seen_ifp = True
        elif key == 'BLOCK':
            block = (tok[1], options(tok[2:], ('size', 'tail'), where))
        elif key == 'ANIMATION':
            cur_anim = {'name': tok[1], 'opts': options(tok[2:], ('size', 'tail', 'dgan'), where),
                        'info': ('', {}), 'objs': []}
            anims.append(cur_anim)
            cur_obj = None
        elif key == 'INFO':
            if cur_anim is None:
                raise TextError('%s: INFO before any ANIMATION' % where)
            cur_anim['info'] = (tok[1], options(tok[2:], ('size', 'tail'), where))
        elif key == 'OBJECT':
            if cur_anim is None:
                raise TextError('%s: OBJECT before any ANIMATION' % where)
            o = options(tok[2:], ('unknown', 'next', 'bone', 'ints', 'size', 'tail', 'cpan'), where)
            cur_obj = {'name': tok[1], 'opts': o, 'kind': None, 'count': 0, 'ksize': None, 'frames': []}
            cur_anim['objs'].append(cur_obj)
        elif key in STRIDE:
            if cur_obj is None:
                raise TextError('%s: %s before any OBJECT' % (where, key))
            cur_obj['kind'] = key
            cur_obj['count'] = int(tok[1])
            cur_obj['ksize'] = options(tok[2:], ('size',), where).get('size')
        elif key == 'ANPKSIZE':
            anpk_size = int(tok[1], 0)
        elif key == 'TRAILING':
            trailing = bytes.fromhex(tok[1]) if len(tok) > 1 else b''
        else:
            # a key frame: time, then rotation, translation, scale
            if cur_obj is None or cur_obj['kind'] is None:
                raise TextError('%s: unexpected %r' % (where, key))
            n = STRIDE[cur_obj['kind']] // 4
            if len(tok) != n:
                raise TextError('%s: a %s key frame has %d numbers, found %d' % (where, cur_obj['kind'], n, len(tok)))
            try:
                vals = [fbin(t) for t in tok]
            except ValueError as e:
                raise TextError('%s: %s' % (where, e))
            cur_obj['frames'].append(b''.join(vals[1:]) + vals[0])
    if not seen_ifp or block is None:
        raise TextError('not an ifptext file (needs "IFP ANPK" and "BLOCK")')

    # write
    body = b''
    bname, bo = block
    size = bo.get('size', 4 + len(enc(bname)) + 1)
    body += section('INFO', size, struct.pack('<i', len(anims)) + name_field(bname, size, bo.get('tail'), 4))
    for an in anims:
        ao = an['opts']
        size = ao.get('size', len(enc(an['name'])) + 1)
        body += section('NAME', size, name_field(an['name'], size, ao.get('tail'), 0))
        iname, io = an['info']
        size = io.get('size', 4 + len(enc(iname)) + 1)
        dg = section('INFO', size, struct.pack('<i', len(an['objs'])) + name_field(iname, size, io.get('tail'), 4))
        for ob in an['objs']:
            oo = ob['opts']
            where = 'animation %s, object %s' % (an['name'], ob['name'])
            frames = len(ob['frames'])
            if ob['kind'] is not None and ob['count'] != frames:
                raise TextError('%s: %s says %d key frames, %d listed' % (where, ob['kind'], ob['count'], frames))
            if 'ints' in oo:
                ints = [frames] + oo['ints']
            else:
                ints = [frames, oo.get('unknown', 0), oo.get('next', 0), oo.get('bone', 0)]
            asize = oo.get('size', 28 + 4 * len(ints))
            nm = enc(ob['name'])
            if len(nm) > 28:
                raise TextError('%s: the name is longer than 28 bytes' % where)
            tail = oo.get('tail', usual_tail(ob['name'], 28))
            namef = nm + tail
            if len(namef) != 28:
                raise TextError('%s: name and tail make %d bytes, not 28' % (where, len(namef)))
            payload = namef + struct.pack('<%di' % len(ints), *ints)
            payload += b'\0' * (r4(asize) - len(payload)) if r4(asize) > len(payload) else b''
            if len(payload) != r4(asize):
                raise TextError('%s: ANIM size %d is too small for its numbers' % (where, asize))
            cp = section('ANIM', asize, payload)
            if frames:
                if ob['kind'] is None:
                    raise TextError('%s: key frames without KR00 / KRT0 / KRTS' % where)
                ksize = ob['ksize'] if ob['ksize'] is not None else frames * STRIDE[ob['kind']]
                cp += section(ob['kind'], ksize, b''.join(ob['frames']))
            dg += section('CPAN', oo.get('cpan', len(cp)), cp)
        body += section('DGAN', ao.get('dgan', len(dg)), dg)
    return section('ANPK', anpk_size if anpk_size is not None else len(body), body) + trailing


def main(argv):
    if len(argv) != 4 or argv[1] not in ('totext', 'toifp'):
        sys.stderr.write(__doc__.split('\n\n')[0] + '\n\nusage: ifptext.py totext in.ifp out.txt | toifp in.txt out.ifp\n')
        return 2
    try:
        if argv[1] == 'totext':
            data = open(argv[2], 'rb').read()
            if data[:4] == b'ANP3':
                raise ValueError('this is a San Andreas IFP (ANP3): only III / Vice City (ANPK) is known')
            text = totext(data)
            with open(argv[3], 'w', encoding='latin-1', newline='\n') as f:
                f.write(text)
        else:
            text = open(argv[2], encoding='latin-1').read()
            data = toifp(text)
            with open(argv[3], 'wb') as f:
                f.write(data)
    except (ValueError, OSError) as e:
        sys.stderr.write('%s: %s\n' % (argv[2], e))
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
