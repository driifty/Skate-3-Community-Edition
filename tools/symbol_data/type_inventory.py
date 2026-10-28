#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Export supplied IDA type records and cross-check names against owned VLT hashes."""
import argparse
import collections
import importlib.util
import json
from pathlib import Path
import sys
sys.dont_write_bytecode=True


def write(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(json.dumps(data,ensure_ascii=True,indent=2)+'\n',encoding='utf-8')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--input-dir',type=Path,required=True)
    p.add_argument('--reader-dir',type=Path,required=True)
    p.add_argument('--python-idb-dir',type=Path,required=True)
    p.add_argument('--vlt-reader',type=Path,required=True)
    p.add_argument('--out',type=Path,default=Path('private/symbol-research'))
    a=p.parse_args();repo=Path(__file__).resolve().parents[2];out=a.out.resolve()
    assert out.is_relative_to(repo/'private')
    sys.path[:0]=[str(a.reader_dir.resolve()),str(a.python_idb_dir.resolve())]
    import idblib,idb.typeinf
    from idb.analysis import create_pstring_list
    spec=importlib.util.spec_from_file_location('owned_vlt',a.vlt_reader);vlt=importlib.util.module_from_spec(spec);spec.loader.exec_module(vlt)
    class RawTIL(idb.typeinf.TIL):
        def deserialize_bucket(self,bucket):pass
    summaries=[];full=[];full_til=None
    for name in ['sk83_tu3_base','sk83_tu3']:
        with (a.input_dir/(name+'.i64')).open('rb') as f:
            db=idblib.IDBFile(f);payload=db.getpart(4).read()
            til=RawTIL(wordsize=8);consumed=til.vsParse(payload)
            assert consumed==len(payload)
            rows=[]
            for kind in ['syms','types','macros']:
                for t in getattr(til,kind).defs:
                    rows.append({'bucket':kind,'ordinal':t.ordinal,'name':t.name,'type_raw':t.type_info.hex(),'fields_raw':t.fields_buf.hex(),'comment':t.cmt,'field_comments_raw':t.fieldcmts.hex(),'sclass':t.sclass})
            write(out/(name+'-types.json'),rows)
            summaries.append({'database':name,'til_bytes':len(payload),'exact_consumption':True,'format':til.format,'flags':til.flags,'symbol_records':len(til.syms.defs),'type_records':len(til.types.defs)})
            if name=='sk83_tu3':full=rows;full_til=til
    candidates=collections.defaultdict(list);selected_types=[];enums=[];errors=[];parser_gaps=[]
    symbol_values=collections.defaultdict(list)
    for row in full:
        if row['bucket']=='syms':symbol_values[row['name']].append(row['ordinal'])
    for row in full:
        if row['bucket']!='types':continue
        try:fields=create_pstring_list(bytes.fromhex(row['fields_raw']))
        except Exception as e:
            errors.append({'ordinal':row['ordinal'],'stage':'fields','error':str(e)});continue
        for field in set(fields):
            if field and field.isascii():
                candidates[f'{vlt.hash64(field):016X}'].append({'name':field,'type':row['name'],'ordinal':row['ordinal']})
        relevant=any(word in row['name'] for word in ['Sk8::HUD::','Sk8::Score::','Sk8::FE::','Sk8::Challenge::','ChallengeRuntime::','Attrib::Gen::scoring','Attrib::Gen::challenge','Attrib::Gen::fe_hudstate','Attrib::Gen::progression'])
        if relevant:
            selected_types.append(dict(row,field_names=fields,layout_note='Names/order retained; byte offsets and sizeof are not computed by this reader.'))
        raw=bytes.fromhex(row['type_raw'])
        if relevant and raw and raw[0]&0x3f==0x2d:
            try:
                t=idb.typeinf.create_tinfo(full_til,raw,fields,[],name=row['name'])
                mask=t.type_details.calc_mask(full_til)
                members=[{'name':m.name,'value':m.value&mask} for m in t.type_details.members]
                bitfield=bool(t.type_details.bte & 0x10)
                if bitfield:
                    parser_gaps.append({'enum':row['name'],'issue':'Reference enum bitfield decoder is incomplete; use original unique TIL symbol values, not its computed deltas.'})
                    for member in members:
                        values=symbol_values.get(member['name'],[])
                        member['unverified_decoder_value']=member['value']
                        member['value']=(values[0]&mask) if len(values)==1 else None
                enums.append({'name':row['name'],'ordinal':row['ordinal'],'mask':mask,'bitfield':bitfield,'value_source':'TIL symbol ordinal' if bitfield else 'decoded enum deltas, wrapped to declared width','members':members})
            except Exception as e:errors.append({'ordinal':row['ordinal'],'stage':'enum','error':str(e)})
    schema=json.loads((repo/'private/mission-data/schema.json').read_text(encoding='utf-8'))
    crosswalk=[]
    for cls in schema:
        for field in cls['fields']:
            matches=candidates.get(field['key'],[])
            if matches:
                crosswalk.append({'class':cls['class'],'class_id':cls['class_id'],'field_id':field['key'],'previous_name':field['name'],'schema_offset':field['offset'],'schema_size':field['size'],'candidate_names':sorted({r['name'] for r in matches}),'type_provenance':matches,'evidence':'Exact hash64(field spelling) equals owned schema field ID. Does not establish native use or compute a struct layout.'})
    write(out/'selected-types.json',selected_types);write(out/'key-enums.json',enums);write(out/'field-name-crosswalk.json',crosswalk)
    native=json.loads((repo/'private/hud-data/native-trick-table.json').read_text())
    byname={r['identifier']:r for r in native}
    enum=next(r for r in enums if r['name']=='Sk8::Score::EScorableID')
    pairs=[]
    for member in enum['members']:
        name=member['name'].removeprefix('eScorableID_');original=byname.get(name)
        pairs.append({'identifier':name,'enum_value':member['value'],'native_id':original['id'] if original else None,'match':original['id']==member['value'] if original else None})
    write(out/'scorable-enum-validation.json',pairs)
    symbols=collections.defaultdict(list)
    for row in full:
        if row['bucket']=='syms':symbols[row['name']].append(row['ordinal'])
    enum_checks=[]
    for enum in enums:
        if enum['bitfield']:continue
        for member in enum['members']:
            values=symbols.get(member['name'],[])
            if len(values)==1:
                enum_checks.append({'enum':enum['name'],'member':member['name'],'value':member['value'],'symbol_ordinal':values[0],'match':member['value']==(values[0]&enum['mask'])})
    write(out/'enum-symbol-validation.json',enum_checks)
    summary={'databases':summaries,'selected_types':len(selected_types),'selected_enums':len(enums),'enum_members':sum(len(r['members']) for r in enums),'field_hash_matches':len(crosswalk),'distinct_field_hashes':len({r['field_id'] for r in crosswalk}),'ambiguous_name_matches':sum(len(r['candidate_names'])>1 for r in crosswalk),'enum_symbol_checks':len(enum_checks),'enum_symbol_mismatches':sum(not r['match'] for r in enum_checks),'scorable_id_matches':sum(r['match'] is True for r in pairs),'scorable_id_mismatches':sum(r['match'] is False for r in pairs),'parser_gaps':parser_gaps,'errors':errors}
    write(out/'type-summary.json',summary);print(json.dumps(summary),flush=True)


if __name__=='__main__':main()
