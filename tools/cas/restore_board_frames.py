"""Restore original owned board tangent/binormal streams without changing geometry.

S3SKTR10 retains V3 rigid ownership/bind/settings and uses V5 native frame lanes.
All vertices must match original position, normal and UV; no guessed frames.
"""
import argparse,hashlib,json,struct,sys
from pathlib import Path

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--setup-source',type=Path,required=True)
    ap.add_argument('--game-root',type=Path,required=True)
    ap.add_argument('--input',type=Path,default=Path('private/retail-board/board.s3skater'))
    ap.add_argument('--out',type=Path,default=Path('private/retail-board/board-nativeframes.s3skater'))
    a=ap.parse_args();sys.dont_write_bytecode=True
    sys.path[:0]=[str(a.setup_source),str(a.setup_source/'tools/vendor/skate3_anim')]
    from tools.owned_game.big import BigArchive
    import rx2_skeleton
    import tempfile
    manifest=json.loads((a.setup_source/'tools/default_skater_retail_manifest.json').read_text())
    archive=BigArchive(a.game_root/'data/content/createacharacter.big')
    frames=[];sources={};root=None
    def key(p,n,uv):return tuple(round(float(x),4) for x in (*p,*n,*uv))
    with tempfile.TemporaryDirectory(prefix='s3-board-frame-') as tmp:
        for c in manifest['components']:
            if not c['slot'].startswith('Skate'):continue
            entry=next(e for e in archive.entries if e.path.lower().endswith('/'+c['slot'].lower()+'/0x'+c['model_id'].lower()+'.rx2'))
            raw=archive.read(entry);sha=hashlib.sha256(raw).hexdigest()
            if sha.lower()!=manifest['model_sha256'][c['model_id']].lower():raise ValueError('Source hash mismatch')
            sources[c['slot']]=sha;path=Path(tmp)/(c['slot']+'.rx2');path.write_bytes(raw);model=rx2_skeleton.parse_rx2(str(path))
            if c['slot']=='SkateBoard':root=next(b['bind_pos'] for b in model['bones'] if b['name'].lower()=='skateboard_root')
            for mesh in model['meshes']:
                for i in mesh['indices']:
                    p=[mesh['positions'][i][j]-root[j] for j in range(3)]
                    frames.append((key(p,mesh['normals'][i],mesh['uvs'][i]),(*mesh['tangents'][i],*mesh['binormals'][i])))
    raw=bytearray(a.input.read_bytes());assert raw[:8]==b'S3SKTR03'
    count=struct.unpack_from('<I',raw,8)[0]
    if count!=len(frames):raise ValueError('Source topology count mismatch')
    for i in range(count):
        at=24+56*i;v=struct.unpack_from('<10fI2f4b',raw,at);k=key(v[:3],v[3:6],v[6:8])
        if k!=frames[i][0]:raise ValueError('Vertex/order does not match source: '+str(i))
        f=frames[i][1];struct.pack_into('<3f',raw,at+12,*f[:3]);struct.pack_into('<3f',raw,at+44,*f[3:])
    raw[:8]=b'S3SKTR10';a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_bytes(raw)
    report=dict(source_models=sources,vertices=count,matched=count,geometry_uv_material_texture_bind_bytes_preserved=True,input_sha256=hashlib.sha256(a.input.read_bytes()).hexdigest(),output_sha256=hashlib.sha256(raw).hexdigest())
    a.out.with_suffix('.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
if __name__=='__main__':main()
