#!/usr/bin/env python3
"""Name the title's own functions from the evidence its image carries -> config/symbols.tsv.

WHY THIS EXISTS
---------------
The recompiled game is ~58,000 functions called `sub_XXXXXXXX`. Every session that asked
"what is this one?" answered it by hand and left the answer in whichever document it was
writing. This puts the answers in one greppable file, and fills it with everything that
can be read mechanically, so a profile, a crash chain or a hitch can be read as
subsystems instead of addresses.

It does NOT decompile anything. Its output is still a bulk extract of names from the
game's image, so config/symbols.tsv is GITIGNORED like ppc/: generate it from your own
copy, never commit it.

HOW A FUNCTION GETS ITS NAME, strongest evidence first (the `level` column)
--------------------------------------------------------------------------
manual  config/symbols_manual.tsv: somebody read the function. Always wins.
scope   it times itself under exactly one `cClass::Method(ms)` label. The engine's
        profiler is compiled into the retail build: every timed scope calls
        GetCounter("cAIManager::Update(ms)", group). The label can belong to an INLINED
        callee, so this is strong but not proof.
log     it references exactly one string starting `cClass::Method`. By convention that is
        the function's own name in a debug message. Labels that look like a member
        variable (`cFoo::mBar`, `cFoo::sBar`) are not methods and are left out.
vtable  it is in the virtual table of exactly one class that has RTTI. The class is a
        fact; `vfN` is only its slot. Nearly all of these are Havok: the game's own code
        was built without RTTI.
label   no name, but it submits a profiler counter that names no method ("Prop Loading"),
        or several that disagree. Read the labels in the evidence column.
file    no name, but it references one .cpp path (an assert), so its source file is known.
near    no name and no path, but the nearest functions with a known path on BOTH sides
        come from the same .cpp. The linker kept each file's functions mostly together.
        The leave-one-out accuracy of this rule is printed on every run: it is a guess
        with a measured error rate, not evidence.

A name found on more than one function is kept on each and marked `dup=N`: several
overloads, or one inlined body, and the tool cannot tell which.

A function with no row is one that NOTHING here could place. It is not "unimportant".

    python3 tools/symbol_map.py                  # rewrite config/symbols.tsv
    python3 tools/symbol_map.py --check          # exit 1 if your generated file is stale
    python3 tools/symbol_map.py --game DIR       # image and ppc/ from another checkout
    grep -i zombie config/symbols.tsv
"""
import argparse
import bisect
import collections
import os
import re
import struct
import sys

BASE = 0x82000000
TEXT = (0x82150000, 0x82150000 + 0x873564)
RDATA = (0x82000400, 0x82114A00)
DATA = (0x829D0000, 0x82AE8AF8)
GET_COUNTER = 0x8276B638          # GetCounter(const char* name, Group*), see symbols_manual

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'config', 'symbols.tsv')
MANUAL = os.path.join(ROOT, 'config', 'symbols_manual.tsv')

METHOD = re.compile(r'(c[A-Z]\w*(?:::~?\w+)+)')
MEMBER = re.compile(r'::[ms][A-Z]\w*$')
CPP = re.compile(r'(?:deadrisingprologue|havok[\\/]source)[\\/]+(.*\.cpp)$', re.I)


class Image:
    def __init__(self, path):
        self.b = open(path, 'rb').read()

    def u32(self, a):
        o = a - BASE
        return struct.unpack_from('>I', self.b, o)[0] if 0 <= o <= len(self.b) - 4 else 0

    def cstr(self, a):
        """The string starting AT `a`, or None. An address in the middle of a longer
        string is refused: it is a stale register, not a reference. Up to three printable
        bytes in front are allowed, because the neighbour may be a float constant."""
        o = a - BASE
        if not 0x400 <= o < len(self.b):
            return None
        if all(32 <= c < 127 for c in self.b[o - 4:o]):
            return None
        e = self.b.find(b'\0', o, o + 400)
        if e < o + 4 or not all(32 <= c < 127 for c in self.b[o:e]):
            return None
        return self.b[o:e].decode('ascii')


