#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prepare missing city renderer packages from owned archives via the read-only reference converter."""
from pathlib import Path
import argparse,sys,json
p=argparse.ArgumentParser();p.add_argument('--data',type=Path,default=Path('../data'));p.add_argument('--reference',type=Path,default=Path('../skate 3 recomp'));a=p.parse_args()
repo=Path(__file__).resolve().parents[2];root=repo/'private/missions/city-maps';root.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,str(a.reference.resolve()))
from tools.asset_pipeline.install import convert_map
work=root/'work';maps=root/'maps';stage=root/'stage'
for path in (work,maps,stage):path.mkdir(parents=True,exist_ok=True)
for name in ('DownTown','Industrial','SkateSchool'):
 target=maps/(name+'.skate')
 if target.is_file():print('Existing package preserved:',target,flush=True);continue
 archive=a.data.resolve()/'content'/('worldDIST_'+name+'.big')
 if not archive.is_file():raise RuntimeError('Missing owned district archive: '+str(archive))
 entry=convert_map(archive,work,maps,stage,None,None,lambda text:print(text,flush=True))
 (root/(name+'.json')).write_text(json.dumps(entry,indent=2)+'\n')
 print('READY',target,flush=True)
