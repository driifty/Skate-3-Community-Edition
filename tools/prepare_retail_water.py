"""Extract verified Skate 3 TU3 PCA water tables from an owned mapped image."""
import argparse,hashlib
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('image',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
if 'private' not in a.output.parts:raise SystemExit('Output must be under private/')
if a.output.exists():raise SystemExit('Refusing to overwrite output')
b=a.image.read_bytes();data=[]
for va,size,digest in [(0x830118D8,360,'61bf7349e54e80728f1ea090738445f14a45f62de7891a1b2e445c2f1f8cedac'),(0x83011A40,2880,'5dff5c61a6f9a4fcb002d9d808a653309660229d9efc94fe4c468355ba7efb58')]:
 v=b[va-0x82000000:va-0x82000000+size]
 if hashlib.sha256(v).hexdigest()!=digest:raise SystemExit(f'TU3 water table mismatch at {va:08X}; refusing different image')
 data.append(v)
a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_bytes(b'S3WATER1'+b''.join(data));print('Verified TU3 PCA water tables:',a.output)
