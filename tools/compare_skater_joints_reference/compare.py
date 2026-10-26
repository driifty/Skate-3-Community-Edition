"""Compare SKATER_JOINT record dumps; report each differing guest word.
Usage: python compare.py CPP_DUMP RUST_DUMP NEW_JSON_REPORT
Private input dumps stay outside Git. No tolerance is used to call words exact.
"""
import hashlib,json,struct,sys
from pathlib import Path
def load(path):
    records=[]
    for line in Path(path).read_text(encoding='utf-8-sig').splitlines():
        s=line.split()
        if len(s)==40 and s[0]=='SKATER_JOINT':
            records.append(([int(x) for x in s[1:4]],[int(x,16) for x in s[4:]]))
    if len(records)!=22:raise ValueError('Need 22 complete joint records')
    return records
a,b=load(sys.argv[1]),load(sys.argv[2]);report={'records':22,'words':792,'exact':0,'zero_sign':0,'numeric':0,'differences':[]}
def f(w):return struct.unpack('>f',struct.pack('>I',w))[0]
for (ids,aw),(other,bw) in zip(a,b):
    if ids!=other:raise ValueError('Joint order/topology differs')
    for k,(x,y) in enumerate(zip(aw,bw)):
        if x==y:report['exact']+=1;continue
        kind='zero_sign' if ((x|y)&0x7fffffff)==0 else 'numeric';report[kind]+=1
        report['differences'].append({'joint':ids[0],'record':'parameters' if k<16 else 'frames','byte':(k if k<16 else k-16)*4,'cpp':f'{x:08x}','rust':f'{y:08x}','cpp_float':f(x),'rust_float':f(y)})
for name,records in [('cpp',a),('rust',b)]:
    data=b''.join(struct.pack('<I',w) for _,words in records for w in words)
    report[name+'_sha256']=hashlib.sha256(data).hexdigest()
Path(sys.argv[3]).write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({k:v for k,v in report.items() if k!='differences'},indent=2))
for d in report['differences'][:12]:print(d)
