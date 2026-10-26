"""Word-exact comparison of private skater drive dumps.
Usage: python compare.py CPP_DUMP RUST_DUMP JSON_REPORT
Reports raw words separately from zero-sign-only differences. Detailed reports
contain game-derived values; keep them in ignored private/research/private.
"""
import hashlib,json,struct,sys
from pathlib import Path
formats={'SKATER_DRIVE':(2,24,144),'SKATER_TARGET':(1,18,4),'SKATER_DYNAMICS':(2,10,36)}
def load(path):
    out={}
    for line in Path(path).read_text(encoding='utf-8-sig').splitlines():
        t=line.split()
        if not t or t[0] not in formats:continue
        ids,words,_=formats[t[0]]
        if len(t)!=1+ids+words:raise ValueError('Wrong dump length '+str(t[:4]))
        key=(t[0],)+tuple(int(v) for v in t[1:1+ids])
        if key in out:raise ValueError('Duplicate record '+str(key))
        out[key]=[int(w,16) for w in t[1+ids:]]
    for label,(_,_,count) in formats.items():
        if sum(k[0]==label for k in out)!=count:raise ValueError('Missing records '+label)
    return out
a,b=load(sys.argv[1]),load(sys.argv[2])
if a.keys()!=b.keys():raise ValueError('Record identities differ')
f=lambda w:struct.unpack('>f',struct.pack('>I',w))[0]
report={}
for label in formats:
    r={'records':0,'words':0,'exact':0,'zero_sign':0,'numeric':0,'differences':[]}
    left=bytearray();right=bytearray()
    for key in sorted(k for k in a if k[0]==label):
        r['records']+=1
        for i,(x,y) in enumerate(zip(a[key],b[key])):
            r['words']+=1;left.extend(struct.pack('<I',x));right.extend(struct.pack('<I',y))
            if x==y:r['exact']+=1;continue
            kind='zero_sign' if ((x|y)&0x7fffffff)==0 else 'numeric';r[kind]+=1
            r['differences'].append({'identity':key[1:],'byte':4*i,'cpp':f'{x:08x}','rust':f'{y:08x}','cpp_float':f(x),'rust_float':f(y)})
    r['cpp_sha256']=hashlib.sha256(left).hexdigest();r['rust_sha256']=hashlib.sha256(right).hexdigest();report[label]=r
Path(sys.argv[3]).write_text(json.dumps(report,indent=2)+'\n')
for label,r in report.items():
    print(label,json.dumps({k:v for k,v in r.items() if k!='differences'}))
    for difference in r['differences'][:6]:print(difference)
