#!/usr/bin/env python3
"""ww1scripts.py WW.EXE [MISSION...]: list what WW.EXE's mission setup routine (0x46060c) does for
each mission: the computer sides it sets up, the groups it gathers (a side's objects in a
rectangle), the trigger records it makes (condition, action, argument list, group) and the groups
it only binds together (squads), and the unit flags it sets or clears on a group. Works by stepping through the routine's disassembly (objdump) and keeping
track of constant register and stack values; the routine is straight-line code per mission, so
conditional jumps are not followed. A study aid: the engine does not use it."""
import re, struct, subprocess, sys

ROUTINE, TABLE, CASES, END = 0x46060c, 0x4604e0, 0x4b, 0x4682d3
SIDE_SETUP, GROUP, NODE, TRIGGER, SQUAD = 0x457920, 0x45ec2c, 0x45e500, 0x4603dc, 0x42b314
STACK_ARGS = {GROUP: 3, TRIGGER: 2}
HUMAN = 0x4b342c                      # the player at the machine (byte)


def disasm(exe):
    out = subprocess.run(['objdump', '-d', '-M', 'intel', '--no-show-raw-insn', '-j', 'BEGTEXT',
                          '--start-address=%#x' % ROUTINE, '--stop-address=%#x' % (END + 16), exe],
                         capture_output=True, text=True, check=True).stdout
    code = {}
    for line in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+):\s+(\S+)\s*(.*)', line)
        if m: code[int(m.group(1), 16)] = (m.group(2), m.group(3).split('#')[0].strip())
    return code


def jump_table(exe):
    d = open(exe, 'rb').read()
    out = subprocess.run(['objdump', '-h', exe], capture_output=True, text=True, check=True).stdout
    for l in out.splitlines():
        p = l.split()
        if len(p) > 5 and p[1] == 'BEGTEXT': vma, off = int(p[3], 16), int(p[5], 16)
    return [struct.unpack_from('<I', d, off + TABLE - vma + 4 * i)[0] for i in range(CASES)]


class Node:
    def __init__(s, value, kind): s.value, s.kind, s.next = value, kind, None
    def items(s):
        n, out, seen = s, [], set()
        while isinstance(n, Node) and id(n) not in seen:
            seen.add(id(n)); out.append(n); n = n.next
        return out
    def __repr__(s):
        def one(n):
            v = n.value
            if isinstance(v, Node): v = '(' + ' '.join(map(one, v.items())) + ')'
            return '%s%s' % (v, '' if n.kind == 0 else ':k%s' % n.kind)
        return '[' + ' '.join(map(one, s.items())) + ']'


class Group:
    n = 0
    def __init__(s, owner, cls, typ, x0, y0, x1, y1):
        Group.n += 1; s.id = Group.n
        s.owner, s.cls, s.typ, s.rect = owner, cls, typ, (x0, y0, x1, y1)
    def __repr__(s):
        return 'G%d{side %s class %s%s squares %s,%s-%s,%s}' % (s.id, s.owner, s.cls, '' if s.typ == -1 else ' type %s' % s.typ, *s.rect)


def val(regs, mem, esp, op):
    op = op.strip()
    if re.fullmatch(r'0x[0-9a-f]+', op): v = int(op, 16); return v - (1 << 32) if v >= 1 << 31 else v
    if re.fullmatch(r'-?\d+', op): return int(op)
    if op in regs: return regs[op]
    small = {'al': 'eax', 'bl': 'ebx', 'cl': 'ecx', 'dl': 'edx', 'ax': 'eax', 'bx': 'ebx', 'cx': 'ecx', 'dx': 'edx', 'si': 'esi', 'di': 'edi'}
    if op in small: return regs.get(small[op])
    if 'ds:%#x' % HUMAN in op or '%#x]' % HUMAN in op: return 'HUMAN'
    m = re.fullmatch(r'(?:DWORD|WORD|BYTE) PTR \[esp(?:\+(0x[0-9a-f]+))?\]', op)
    if m: return mem.get(esp + int(m.group(1) or '0', 16))
    return '?'


