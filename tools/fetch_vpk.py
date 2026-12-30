#!/usr/bin/env python3
"""Extract the game data (ds1/, sm1/, soundfont) from a DemonStar PS Vita .vpk.

usage: fetch_vpk.py <DemonStar-<ver>.vpk>

The vpk published by disp06/ps-vita-recomp-demonstar bundles the original
Windows game files (ds.exe, *.glb, ...) next to eboot.bin.  This script copies
only the data files into games/<id>/ so tools/recomp.py can be run against them.
"""
import os
import shutil
import sys
import zipfile

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
vpk = sys.argv[1] if len(sys.argv) > 1 else 'DemonStar.vpk'

if not os.path.isfile(vpk):
    sys.exit('vpk not found: %s' % vpk)

z = zipfile.ZipFile(vpk)
names = z.namelist()

count = 0
for game in ('ds1', 'sm1'):
    outdir = os.path.join(root, 'games', game)
    os.makedirs(outdir, exist_ok=True)
    prefix = 'DemonStar/%s/' % game
    for n in names:
        if not n.startswith(prefix) or n.endswith('/'):
            continue
        dest = os.path.join(outdir, os.path.basename(n))
        with z.open(n) as src, open(dest, 'wb') as dst:
            shutil.copyfileobj(src, dst)
        print('extracted %-40s %d bytes' % (dest, os.path.getsize(dest)))
        count += 1

# soundfont lives at the vpk root; keep a single copy, both games fall back to it
for n in names:
    if n.endswith('GeneralUser-GS.sf2'):
        dest = os.path.join(root, 'games', 'ds1', 'GeneralUser-GS.sf2')
        with z.open(n) as src, open(dest, 'wb') as dst:
            shutil.copyfileobj(src, dst)
        print('extracted %-40s %d bytes' % (dest, os.path.getsize(dest)))
        break

for game in ('ds1', 'sm1'):
    if not os.path.isfile(os.path.join(root, 'games', game, 'ds.exe')):
        sys.exit('error: %s/ds.exe missing from the vpk' % game)

print('ok: %d data files' % count)
