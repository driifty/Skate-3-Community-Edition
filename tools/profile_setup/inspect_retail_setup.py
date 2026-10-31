#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read original new-career APT programs; keep game-derived output private.

Uses the locally supplied read-only reference inspector; no reference edits.
This parses authored presentation. Native flow, profile/storage and keyboard
ownership must be traced separately; names alone are not behavioral proof.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys

SCREENS=('bootflow/welcomescreen','TeamSkater_Selection/team_management',
         'TeamSkater_Selection/team_management_boot','cas/createskater')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--screens',type=Path,default=Path('work/retail-ui/authored/source/screens'))
    parser.add_argument('--out',type=Path,default=Path('private/profile-setup'))
    args=parser.parse_args()
    if 'private' not in args.out.resolve().parts:raise ValueError('Owned actions must remain private')
    sys.dont_write_bytecode=True
    sys.path.insert(0,str(args.reference/'tools/vendor'))
    from skate3_ui.actions import Actions
    from skate3_ui.apt import AptInspector
    args.out.mkdir(parents=True,exist_ok=True)
    manifest=[]
    for name in SCREENS:
        source=args.screens/name
        apt,constants=source.with_suffix('.apt'),source.with_suffix('.const')
        info=AptInspector(apt,constants).inspect()
        actions=Actions(apt.read_bytes(),constants.read_bytes())
        offsets=set()
        def collect(value):
            if isinstance(value,dict):
                if value.get('actions_offset'):offsets.add(value['actions_offset'])
                for child in value.values():collect(child)
            elif isinstance(value,list):
                for child in value:collect(child)
        collect(info)
        streams=[dict(offset=offset,actions=actions.stream(offset)) for offset in sorted(offsets)]
        record=dict(screen=name,source=str(apt),sha256=hashlib.sha256(apt.read_bytes()).hexdigest(),
                    constants_sha256=hashlib.sha256(constants.read_bytes()).hexdigest(),movie=info,streams=streams)
        target=args.out/(source.name+'.json')
        target.write_text(json.dumps(record,indent=2),encoding='utf-8')
        manifest.append(dict(screen=name,file=str(target),sha256=record['sha256'],streams=len(streams)))
        print(name,len(streams),'action streams')
    (args.out/'authored-manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')

if __name__=='__main__':main()