def scan(img, funcs):
    """One linear pass over .text. Returns ({func: [strings]}, {func: [scope labels]},
    unread scope sites). Constants are tracked through lis/addi/ori/mr only, and dropped
    at a call for the registers a call may change."""
    refs, scopes = collections.defaultdict(list), collections.defaultdict(list)
    unread = 0
    for i, f in enumerate(funcs):
        end = funcs[i + 1] if i + 1 < len(funcs) else TEXT[1]
        reg = {}
        for va in range(f, end, 4):
            w = img.u32(va)
            op, rt, ra, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
            simm = imm - 0x10000 if imm & 0x8000 else imm
            v = None
            if op == 15 and ra == 0:                               # lis
                reg[rt] = (simm << 16) & 0xFFFFFFFF
            elif op == 14:                                         # addi (ra=0 is li)
                if ra and ra in reg:
                    v = reg[rt] = (reg[ra] + simm) & 0xFFFFFFFF
                else:
                    reg.pop(rt, None)
            elif op == 24:                                         # ori: rA <- rS | imm
                if rt in reg:
                    v = reg[ra] = reg[rt] | imm
                else:
                    reg.pop(ra, None)
            elif op == 31 and (w >> 1) & 0x3FF == 444:             # or; `mr` when rS == rB
                if rt == (w >> 11) & 31 and rt in reg:
                    reg[ra] = reg[rt]
                else:
                    reg.pop(ra, None)
            elif op in (7, 8, 12, 13, 32, 33, 34, 35, 40, 41, 42, 43, 58):
                reg.pop(rt, None)                                  # arithmetic and loads
            elif op == 18 and w & 1:                               # bl
                li = w & 0x03FFFFFC
                li -= 0x04000000 if li & 0x02000000 else 0
                if (va + li) & 0xFFFFFFFF == GET_COUNTER:
                    label = img.cstr(reg[3]) if 3 in reg else None
                    if label:
                        scopes[f].append(label)
                    else:
                        unread += 1
                for k in (0, *range(3, 13)):
                    reg.pop(k, None)
            if v is not None:
                s = img.cstr(v)
                if s:
                    refs[f].append(s)
    return refs, scopes, unread


def vtables(img, funcs):
    """{func: {(class, slot)}} from MSVC RTTI: a complete object locator is five words,
    the fourth pointing at the type descriptor, and the word before a table's first slot
    points at the locator."""
    fset, types = set(funcs), {}
    for m in re.finditer(rb'\.\?A[VU][\x21-\x7e]+?@@\0', img.b):
        types[BASE + m.start() - 8] = m.group()[:-1].decode()
    locators = {a: types[img.u32(a + 12)] for a in range(*RDATA, 4)
                if img.u32(a) == 0 and img.u32(a + 12) in types}
    out = collections.defaultdict(set)
    for lo, hi in (RDATA, DATA):
        for a in range(lo, hi, 4):
            cls = locators.get(img.u32(a))
            slot = 0
            while cls and img.u32(a + 4 + 4 * slot) in fset:
                out[img.u32(a + 4 + 4 * slot)].add((undecorate(cls), slot))
                slot += 1
    return out


def undecorate(name):
    """`.?AVInner@Outer@@` -> `Outer::Inner`. Templates are left as they are stored."""
    body = name[4:-2]
    return name if '?' in body or '$' in body else '::'.join(reversed(body.split('@')))


def near(anchors, funcs):
    """Interpolate source files, and measure the rule on the anchors themselves."""
    guessed = {}
    for (a, p), (b, q) in zip(anchors, anchors[1:]):
        if p == q:
            for f in funcs[bisect.bisect_right(funcs, a):bisect.bisect_left(funcs, b)]:
                guessed[f] = p
    trials = [(anchors[i][1] == anchors[i - 1][1]) for i in range(1, len(anchors) - 1)
              if anchors[i - 1][1] == anchors[i + 1][1]]
    return guessed, sum(trials), len(trials)


