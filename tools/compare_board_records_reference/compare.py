"""Compare 490-word board records. Synthetic/reference consistency, not Xbox proof.
Usage: python compare.py INPUT EXPECTED ACTUAL NEW_REPORT
"""
import hashlib,json,struct,sys
from pathlib import Path
inp,expected,actual,report=map(Path,sys.argv[1:])
if report.exists():raise SystemExit('Refusing existing report')
data=inp.read_bytes();a=expected.read_bytes();b=actual.read_bytes()
if not data or len(data)%108:raise SystemExit('Bad 27-word input rows')
count=len(data)//108
if len(a)!=count*490*4 or len(b)!=len(a):raise SystemExit('Output record count/length mismatch')
wa=struct.unpack('<%dI'%(len(a)//4),a);wb=struct.unpack('<%dI'%(len(b)//4),b)
diff=[(i,x,y) for i,(x,y) in enumerate(zip(wa,wb)) if x!=y]
zero=[x for x in diff if (x[1]&0x7fffffff)==0 and (x[2]&0x7fffffff)==0]
result=dict(cases=count,words=len(wa),exact_cases=count-len(set(i//490 for i,x,y in diff)),exact_words=len(wa)-len(diff),zero_sign_words=len(zero),numeric_words=len(diff)-len(zero),input_sha256=hashlib.sha256(data).hexdigest(),expected_sha256=hashlib.sha256(a).hexdigest(),actual_sha256=hashlib.sha256(b).hexdigest(),first_differences=[dict(case=i//490,word=i%490,expected=f'{x:08X}',actual=f'{y:08X}') for i,x,y in diff[:20]],origin='unchanged Rust reference; not hardware Xbox capture')
report.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
