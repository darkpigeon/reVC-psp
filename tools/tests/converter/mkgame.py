#!/usr/bin/env python3
# A pretend GTA Vice City PC folder for tools/tests/converter/run.sh: the
# real folder layout, with the repository's own .txd files as textures,
# synthetic animations (tools/tests/anim/mkifp.py) and dummy files.
# usage: mkgame.py <folder> <repository> [main.scm]
import os, shutil, struct, subprocess, sys

dst, repo = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
scm = sys.argv[3] if len(sys.argv) > 3 else None
mkifp = os.path.join(repo, 'tools/tests/anim/mkifp.py')

def put(rel, data):
    p = os.path.join(dst, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'wb') as f:
        f.write(data)

def ifp(seed):
    tmp = os.path.join(dst, '.tmp%d.ifp' % seed)
    subprocess.check_call([sys.executable, mkifp, tmp, tmp + '.txt', str(seed)], stdout=subprocess.DEVNULL)
    data = open(tmp, 'rb').read()
    os.remove(tmp); os.remove(tmp + '.txt')
    return data

def img(dirrel, imgrel, entries):
    body, d, sector = b'', b'', 0
    for name, data in entries:
        n = (len(data) + 2047) // 2048
        body += data + b'\0' * (n * 2048 - len(data))
        d += struct.pack('<II24s', sector, n, name.encode())
        sector += n
    put(imgrel, body)
    put(dirrel, d)

txd = lambda n: open(os.path.join(repo, 'gamefiles/models', n), 'rb').read()

# models: gta3.img with textures, animations and a model
img('models/gta3.dir', 'models/gta3.img', [
    ('generic.txd', txd('generic.txd')),
    ('baseball.ifp', ifp(3)),
    ('cutobj01.dff', b'DFF' * 1000),
    ('particle.txd', txd('particle.txd')),
    ('colt45.ifp', ifp(4)),
])
put('models/Fonts.txd', txd('fonts_r.txd'))          # (another spelling than gamefiles')
put('models/generic/wheels.TXD', txd('generic.txd'))
put('models/coll/peds.col', b'COLL' * 100)
put('txd/LOADSC0.TXD', txd('particle.txd'))
# anim: ped.ifp and the cutscenes
put('anim/ped.ifp', ifp(5))
img('anim/cuts.dir', 'anim/cuts.img', [
    ('COL_1.IFP', ifp(6)),
    ('COL_1.DAT', b'camera data' * 50),
])
# data, text, sound, and things the PSP doesn't use
put('data/main.scm', open(scm, 'rb').read() if scm else b'\x02\x00\x01\x00\x00\x00\x00' * 4)
put('data/default.ide', b'objs\nend\n')
put('Text/american.gxt', b'old text')                # gamefiles' replaces it
put('Audio/SFX.RAW', b'r' * 5000)
put('Audio/SFX.SDT', b's' * 300)
put('Audio/FLASH.ADF', b'f' * 7000)
put('movies/Logo.mpg', b'm' * 100)
put('gta-vc.exe', b'MZ')
