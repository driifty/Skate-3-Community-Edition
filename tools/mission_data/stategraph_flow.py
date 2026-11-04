"""Stategraph handlers -> Lua call sequences (Module.Method(args)), resolving constants per prototype."""
import json, re, os, sys
root = 'private/mission-data'
d = json.load(open(f'{root}/stategraphs.json', encoding='utf8'))
want = sys.argv[1] if len(sys.argv) > 1 else 'challenges/objectives_shared/'

def calls_of(txt):
    out = []
    K = {}
    reg = {}  # register -> description
    for line in open(txt, encoding='utf8'):
        km = re.match(r"\s*K\[(\d+)\] = (.*)$", line)
        if km:
            K[int(km.group(1))] = km.group(2).strip(); continue
        if 'PROTOTYPE' in line:
            K = {}; reg = {}; continue
        im = re.match(r"\s*\d+ (\w+)\s+A=(-?\d+) B=(-?\d+) C=(-?\d+) Bx=(-?\d+)", line)
        if not im: continue
        op, A, B, C, Bx = im.group(1), *map(int, im.groups()[1:])
        rk = lambda x: K.get(x - 256, '?').strip("'") if x >= 256 else reg.get(x, 'r%d' % x)
        if op == 'GETGLOBAL': reg[A] = K.get(Bx, '?').strip("'")
        elif op == 'GETTABLE': reg[A] = reg.get(B, 'r%d' % B) + '.' + rk(C)
        elif op == 'LOADK': reg[A] = K.get(Bx, '?')
        elif op == 'LOADBOOL': reg[A] = 'true' if B else 'false'
        elif op == 'LOADNIL': reg[A] = 'nil'
        elif op == 'MOVE': reg[A] = reg.get(B, 'r%d' % B)
        elif op == 'SELF': reg[A] = reg.get(B, 'r%d' % B) + ':' + rk(C)
        elif op == 'CALL':
            fn = reg.get(A, 'r%d' % A)
            args = [str(reg.get(A + i, '?'))[:36] for i in range(1, B)] if B > 0 else ['...']
            out.append(f"{fn}({','.join(args)})")
            reg[A] = f'ret({fn})'
    return out

rows = {}
for g in d:
    name = g.get('name', '')
    if not name.startswith(want): continue
    for f in g.get('fields', {}).values():
        if not isinstance(f, dict): continue
        for l in f.get('logic', []):
            txt = f'{root}/' + l.replace('.luac', '.txt')
            if os.path.exists(txt): rows[(name[len(want):], os.path.basename(l)[:8])] = calls_of(txt)
for (state, h), calls in sorted(rows.items()):
    keep = [c for c in calls if not c.startswith('print(') and not c.startswith('string.format') and not c.startswith('Debug')]
    print(f'{state} [{h}]')
    print('    ' + ' ; '.join(keep)[:2500])
