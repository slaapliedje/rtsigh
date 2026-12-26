#!/usr/bin/env python3
"""ww1testmap.py COPY_DIR [ENEMY_SUBTYPE | cCREATURE [ranged | T1,T2,T3] | uTYPE [T1,T2,T3] | victory]

Makes a quiet War Wind 1 test scenario for measuring prices and times, inside a COPY of the
game folder (never the original: the game lists scenarios only from its own Data/NETWORK).

It takes Trench Warfare (TAG95.WSC, LEVEL95.LVL), keeps player 1's four units (Shama'Li: two
Initiates, the Shadow Dancer, a Cavalier), drops every other unit and building except the
computer's unit farthest from player 1, clears the squares (block 3), per-unit records
(block 5) and per-building records (block 6) that pointed at the dropped objects, and writes
LEVEL99.LVL with TAG99.WSC ("AAA Rules Test": victory = player 1 exits the map, 30000 resources, 5000 influence). The game warns that
player 8 has no leader; answering No plays on. See docs/observing.md.

With ENEMY_SUBTYPE (a unit subtype, e.g. 25 for the Obblinox Biker) it keeps the computer player's
buildings and its units more than 40 squares away, plus its unit of that type nearest to player
1, makes the computer and player 1 passive (Stance8=0,
Stance1=0: nobody fights unless ordered), and writes LEVEL98.LVL with TAG98.WSC ("AAB Combat Test")
instead, for measuring combat.

With cCREATURE (c0 Bonca ... c11 Snipethorn) it makes the quiet map as without arguments, but
turns the computer's unit nearest to player 1 into that creature, owned by nobody, and writes
LEVEL97.LVL with TAG97.WSC ("AAC Creature Test"). With "ranged" after it, player 1's two
Initiates become a Shaman (type 50) and a Disciple (type 46), for watching ranged attacks. With
three unit types instead (e.g. 16,26,36), player 1's two Initiates and Cavalier become those
types, whatever their race; the leader (the Shadow Dancer, type 42) stays, as the game crashes
without one.

With uTYPE (e.g. u69, the Eaggra Grenadier) it does the same, but the computer's nearest unit
becomes a unit of that type and stays the computer's, and writes LEVEL96.LVL with TAG96.WSC
("AAE Unit Test"), for comparing a fight with the engine. It is built on the combat test (a
computer with no leader and no buildings crashes the game), and the computer's race is set to the
unit's own: in a scenario game every unit of players 1-8 becomes its owner's race's (WW.EXE).
With "victory" it keeps the computer's unit nearest player 1 instead of the farthest, makes the
computer passive and the victory rule "Destroy all units", and writes LEVEL94.LVL with TAG94.WSC
("AAD Victory Test"), for seeing the end of a game.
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
    if len(sys.argv) not in (2, 3, 4):
        sys.exit(__doc__)
    arg = sys.argv[2] if len(sys.argv) >= 3 else None
    victory = arg == 'victory'
    if victory:
        arg = None
    ranged = len(sys.argv) == 4 and sys.argv[3] == 'ranged'
    types = ([int(t) for t in sys.argv[3].split(',')] if len(sys.argv) == 4 and not ranged
             else None)
    if len(sys.argv) == 4 and not (arg[0] in 'cu' and (ranged or len(types) == 3)):
        sys.exit(__doc__)
    unit = int(arg[1:]) if arg and arg.startswith('u') else None
    if unit is not None:                       # built on the combat test: the computer kept whole (a leaderless one crashes the game)
        arg = '25'
    creature = int(arg[1:]) if arg and arg.startswith('c') else None
    enemy = int(arg) if arg and creature is None else None
    num, title = (('96', 'AAE Unit Test') if unit is not None else ('94', 'AAD Victory Test') if victory else ('98', 'AAB Combat Test') if enemy is not None else
                  ('97', 'AAC Creature Test') if creature is not None else ('99', 'AAA Rules Test'))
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
    keep = (min if victory else max)(computer, key=lambda i: (xy(i)[0] - px) ** 2 + (xy(i)[1] - py) ** 2)
    keepset = {keep}
    dist2 = lambda i: (xy(i)[0] - px) ** 2 + (xy(i)[1] - py) ** 2
    if creature is not None:                   # the nearest computer unit becomes a creature
        beast = min(computer, key=dist2)
        keepset.add(beast)
        # the computer's buildings and leader stay: a computer left with nothing crashes the game after a while
        keepset |= {i for i in others if i != beast and rec(i)[24] == 12 and (rec(i)[1] == 1 or rec(i)[0] in (12, 22, 32, 42))}
        drop = {i for i in others if i not in keepset}
        o = b4 + 32 * beast
        if unit is None:
            lv[o] = creature
            lv[o + 24] = 0
            struct.pack_into('<I', lv, o + 10, 0x80050000 | (90 + creature))   # the editor's sprite
        else:                                  # a unit of the computer's: its sprite as another of that type has it, else the type's
            lv[o] = unit
            same = [i for i in used if i != beast and rec(i)[1] == 2 and rec(i)[0] == unit]
            sprite = struct.unpack_from('<I', rec(same[0]), 10)[0] if same else None
            if sprite is None:                 # the editor's numbering: type + 90 (Tha'Roon, heroes, mercenaries), + 110 (Obblinox), + 80 (Eaggra, Shama'Li)
                sprite = 0x80050000 | (unit + (110 if 22 <= unit < 32 else 80 if 32 <= unit < 52 else 90))
            struct.pack_into('<I', lv, o + 10, sprite)
        if ranged:                             # the Initiates (43) become a Shaman and a Disciple
            for i, t in zip([i for i in mine if rec(i)[0] == 43], (50, 46)):
                lv[b4 + 32 * i] = t
                struct.pack_into('<I', lv, b4 + 32 * i + 10, 0x80050000 | (t + 80))
        if types:                              # all but the leader become the given types
            order = sorted((i for i in mine if rec(i)[0] != 42), key=lambda i: rec(i)[0])
            for i, t in zip(order, types):         # the game draws and runs the unit by the editor's number (+10), not the type byte alone
                lv[b4 + 32 * i] = t
                struct.pack_into('<I', lv, b4 + 32 * i + 10, 0x80050000 | (t + (110 if 22 <= t < 32 else 80 if 32 <= t < 52 else 90)))
    elif enemy is None:
        drop = {i for i in others if i not in keepset}
    else:
        # Keep the computer player whole (its buildings and its units more than 40 squares
        # away: removing all of them made the game crash once its unit was seen), drop its
        # units near player 1 except the nearest one of the chosen type, and the other players.
        foe = min((i for i in computer if rec(i)[0] == enemy), key=dist2)
        keepset = {i for i in others if rec(i)[24] == 12 and (rec(i)[1] == 1 or dist2(i) > 40 ** 2)}
        keepset.add(foe)
        drop = {i for i in others if i not in keepset}
        if unit is not None:                   # only the computer's buildings and leader stay (its other units would come for you)
            keepset = {i for i in keepset if i == foe or rec(i)[1] == 1 or rec(i)[0] in (12, 22, 32, 42)}
            drop = {i for i in others if i not in keepset}
        if unit is not None:                   # the kept Biker becomes the unit asked for, with that type's picture number
            o = b4 + 32 * foe
            lv[o] = unit
            same = [i for i in used if i != foe and rec(i)[1] == 2 and rec(i)[0] == unit]
            sprite = struct.unpack_from('<I', rec(same[0]), 10)[0] if same else 0x80050000 | (unit + (110 if 22 <= unit < 32 else 80 if 32 <= unit < 52 else 90))
            struct.pack_into('<I', lv, o + 10, sprite)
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
    b6 = b[6][0]
    for k in range(b[6][2]):                   # per-building records (u16 slot, ...)
        r = lv[b6 + 6 * k:b6 + 6 * k + 6]
        if any(r) and struct.unpack_from('<H', r, 0)[0] in drop:
            lv[b6 + 6 * k:b6 + 6 * k + 6] = bytes(6)
    (net / ('LEVEL%s.LVL' % num)).write_bytes(lv)
    w = (net / 'TAG95.WSC').read_bytes().decode('latin1')
    for old, new in (('Title=Trench Warfare', 'Title=' + title), ('Victory=1', 'Victory=3'),
                     ('LEVEL95.LVL', 'LEVEL%s.LVL' % num),
                     ('[Resources]\r\nPlayer1=3000', '[Resources]\r\nPlayer1=30000'),
                     ('[Influences]\r\nPlayer1=0', '[Influences]\r\nPlayer1=5000')):
        assert old in w, old
        w = w.replace(old, new)
    if victory:                                # destroy all units; the computer passive
        w = w.replace('Victory=3', 'Victory=1').replace('Stance8=3', 'Stance8=0')
    if unit is not None and (12 <= unit < 52 or 67 <= unit <= 70):   # a scenario game turns each unit into its owner's race's own (WW.EXE)
        assert 'Race8=4' in w
        w = w.replace('Race8=4', 'Race8=%d' % ((unit - 12) // 10 if unit < 52 else unit - 67))
    if enemy is not None:                      # the computer (player 8) passive: 0 Passive ... 3 Aggressive
        assert 'Stance8=3' in w and 'Stance1=1' in w
        w = w.replace('Stance8=3', 'Stance8=0').replace('Stance1=1', 'Stance1=0')
    (net / ('TAG%s.WSC' % num)).write_bytes(w.encode('latin1'))
    print('kept %d own units and %d computer objects (nearest %s); dropped %d objects'
          % (len(mine), len(keepset), xy(min(keepset, key=dist2)), len(drop)))


if __name__ == '__main__':
    main()
