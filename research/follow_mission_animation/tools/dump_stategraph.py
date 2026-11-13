#!/usr/bin/env python3
"""Flatten the stock Action/Motion stategraph XML (with includes expanded) into a state table (read-only research aid, R0 / U-01).

Reads private/stock/data/state/<Graph>_OnBoard.xml and its include tree. For every <state> (path = parent/child names) it lists the
conditions mentioned in its activation expression, its transitions (target, priority, mentioned conditions) and its PlayAnimation /
blend behaviours with every authored attribute (transType, time, anim, transitionUnder, ...). Output (decoded game data) goes to
research/private/follow_mission_animation/ only; never commit it.

  python -I dump_stategraph.py MotionGraph_OnBoard [--only Riding,Push,Brake,Kickturn]
"""
import argparse, os, sys
import xml.etree.ElementTree as ET

BS = chr(92)
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'))
STATE_DIR = os.path.join(ROOT, 'private', 'stock', 'data', 'state')
OUT_DIR = os.path.join(ROOT, 'research', 'private', 'follow_mission_animation')


def load(path):
    import re
    text = open(path, encoding='utf-8', errors='replace').read()
    text = re.sub(r'<!--.*?-->', '', text, flags=re.S)  # some stock comments contain '--' runs (invalid XML)
    # includes are bare fragments with several roots; wrap them
    try:
        return list(ET.fromstring('<wrap>' + text + '</wrap>'))
    except ET.ParseError as e:
        raise SystemExit('%s: %s' % (path, e))


def expand(elem):
    """Replace <include filename=...> by the included top-level elements, recursively."""
    out = []
    for child in list(elem):
        if child.tag == 'include':
            fn = child.get('filename', '').replace(BS, os.sep)
            target = os.path.join(STATE_DIR, fn)
            if not os.path.exists(target):
                print('missing include (skipped):', fn, file=sys.stderr)
                continue
            for sub in load(target):
                holder = ET.Element('x')
                holder.append(sub)
                expand(holder)
                out.extend(list(holder))
        else:
            expand(child)
            out.append(child)
    elem[:] = out


def conds(e):
    names = []
    for c in e.iter('condition'):
        extra = ','.join('%s=%s' % (k, v) for k, v in c.attrib.items() if k != 'name')
        names.append(c.get('name') + ('(' + extra + ')' if extra else ''))
    return names


def walk(state, path, rows):
    me = path + '/' + state.get('name', '?')
    row = {'path': me, 'attrs': dict(state.attrib), 'cond': [], 'trans': [], 'anim': []}
    for ch in list(state):
        if ch.tag == 'expression':
            row['cond'] += conds(ch)
        elif ch.tag == 'transition':
            row['trans'].append('->%s [%s] if %s' % (ch.get('target'), ch.get('priority', ''), ' '.join(conds(ch))))
        elif ch.tag == 'behaviour' and ch.get('name') in ('PlayAnimation', 'PlayBlend', 'PlayTree', 'ChannelBlend', 'OverideNextAnimTransition'):
            row['anim'].append(ch.get('name') + ' ' + ' '.join('%s=%s' % kv for kv in ch.attrib.items() if kv[0] != 'name'))
    rows.append(row)
    for ch in list(state):
        if ch.tag == 'state':
            walk(ch, me, rows)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('graph')
    ap.add_argument('--only', default='')
    a = ap.parse_args()
    root = ET.Element('x')
    for e in load(os.path.join(STATE_DIR, a.graph + '.xml')):
        root.append(e)
    expand(root)
    rows = []
    for st in root:
        if st.tag == 'state':
            walk(st, '', rows)
    keys = [k.lower() for k in a.only.split(',') if k]
    os.makedirs(OUT_DIR, exist_ok=True)
    out = os.path.join(OUT_DIR, 'stategraph_%s%s.txt' % (a.graph, '_filtered' if keys else ''))
    n = 0
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        for r in rows:
            if keys and not any(k in r['path'].lower() for k in keys):
                continue
            n += 1
            f.write('STATE %s %s\n' % (r['path'], ' '.join('%s=%s' % kv for kv in r['attrs'].items() if kv[0] != 'name')))
            if r['cond']:
                f.write('  when ' + ' '.join(r['cond']) + '\n')
            for t in r['trans']:
                f.write('  ' + t + '\n')
            for an in r['anim']:
                f.write('  ' + an + '\n')
    print(out, '%d of %d states' % (n, len(rows)))


if __name__ == '__main__':
    main()
