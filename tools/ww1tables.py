#!/usr/bin/env python3
"""ww1tables.py WARWIND_DIR [OUT.md]

Prints War Wind 1's unit and building tables, which the game keeps as plain data inside WW.EXE
(no code is read: the tables were found by searching the data section for known prices and
sprite numbers, see docs/formats.md). Names come from RES.000. Output is game data: write it
under out/, never into git.

Only the GOG WW.EXE is known (md5 6c76007334d1bbd37f759cc796a8a8f7); another build will most
likely have the tables elsewhere and is refused.
"""
import hashlib
import struct
import sys
from pathlib import Path

EXE_MD5 = '6c76007334d1bbd37f759cc796a8a8f7'
DATA_FILE, DATA_VA = 0x91000, 0x4b0000          # the DGROUP section: file offset, address
UNITS_VA, UNIT_SIZE, UNIT_COUNT = 0x4b3c38, 32, 71
BUILDINGS_VA, BUILDING_SIZE, BUILDING_COUNT = 0x4b5e50, 24, 28
UNIT_NAMES = 346                                 # RES.000 string of unit type 0
RACES = ("Tha'Roon", 'Obblinox', 'Eaggra', "Shama'Li")
ROLES = ('Courthouse', 'Inn', 'Home', 'War college', 'Technical facility', 'Arcanery')


def strings(path):
    d = path.read_bytes()
    n = struct.unpack_from('<I', d, 0)[0]
    o = struct.unpack_from('<%dI' % (n + 1), d, 4)
    return [d[o[i]:o[i + 1]].split(b'\0')[0].decode('latin1') for i in range(n)]


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    root = Path(sys.argv[1])
    exe = (root / 'WW.EXE').read_bytes()
    if hashlib.md5(exe).hexdigest() != EXE_MD5:
        sys.exit('ww1tables: not the known WW.EXE (md5 %s)' % EXE_MD5)
    at = lambda va: DATA_FILE + va - DATA_VA
    names = strings(root / 'Data' / 'RES.000')
    out = []
    out.append('# War Wind 1 unit table (WW.EXE)\n')
    out.append('Fields as in docs/formats.md; "?" columns are not yet identified.\n')
    out.append('Melee and ranged: a hit rolls low + 1 .. high, plus the bonus (WW.EXE 0x429a28); aim: added to the chance to hit in melee / taken off it at range; armour: taken off each hit on the unit.\n')
    out.append('| type | name | group | hp | speed? | melee low-high+bonus | ranged low-high+bonus | aim melee/ranged | delay? | range | stealth | sight? | armour | mana? | sprite | price | from? |')
    out.append('|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|')
    for t in range(UNIT_COUNT):
        r = exe[at(UNITS_VA + UNIT_SIZE * t):][:UNIT_SIZE]
        out.append('| %d | %s | %d | %d | %d | %d-%d+%d | %d-%d+%d | %d/%d | %d | %d | %d | %d | %d | %d | %d | %d | %d |' % (
            t, names[UNIT_NAMES + t], r[0], struct.unpack_from('<H', r, 1)[0], r[3], r[4], r[5], r[6], r[7], r[8], r[9],
            r[11], r[12], r[10], r[13], r[14], r[15], r[16], r[18], r[19], struct.unpack_from('<H', r, 23)[0], r[25]))
    out.append('\n# War Wind 1 building table (WW.EXE)\n')
    out.append('| # | race | role | sprite | footprint? | price | build | hp |')
    out.append('|---|---|---|---|---|---|---|---|')
    for b in range(BUILDING_COUNT):
        r = exe[at(BUILDINGS_VA + BUILDING_SIZE * b):][:BUILDING_SIZE]
        race, role = (RACES[b // 6], ROLES[b % 6]) if b < 24 else ('-', 'other')
        out.append('| %d | %s | %s | %d | %dx%d | %d | %d | %d |' % (
            b, race, role, r[6], r[3], r[4], struct.unpack_from('<H', r, 10)[0], r[12],
            struct.unpack_from('<H', exe, at(BUILDINGS_VA - 3 + BUILDING_SIZE * b))[0]))   # hp: the game's record + 1 (damage code)
    text = '\n'.join(out) + '\n'
    if len(sys.argv) == 3:
        Path(sys.argv[2]).write_text(text)
    else:
        sys.stdout.write(text)


if __name__ == '__main__':
    main()
