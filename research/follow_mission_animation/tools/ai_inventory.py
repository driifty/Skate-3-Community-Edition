#!/usr/bin/env python3
"""Inventory of retail AI-skater related functions by class (read-only research aid).

Groups every name in private/symbol-research/fast-names.json whose demangled class/namespace matches the AI skater system
(AI::*, AIPath::*, Sk8::AI, WeightGroup, ObstacleAvoider, Behaviours, AISkaterManager, LivingMan skater slots, Lua ModuleAI, ...)
and prints address, size (distance to the next named address) and short name. Output: research/private/follow_mission_animation/ai_inventory.txt
"""
import bisect, json, os, re, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'))
names = json.load(open(os.path.join(ROOT, 'private', 'symbol-research', 'fast-names.json')))
tab = sorted((int(e['va'], 16), e['name']) for e in names)
keys = [t[0] for t in tab]
pat = re.compile(sys.argv[1] if len(sys.argv) > 1 else r'@AI@Sk8@@|@AIPath@Sk8@@|WeightGroup@AI|ModuleAI@Lua|AISkater|AIController|PathController|FollowPath|WanderBehavior|ai_skater|ai_characters|SkateWith|Skate_With|SkaterAsset|SkaterManager@Sk8|ObstacleAvoider', re.I)
rows = []
for i, (a, n) in enumerate(tab):
    if not pat.search(n) or n.startswith('??_7') or n.startswith('a'):
        continue
    nxt = tab[i + 1][0] if i + 1 < len(tab) else a
    m = re.match(r'\?([^@]+)@([^@]+)@', n)
    cls = m.group(2) if m else '-'
    rows.append((cls, a, nxt - a, (m.group(1) if m else n)[:80]))
rows.sort()
out = os.path.join(ROOT, 'research', 'private', 'follow_mission_animation', 'ai_inventory.txt')
os.makedirs(os.path.dirname(out), exist_ok=True)
with open(out, 'w') as f:
    last = None
    for cls, a, sz, nm in rows:
        if cls != last:
            f.write('\n## %s\n' % cls)
            last = cls
        f.write('%08X %6d %s\n' % (a, sz, nm))
print(out, len(rows), 'functions;', len({r[0] for r in rows}), 'classes')
