#!/usr/bin/env python3
"""Read-only retail lookup helper for the follow-mission animation audit.

Nothing here modifies the game, the IDA databases or the repository sources. It reads:
  * private/symbol-research/fast-names.json   (names exported from the user's partially symbolised TU3 IDB)
  * private/menu/tu3-mapped.bin               (the mapped candidate TU3 image, base 0x82000000)
  * work/ppc-listing-build/Release/skate3_ppc_listing.exe (tools/ppc_listing; PowerPC/VMX128 disassembler)
Disassembly output is written under research/private/follow_mission_animation/ (git-ignored; never commit).

Usage (run from the repository root, python -I):
  retail_lookup.py names <regex> [limit]
  retail_lookup.py list  <start> <end> [label]       disassemble a range to research/private/follow_mission_animation/<label>.txt
  retail_lookup.py calls <start> <end>               direct bl / tail-b targets inside the range, with names
  retail_lookup.py xref  <hexaddr> [...]             lis+addi/ori pairs and data pointers to an address
  retail_lookup.py str   <hexaddr>                   NUL-terminated string at an address
  retail_lookup.py word  <hexaddr> [count]           big-endian words at an address

Reverse-engineered names come from the user's symbol database; they are not retail-shipped symbols.
"""
import bisect, json, os, re, struct, subprocess, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
NAMES = os.path.join(ROOT, 'private', 'symbol-research', 'fast-names.json')
IMAGE = os.path.join(ROOT, 'private', 'menu', 'tu3-mapped.bin')
LISTER = os.path.join(ROOT, 'work', 'ppc-listing-build', 'Release', 'skate3_ppc_listing.exe')
OUT = os.path.join(ROOT, 'research', 'private', 'follow_mission_animation')
BASE = 0x82000000

_names = None
_keys = None


def load_names():
    global _names, _keys
    if _names is None:
        data = json.load(open(NAMES))
        _names = sorted((int(e['va'], 16), e['name']) for e in data)
        _keys = [t[0] for t in _names]
    return _names


def short(name):
    m = re.match(r'\?([^@]+)@([^@]+)@', name)
    return (m.group(2) + '::' + m.group(1)) if m else name


def nm(addr):
    load_names()
    i = bisect.bisect_right(_keys, addr) - 1
    if i < 0:
        return '?'
    base, name = _names[i]
    s = short(name)
    return s if base == addr else '%s+0x%X' % (s, addr - base)


def image():
    return open(IMAGE, 'rb').read()


def cmd_names(args):
    pat = re.compile(args[0], re.I)
    limit = int(args[1]) if len(args) > 1 else 100
    n = 0
    for a, name in load_names():
        if pat.search(name):
            print('%08X %s' % (a, name))
            n += 1
            if n >= limit:
                break


def cmd_list(args):
    start, end = args[0], args[1]
    label = args[2] if len(args) > 2 else 'lst_%s_%s' % (start, end)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, label + '.txt')
    text = subprocess.run([LISTER, IMAGE, '82000000', start, end], capture_output=True, text=True, check=True).stdout
    open(path, 'w').write(text)
    print(path, len(text.splitlines()), 'instructions')
    return path


def cmd_calls(args):
    lo, hi = int(args[0], 16), int(args[1], 16)
    text = subprocess.run([LISTER, IMAGE, '82000000', args[0], args[1]], capture_output=True, text=True, check=True).stdout
    for line in text.splitlines():
        p = line.split(None, 2)
        if len(p) < 3 or p[1] not in ('bl', 'b') or not p[2].startswith('0x'):
            continue
        a, t = int(p[0], 16), int(p[2].split()[0], 16)
        if p[1] == 'bl' or not (lo <= t < hi):
            print('%08X %-2s %08X %s' % (a, p[1], t, nm(t)))


def cmd_xref(args):
    img = image()
    for t in args:
        target = int(t, 16)
        print('== xrefs to %08X' % target)
        pat = struct.pack('>I', target)
        pos = 0
        while True:
            i = img.find(pat, pos)
            if i < 0:
                break
            if i % 4 == 0:
                print('  ptr  %08X %s' % (BASE + i, nm(BASE + i)))
            pos = i + 1
        hi = ((target + 0x8000) >> 16) & 0xFFFF
        lo = target & 0xFFFF
        hi_ori = target >> 16
        for off in range(0, len(img) - 4, 4):
            w = struct.unpack_from('>I', img, off)[0]
            if (w >> 26) == 15 and ((w >> 16) & 31) == 0 and (w & 0xFFFF) in (hi, hi_ori):
                rd = (w >> 21) & 31
                for k in range(1, 14):
                    if off + 4 * k + 4 > len(img):
                        break
                    x = struct.unpack_from('>I', img, off + 4 * k)[0]
                    if (x >> 26) == 14 and ((x >> 16) & 31) == rd and (x & 0xFFFF) == lo and (w & 0xFFFF) == hi:
                        print('  addi %08X %s' % (BASE + off, nm(BASE + off)))
                        break


def cmd_str(args):
    o = int(args[0], 16) - BASE
    print(image()[o:o + 200].split(b'\0')[0].decode('latin1'))


def cmd_word(args):
    o = int(args[0], 16) - BASE
    n = int(args[1]) if len(args) > 1 else 4
    img = image()
    print(' '.join('%08X' % struct.unpack_from('>I', img, o + 4 * i)[0] for i in range(n)))


if __name__ == '__main__':
    cmds = {'names': cmd_names, 'list': cmd_list, 'calls': cmd_calls, 'xref': cmd_xref, 'str': cmd_str, 'word': cmd_word}
    if len(sys.argv) < 3 or sys.argv[1] not in cmds:
        print(__doc__)
        sys.exit(2)
    cmds[sys.argv[1]](sys.argv[2:])
