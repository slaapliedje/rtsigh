#!/usr/bin/env python3
"""ww1testmap.py COPY_DIR

Makes a quiet War Wind 1 test scenario for measuring prices and times, inside a COPY of the
game folder (never the original: the game lists scenarios only from its own Data/NETWORK).

It takes Trench Warfare (TAG95.WSC, LEVEL95.LVL), keeps player 1's four units (Shama'Li: two
Initiates, the Shadow Dancer, a Cavalier), drops every other unit and building except the
computer's unit farthest from player 1, clears the squares (block 3) and per-unit records
(block 5) that pointed at the dropped objects, and writes LEVEL99.LVL with TAG99.WSC ("AAA Rules
Test": victory = player 1 exits the map, 30000 resources, 5000 influence). The game warns that
player 8 has no leader; answering No plays on. See docs/observing.md.
"""
import struct
import sys
from pathlib import Path


def blocks(lv):
    pos, out = 10, []
    while len(out) < 9 and pos + 8 <= len(lv):
        size, count = struct.unpack_from('<II', lv, pos)
        out.append((pos + 8, size, count))
        pos += 8 + size * count
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    net = Path(sys.argv[1]) / 'Data' / 'NETWORK'
    lv = bytearray((net / 'LEVEL95.LVL').read_bytes())
    b = blocks(lv)
    b3, b4, b5 = b[3][0], b[4][0], b[5][0]
    rec = lambda i: lv[b4 + 32 * i:b4 + 32 * i + 32]
    xy = lambda i: struct.unpack_from('<HH', rec(i), 4)
    used = [i for i in range(b[4][2]) if any(rec(i))]
    mine = [i for i in used if rec(i)[24] == 1 and rec(i)[1] == 2]
    px = sum(xy(i)[0] for i in mine) / len(mine)
    py = sum(xy(i)[1] for i in mine) / len(mine)
    others = [i for i in used if rec(i)[1] in (1, 2) and rec(i)[24] != 1]
    computer = [i for i in others if rec(i)[24] == 12 and rec(i)[1] == 2]
    keep = max(computer, key=lambda i: (xy(i)[0] - px) ** 2 + (xy(i)[1] - py) ** 2)
    drop = {i for i in others if i != keep}
    for i in drop:
        lv[b4 + 32 * i:b4 + 32 * i + 32] = bytes(32)
    for s in range(b[3][2]):
        v = struct.unpack_from('<H', lv, b3 + 2 * s)[0]
        if (v & 0x7ff) in drop:
            struct.pack_into('<H', lv, b3 + 2 * s, v & 0xf800)
    for k in range(b[5][2]):
        r = lv[b5 + 40 * k:b5 + 40 * k + 40]
        if any(r) and struct.unpack_from('<H', r, 0)[0] in drop:
            lv[b5 + 40 * k:b5 + 40 * k + 40] = bytes(40)
    (net / 'LEVEL99.LVL').write_bytes(lv)
    w = (net / 'TAG95.WSC').read_bytes().decode('latin1')
    for old, new in (('Title=Trench Warfare', 'Title=AAA Rules Test'), ('Victory=1', 'Victory=3'),
                     ('LEVEL95.LVL', 'LEVEL99.LVL'),
                     ('[Resources]\r\nPlayer1=3000', '[Resources]\r\nPlayer1=30000'),
                     ('[Influences]\r\nPlayer1=0', '[Influences]\r\nPlayer1=5000')):
        assert old in w, old
        w = w.replace(old, new)
    (net / 'TAG99.WSC').write_bytes(w.encode('latin1'))
    print('kept %d own units and computer unit %d at %s; dropped %d objects' % (len(mine), keep, xy(keep), len(drop)))


if __name__ == '__main__':
    main()