def read_manual():
    rows = {}
    for n, line in enumerate(open(MANUAL, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line or line.startswith('#'):
            continue
        cols = line.split('\t')
        if len(cols) != 3 or not re.fullmatch(r'8[0-9A-F]{7}', cols[0]):
            sys.exit(f'{MANUAL}:{n}: want ADDRESS<tab>name<tab>evidence')
        if int(cols[0], 16) in rows:
            sys.exit(f'{MANUAL}:{n}: {cols[0]} is listed twice')
        rows[int(cols[0], 16)] = cols[1:]
    return rows


def only(it):
    s = set(it)
    return s.pop() if len(s) == 1 else None


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--game', default=ROOT, help='checkout holding assets/game and ppc/')
    ap.add_argument('--check', action='store_true', help='compare, write nothing')
    args = ap.parse_args()

    try:
        img = Image(os.path.join(args.game, 'assets/game/default_image.bin'))
        mapping = open(os.path.join(args.game, 'ppc/ppc_func_mapping.cpp')).read()
    except OSError as e:
        sys.exit(f'{e}\n(needs the dumped image and a generated ppc/, see CLAUDE.md)')
    funcs = sorted(int(a, 16) for a in re.findall(r'\{ 0x([0-9A-F]{8}), sub_', mapping))

    refs, scopes, unread = scan(img, funcs)
    vt = vtables(img, funcs)
    manual = read_manual()
    stray = [f'{a:08X}' for a in manual if a not in set(funcs)]
    if stray:
        sys.exit(f'{MANUAL}: not a function start: {" ".join(stray)}')

    cpp = {}
    for f in funcs:
        p = only(m.group(1).lower().replace('\\', '/')
                 for m in map(CPP.search, refs.get(f, ())) if m)
        if p:
            cpp[f] = p
    guessed, hit, trials = near(sorted(cpp.items()), funcs)

    rows = {}
    for f in funcs:
        name = level = None
        why = []
        labels = list(dict.fromkeys(scopes.get(f, ())))
        s = only(m.group(1) for m in map(METHOD.search, labels) if m)
        g = only(m.group(1) for m in map(METHOD.match, refs.get(f, ()))
                 if m and not MEMBER.search(m.group(1)))
        if f in manual:
            name, note = manual[f]
            level = 'manual'
            why.append(note)
        elif s:
            name, level = s, 'scope'
        elif g:
            name, level = g, 'log'
        elif len({c for c, _ in vt.get(f, ())}) == 1:
            cls, slot = min(vt[f])
            name, level = f'{cls}::vf{slot}', 'vtable'
        elif f in cpp:
            level = 'file'
        elif f in guessed:
            level = 'near'
        if labels:
            why.append('times: ' + ', '.join(labels))
            level = level or 'label'
        if level:
            rows[f] = [name or '', level, cpp.get(f) or guessed.get(f, ''), why]

    dup = collections.Counter(r[0] for r in rows.values() if r[0])
    lines = ['# GENERATED by tools/symbol_map.py: do not edit. Corrections go in '
             'symbols_manual.tsv.',
             '# What each level is worth: the docstring of the tool, and docs/symbol-map.md.',
             'address\tname\tlevel\tsource\tevidence']
    for f, (name, level, src, why) in sorted(rows.items()):
        if dup[name] > 1:
            why = why + [f'dup={dup[name]}']
        lines.append(f'{f:08X}\t{name}\t{level}\t{src}\t{"; ".join(why)}')
    text = '\n'.join(lines) + '\n'

    # The coverage is part of the result: a name that is missing here means little while
    # most functions have none.
    n = collections.Counter(r[1] for r in rows.values())
    named = sum(1 for r in rows.values() if r[0])
    print(f'{len(funcs)} functions: {named} named, {len(rows) - named} placed without a '
          f'name, {len(funcs) - len(rows)} unknown', file=sys.stderr)
    print('  ' + ', '.join(f'{k} {n[k]}' for k in
                           ('manual', 'scope', 'log', 'vtable', 'label', 'file', 'near')),
          file=sys.stderr)
    print(f'  "near" rule, leave-one-out on known files: {hit} of {trials} right',
          file=sys.stderr)
    print(f'  profiler scope sites: {sum(map(len, scopes.values()))} read, {unread} not',
          file=sys.stderr)

    if args.check:
        same = os.path.exists(OUT) and open(OUT, encoding='utf-8').read() == text
        print('config/symbols.tsv is ' + ('current' if same else 'STALE'), file=sys.stderr)
        sys.exit(not same)
    with open(OUT, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(text)


if __name__ == '__main__':
    main()