def run(code, start, stop):
    regs, mem, esp, out = {}, {}, 0, []
    addrs = sorted(a for a in code if start <= a < stop)
    for a in addrs:
        mn, ops = code[a]
        args = [o.strip() for o in re.split(r',(?![^\[]*\])', ops)] if ops else []
        if mn == 'ret': break
        if mn == 'jmp' and args and args[0] == '%#x' % END: break
        if mn in ('mov', 'movzx') and len(args) == 2:
            dst, v = args[0], val(regs, mem, esp, args[1])
            m = re.fullmatch(r'(?:DWORD|WORD|BYTE) PTR \[esp(?:\+(0x[0-9a-f]+))?\]', dst)
            m2 = re.fullmatch(r'DWORD PTR \[(e[a-z]x|e[sd]i|ebp)\+0x8\]', dst)
            if m: mem[esp + int(m.group(1) or '0', 16)] = v
            elif m2 and isinstance(regs.get(m2.group(1)), Node): regs[m2.group(1)].next = v if isinstance(v, Node) else None
            elif m3 := re.fullmatch(r'DWORD PTR \[(e[a-z]x|e[sd]i|ebp)\]', dst):
                if isinstance(regs.get(m3.group(1)), str) and regs[m3.group(1)].startswith('&'): mem[int(regs[m3.group(1)][1:])] = v
            else:
                small = {'al': 'eax', 'bl': 'ebx', 'cl': 'ecx', 'dl': 'edx', 'ax': 'eax', 'bx': 'ebx', 'cx': 'ecx', 'dx': 'edx'}
                if dst in small:
                    # mov al,ds:HUMAN after xor eax,eax gives the human player
                    regs[small[dst]] = v
                else:
                    regs[dst] = v
        elif mn == 'xor' and len(args) == 2 and args[0] == args[1]: regs[args[0]] = 0
        elif mn == 'lea' and len(args) == 2 and (m := re.fullmatch(r'\[esp(?:\+(0x[0-9a-f]+))?\]', args[1])):
            regs[args[0]] = '&%d' % (esp + int(m.group(1) or '0', 16))
        elif mn == 'push':
            esp -= 4; mem[esp] = val(regs, mem, esp + 4, args[0])
        elif mn == 'pop': esp += 4
        elif mn == 'sub' and args[0] == 'esp': esp -= int(args[1], 16)
        elif mn == 'add' and args[0] == 'esp': esp += int(args[1], 16)
        elif mn == 'call':
            t = int(args[0], 16) if args[0].startswith('0x') else None
            st = [mem.get(esp + 4 * i) for i in range(STACK_ARGS.get(t, 0))]
            ea, ed, eb, ec = (regs.get(r) for r in ('eax', 'edx', 'ebx', 'ecx'))
            res = '?'
            if t == NODE: res = Node(ea, ed)
            elif t == GROUP: res = Group(ed, ea, eb, ec, *st)
            elif t == SIDE_SETUP: out.append('computer side %s (%s %s %s)' % (ea, ed, eb, ec))
            elif t == TRIGGER:
                out.append('trigger: condition %s, action %s, arguments %r, group %r, flags %s %s' % (ea, ed, eb, ec, st[0], st[1]))
            elif t == SQUAD: out.append('squad %r' % (ea,))
            elif t == 0x424204 and isinstance(ed, int) and eb in (1, 2):   # a unit flag set (1) or cleared (2) in a loop over a group
                g = next((v for k, v in sorted(mem.items()) if k >= esp and isinstance(v, Group)), None)
                last = out[-1] if out else ''
                line = 'unit flag %#x %s on %r' % (ed, 'set' if eb == 1 else 'cleared', g)
                if line != last: out.append(line)
            elif t not in (0x424204, 0x49a486, 0x41056c, 0x45ebd0):
                out.append('call %s (eax %r edx %r ebx %r ecx %r)' % (args[0], ea, ed, eb, ec))
            esp += 4 * len(st)
            regs['eax'] = res
    return out


def main():
    exe = sys.argv[1]
    want = {int(x) for x in sys.argv[2:]}
    code, table = disasm(exe), jump_table(exe)
    starts = sorted(set(table))
    for i, s in enumerate(table):
        mission = i + 1
        if s == END or (want and mission not in want): continue
        nxt = min([x for x in starts if x > s] + [END])
        print('== mission %d (case at %#x)' % (mission, s))
        for line in run(code, s, nxt): print('  ' + line)


if __name__ == '__main__':
    main()
