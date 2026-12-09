#!/usr/bin/env python3
"""ww2tables.py WARWIND2_DIR [OUT.md]: War Wind II's unit and building tables from WARWIND2.EXE
(GOG build), with the names from RES.000, as Markdown. The output holds the game's numbers: keep
it out of git (out/). Layout: docs/formats.md, "War Wind II's tables"."""
import struct, sys, os

def find(d, *names):
    for n in names:
        p = os.path.join(d, n)
        if os.path.exists(p): return p
    sys.exit('cannot find %s under %s' % (names[0], d))

def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    d = sys.argv[1]
    exe = open(find(d, 'WARWIND2.EXE', 'warwind2.exe'), 'rb').read()
    res = open(find(d, 'DATA/RES.000', 'Data/RES.000', 'data/RES.000'), 'rb').read()
    n = struct.unpack_from('<I', res, 0)[0]; offs = struct.unpack_from('<%dI' % (n + 1), res, 4)
    name = lambda i: res[offs[i]:offs[i + 1]].split(b'\0')[0].decode('latin1').split('  ')[0]
    fo = lambda va: va - 0x4b3000 + 0xb1600
    out = ['# War Wind II tables (WARWIND2.EXE)', '',
           '| type | name | class | hp | move | speed | close | far | delay | reaction | aim | range | stealth | sight | armour | mana | price | supplies | butanium | from | carry | attack | size | flags | skills |',
           '|' + '---|' * 25]
    for t in range(104):
        v = struct.unpack_from('<46i', exe, fo(0x4bc4d0) + 184 * t)   # where the game's code reads a type's record
        dmg = lambda a: '%dx%d-%d' % (v[a + 2], v[a], v[a + 1]) if v[a + 1] else ''
        sk = ' '.join('%d:%d' % (k, v[31 + k]) for k in range(12) if v[31 + k] != -1)
        out.append('| %d | %s | %d | %d | %d | %d | %s | %s | %d | %d | %d | %d-%d | %d | %d | %d | %d | %d | %d | %d | %d | %d | %d | %d | %08x | %s |' % (
            t, name(247 + t), v[0], v[1], v[2], v[3], dmg(4), dmg(7), v[10], v[11], v[12], v[14], v[13], v[15], v[16], v[17], v[18], v[19], v[20], v[21], v[24], v[27], v[30], v[43], v[45] & 0xffffffff, sk))
    out += ['', '| type | name | needs | kind | hp | door | w x h | price | butanium | becomes | trains | +74 | +76 | +104 |', '|' + '---|' * 14]
    for t in range(45):
        o = fo(0x4ca5c0) + 110 * t
        a, b, kind, hp = struct.unpack_from('<4i', exe, o)
        dx, dy, h = struct.unpack_from('<3H', exe, o + 16)
        w = struct.unpack_from('<i', exe, o + 24)[0]; price, but = struct.unpack_from('<2i', exe, o + 32)
        up, t1, t2, t3 = struct.unpack_from('<4i', exe, o + 78); m74, m76 = struct.unpack_from('<2H', exe, o + 74); m104 = struct.unpack_from('<H', exe, o + 104)[0]
        out.append('| %d | %s | %d %d | %d | %d | %d,%d | %d x %d | %d | %d | %s | %s | %04x | %04x | %d |' % (t, name(613 + t), a, b, kind, hp, dx, dy, w, h, price, but, name(613 + up) if up else '', ', '.join(name(247 + u) for u in (t1, t2, t3) if u), m74, m76, m104))
    text = '\n'.join(out) + '\n'
    if len(sys.argv) > 2: open(sys.argv[2], 'w').write(text)
    else: sys.stdout.write(text)

main()
