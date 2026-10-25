import argparse,hashlib,json,struct
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('cpp',type=Path);p.add_argument('rust',type=Path);p.add_argument('input',type=Path);p.add_argument('--report',type=Path);p.add_argument('--withhold',action='store_true');a=p.parse_args()
left,right,source=a.cpp.read_bytes(),a.rust.read_bytes(),a.input.read_bytes()
count=struct.unpack_from('>I',source,8)[0];stride=176
assert source[:8]==b'SK3CAP01' and len(source)==12+count*213*4 and len(left)==len(right)==count*stride*4
zero=other=flips=exact_cases=0;first=[]
for case in range(count):
    l=struct.unpack_from('>176I',left,case*stride*4);r=struct.unpack_from('>176I',right,case*stride*4)
    exact_cases+=l==r;flips+=l[140]!=r[140]
    for w,(x,y) in enumerate(zip(l,r)):
        if x==y:continue
        z=(x&0x7fffffff)==(y&0x7fffffff)==0;zero+=z;other+=not z
        if len(first)<8:first.append(dict(case=case,word=w,cpp=f'{x:08x}',rust=f'{y:08x}'))
report=dict(cases=count,words=count*stride,exact_cases=exact_cases,zero_sign=zero,numeric_or_metadata=other,feature_count_flips=flips,
    input_sha256=hashlib.sha256(source).hexdigest(),cpp_sha256=hashlib.sha256(left).hexdigest(),rust_sha256=hashlib.sha256(right).hexdigest(),first_mismatches='withheld: game-derived input' if a.withhold else first)
text=json.dumps(report,indent=2);print(text)
if a.report:
    with a.report.open('x') as out:out.write(text+'\n')
raise SystemExit(4 if zero or other else 0)
