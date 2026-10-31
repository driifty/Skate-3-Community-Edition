"""Add binding metadata to existing owned native character banks.

Older generator outputs omitted the constant-register names. Recover only
unique, exact matches to their declared input data; leave all shader inputs
and images unchanged. Future generate_character_shader.py outputs include it.
"""
import argparse
import json
from pathlib import Path
import struct


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('sidecar',type=Path);ap.add_argument('inputs',type=Path);ap.add_argument('out',type=Path)
    a=ap.parse_args();data=bytearray(a.sidecar.read_bytes());inputs=json.loads(a.inputs.read_text())
    if data[:8]!=b'S3MATX01':raise ValueError('Unexpected sidecar')
    sun=struct.pack('<4f',*inputs['authored_sun']['normalized_direction'],0)
    sh=b''.join(struct.pack('<4f',*r['value'],0) for r in inputs['default_sh']['rows'])
    at=12;changed=0
    for _ in range(struct.unpack_from('<I',data,8)[0]):
        n=struct.unpack_from('<H',data,at)[0];at+=2+n
        kind,w,h,length=struct.unpack_from('<4I',data,at);at+=16
        if kind==4:
            if struct.unpack_from('<I',data,at+32)[0]!=0x53334e31:raise ValueError('Unknown bank schema')
            def matches(pattern):return [(i-128)//16 for i in range(128,128+1024*4-len(pattern)+1,16) if data[at+i:at+i+len(pattern)]==pattern]
            suns,shs=matches(sun),matches(sh)
            if len(suns)!=1 or len(shs)>1:raise ValueError('Ambiguous declared constants')
            struct.pack_into('<III',data,at+16*4,suns[0]+1,shs[0]+1 if shs else 0,9 if shs else 0);changed+=1
        at+=length
    if at!=len(data):raise ValueError('Trailing sidecar data')
    a.out.write_bytes(data);print('Added scene bindings to',changed,'native banks')


if __name__=='__main__':main()
