"""Word-exact comparison of the raw world-contact differential outputs."""
import argparse, collections, hashlib, json, struct, sys
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('cpp',type=Path);p.add_argument('rust',type=Path);p.add_argument('input',type=Path)
p.add_argument('--report',type=Path);p.add_argument('--withhold',action='store_true')
args=p.parse_args();left,right,source=args.cpp,args.rust,args.input
l, r, data = left.read_bytes(), right.read_bytes(), source.read_bytes()
count, = struct.unpack_from('>I',data,8)
stride = 11+64+3200+3264
assert len(l)==len(r)==count*stride*4
zero = other = decisions = 0
by_field=collections.Counter()
first = []
for i, ((a,), (b,)) in enumerate(zip(struct.iter_unpack('>I',l),struct.iter_unpack('>I',r))):
    if a==b: continue
    z=(a&0x7fffffff)==(b&0x7fffffff)==0
    zero+=z;other+=not z;decisions+=i%stride<11
    w=i%stride
    if w<11: field='state'
    else:
        base,word=('producer',w-11) if w<75 else (('buffer',(w-75)%64) if w<3275 else ('flushed',(w-3275)%64))
        field=base+('.tangent0' if 12<=word<=14 else '.tangent1' if 16<=word<=18 else '.other')
    by_field[field]+=1
    if len(first)<12:first.append(dict(case=i//stride,word=i%stride,cpp=f'{a:08x}',rust=f'{b:08x}'))
report=dict(cases=count,words=count*stride,exact=l==r,zero_sign=zero,numeric_or_metadata=other,decision_words=decisions,by_field=dict(by_field),
    input_sha256=hashlib.sha256(data).hexdigest(),cpp_sha256=hashlib.sha256(l).hexdigest(),rust_sha256=hashlib.sha256(r).hexdigest(),first_mismatches='withheld: game-derived geometry' if args.withhold else first)
text=json.dumps(report,indent=2)
print(text)
if args.report:
    with args.report.open('x') as f:f.write(text+'\n')
sys.exit(4 if zero or other else 0)
