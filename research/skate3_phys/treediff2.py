"""Whitespace/format-insensitive Rust tree diff. Usage: treediff2.py A B [--show file]"""
import difflib, os, re, sys
A, B = sys.argv[1], sys.argv[2]
show = sys.argv[4] if len(sys.argv) > 4 and sys.argv[3] == "--show" else None
comment = re.compile(r"//[^\n]*")
def stmts(path):
    t = open(path, encoding="utf-8", errors="replace").read()
    t = comment.sub("", t)
    t = re.sub(r"\s+", "", t)
    t = t.replace("crate::skate3_native::", "crate::").replace("skate3_core::", "skate_core::").replace("skate3_data::", "skate_data::").replace("skate3_dynamics::", "skate_dynamics::").replace("Skate3PhysicsState", "GamePhysics").replace("Skate3ControllerState", "SkaterRuntime")
    parts = [p for p in re.split(r"(?<=[;{}])", t) if p]
    # drop use/mod lines
    return [p for p in parts if not re.match(r"^(pub(\([a-z:]+\))?)?(use|mod)[A-Za-z_:{]", p)]
rows = []
for root, _, files in os.walk(A):
    for f in files:
        if not f.endswith(".rs"):
            continue
        pa = os.path.join(root, f)
        rel = os.path.relpath(pa, A)
        pb = os.path.join(B, rel)
        if not os.path.exists(pb):
            rows.append((-1, rel)); continue
        a, b = stmts(pa), stmts(pb)
        if a == b:
            continue
        d = [l for l in difflib.unified_diff(a, b, lineterm="", n=0) if l[:1] in "+-" and not l.startswith(("+++", "---"))]
        rows.append((len(d), rel))
        if show and rel.replace("\\", "/") == show:
            print("\n".join(d)); sys.exit()
for root, _, files in os.walk(B):
    for f in files:
        if f.endswith(".rs"):
            rel = os.path.relpath(os.path.join(root, f), B)
            if not os.path.exists(os.path.join(A, rel)):
                rows.append((-2, rel))
rows.sort(reverse=True)
for n, rel in rows:
    print(n, rel)
