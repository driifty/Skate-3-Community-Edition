#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Resource-only adapter for owned translated world pixel programs. Output is private."""
import argparse
import hashlib
import json
import re
from pathlib import Path
from generate_character_shader import extract_body

PROGRAMS = ['defaultenvironment_defaultPS', 'baseenvironment_defaultPS',
            'decalenvironment_defaultPS', 'decalenvironment_tileable_defaultPS',
            'decalenvironment_simple_defaultPS', 'decalenvironment_simple_tileable_defaultPS',
            'alphatestdefaultenvironment_defaultPS','baseenvironmentreflective_defaultPS','baseenvironmentreflective_simple_defaultPS','sky_defaultPS','tree_defaultPS','treeanimate_defaultPS','water_defaultPS','flowingwater_defaultPS','environmentdiffuse_defaultPS',
            # skate.Park pieces (material_environmentpark decal / diffuse / alphatest effects), docs/rendering/WORLD_MATERIALS.md
            'environmentparkdecal_defaultPS','environmentparkdiffuse_defaultPS','environmentparkalphatest_defaultPS',
            # material_water/alpha and flowingalpha (effects wateralpha / flowingwateralpha): the water programs with a blended alpha out
            'wateralpha_defaultPS','flowingwateralpha_defaultPS']
# Bank words 32 + index. The last two are only bound by the park programs: the world's projected lightmap (TU3
# TheProjectedLightMapManager) and the exponential shadow atlas, which the port does not render (word 0 = the white slot).
ROLES = ['i_diffuse','i_lightmap','i_normal','i_specular','i_decal','i_detail','i_macrooverlay','i_noise','i_normal2',
         'skateparkProjectedLightmap','shadowAtlasExponential']

def program_id(name):
    value=2166136261
    for b in name.encode(): value=((value^b)*16777619)&0xffffffff
    return value

def adapt(name,meta,source):
    original=extract_body(source);body=original
    bindings={x['fetch']:x['name'] for x in meta['textures']};atlas_rewrites=[]
    substitutions={'xe_uniform_float_constants.float_constants':'c',
      'xe_uniform_fetch_constants.fetch_constants':'fetch',
      'xe_uniform_system_constants.texture_swizzled_signs':'signs',
      'xe_out_fragment_data_0':'native_out','sampler2DArray(':'sampler2D(',
      'textureGrad(samplerCube(':'s3_world_cube_grad(samplerCube(', 'textureLod(samplerCube(':'s3_world_cube_lod(samplerCube(',
      'textureGrad(':'s3_world_grad(','textureLod(':'s3_world_lod('}
    for a,b in substitutions.items(): body=body.replace(a,b)
    body=re.sub(r'xe_in_interpolator_(\d+)\b',r'inputs[\1]',body)
    # Converted world assets flip rows; runtime CSM atlases do not. Keep this
    # resource-coordinate bridge separate from all original ALU expressions.
    for tf,role in bindings.items():
        if role!='shadowAtlasBlurred': continue
        for token in dict.fromkeys(re.findall(r'\bxe_texture'+str(tf)+r'_\w+',body)):
            for op in ('grad','lod'):
                old=f's3_world_{op}(sampler2D({token},'
                new=f's3_world_atlas_{op}(sampler2D({token},'
                if old in body: body=body.replace(old,new);atlas_rewrites.append((old,new))
    recovered=re.sub(r'inputs\[(\d+)\]',r'xe_in_interpolator_\1',body)
    for a,b in reversed(atlas_rewrites):recovered=recovered.replace(b,a)
    for a,b in reversed(list(substitutions.items())):
        recovered=re.sub(r'\b'+re.escape(b)+(r'\b' if b[-1].isalnum() else ''),lambda _:a,recovered)
    if recovered!=original: raise ValueError('World equation roundtrip failed '+name)
    bindings={x['fetch']:x['name'] for x in meta['textures']};aliases=[]
    def image(role):
        if role=='shadowAtlasBlurred': return 'shadow_atlas_blurred'
        if role=='i_environment': return 'environment_maps[nonuniformEXT(materials[3u*material+2u].y)]'
        return f'textures[nonuniformEXT(s3_world_word(profile,material,{32+ROLES.index(role)}))]'
    def sampler(role):
        if name.startswith('environmentpark'):
            # INFERRED: the projected lightmap (one 512 x 512 texture over the park) takes the lightmap sampler (clamp, bilinear,
            # mip 0); the fetch constant's state is runtime data. The exponential atlas binding is inert (see dynamic below).
            if role in ('skateparkProjectedLightmap','shadowAtlasExponential'): return 'samplers[1]'
        return 'samplers[3]' if role=='i_decal' and 'tileable' not in name else 'samplers[1]' if name=='sky_defaultPS' and role=='i_specular' else 'samplers[2]' if role=='i_environment' else 'shadow_border_sampler' if role=='shadowAtlasBlurred' else 'samplers[1]' if role=='i_lightmap' else 'samplers[0]'
    for token in dict.fromkeys(re.findall(r'\bxe_texture\d+_\w+',body)):
        tf=int(re.match(r'xe_texture(\d+)_',token)[1]);aliases.append(f'#define {token} {image(bindings[tf])}')
    for token in dict.fromkeys(re.findall(r'\bxe_sampler\d+_\w+',body)):
        tf=int(re.match(r'xe_sampler(\d+)_',token)[1]);aliases.append(f'#define {token} {sampler(bindings[tf])}')
    dynamic={'CSM_Mat_Row0[0]':'s3_frame.csm_row0[0]','CSM_Mat_Row0[1]':'s3_frame.csm_row0[1]',
      'CSM_Mat_Row0[2]':'s3_frame.csm_row0[2]','CSM_Mat_Row1':'s3_frame.csm_row1','CSM_Mat_Row2':'s3_frame.csm_row2',
      'g_ViewDotLight':'s3_frame.view_light','g_CSMBlurBias':'s3_frame.blur_bias','g_vViewPos':'vec4(pc.camera_position.xyz,1)',
      'g_vLightDir':'s3_world_four(profile,material,8)','m_params':'s3_world_four(profile,material,0)',
      'g_envattributes[2]':'s3_world_four(profile,material,4)',
      'g_fAnimationTime':'s3_frame.water_time','g_fPcaMean':'s3_frame.water_pca[0]',
      **{f'm_params[{i}]':f's3_world_four(profile,material,{0 if i==0 else 44+4*i})' for i in range(4)},
      # Park programs (bank words 64..83, viewer/src/retail_world.cpp). The exponential (world) shadow rows: HOST zeros, the
      # pass is not ported; RECOVERED that the term is 1 in gameplay whatever they hold, because g_CSMExpBias.z is 0 there
      # (rendering/cascade_shadowmap has no ExpBias fields; 827FFFB0 82800994..82800AE4 falls back to Attrib's null 0.0).
      'g_skateparkProjectedTransform[0]':'s3_world_four(profile,material,64)','g_skateparkProjectedTransform[1]':'s3_world_four(profile,material,68)',
      'g_CSMExpBias':'s3_world_four(profile,material,72)','g_DynamicShadowColour':'s3_world_four(profile,material,76)',
      'g_ExponentialShadowColour':'s3_world_four(profile,material,80)',
      **{n:'vec4(0)' for n in ('CSM_Mat_Row0_Exp[0]','CSM_Mat_Row0_Exp[1]','CSM_Mat_Row1_Exp','CSM_Mat_Row2_Exp')},
      **{f'g_fPcaWeights{ch}_{i}':f's3_frame.water_pca[{1+2*j+i}]' for j,ch in enumerate('RGB') for i in range(2)}}
    count=max(x['packed'] for x in meta['float_constants'])+1
    setup=[f'vec4 s3_world_{name}(uint profile,uint material,vec4 inputs[16]) {{',f'vec4 c[{count}];vec4 native_out;',
      'uvec4 fetch[48];uvec4 signs[2];for(int i=0;i<48;++i)fetch[i]=uvec4(0);signs[0]=signs[1]=uvec4(0);']
    for c in meta['float_constants']:
        expr='uintBitsToFloat(uvec4('+','.join('0x'+w+'u' for w in c['literal_words'])+'))' if 'literal_words' in c else dynamic[c['name']]
        setup.append(f'c[{c["packed"]}]={expr};')
        if c['name']=='g_envattributes[2]':setup.append(f'c[{c["packed"]}].x=uintBitsToFloat(pc.extra.z)*uintBitsToFloat(pc.extra.y);')
    for tf,role in bindings.items():
        index,component=divmod(tf*6+2,4)
        extent='uint(size.x-1)' if name=='sky_defaultPS' and role=='i_specular' else 'uint(size.x-1)|(uint(size.y-1)<<13)'
        kind='samplerCube' if role=='i_environment' else 'sampler2D'
        setup.append(f'{{ivec2 size=textureSize({kind}({image(role)},{sampler(role)}),0);fetch[{index}][{component}]=({extent});}}')
    return '\n'.join(x for x in source.splitlines() if x.startswith('spirv_instruction(')), '\n'.join(aliases+setup)+body+'\nreturn native_out;\n}\n'+'\n'.join('#undef '+a.split()[1] for a in aliases), {'program':name,'id':program_id(name),'equation_roundtrip_exact':True,'body_sha256':hashlib.sha256(original.encode()).hexdigest()}

def main():
    p=argparse.ArgumentParser();p.add_argument('bundle',type=Path);p.add_argument('output',type=Path);a=p.parse_args()
    if a.output.parent.parts[-2:]!=('src','generated'):raise ValueError('Output must be private src/generated')
    declarations=set();code=[];proof=[]
    for name in PROGRAMS:
        d,c,r=adapt(name,json.loads((a.bundle/(name+'.bindings.json')).read_text()),(a.bundle/(name+'.glsl')).read_text())
        declarations.update(d.splitlines());code.append(c);proof.append(r)
    switch='vec4 s3_native_world(uint profile,uint material,vec4 inputs[16]){switch(s3_world_word(profile,material,24)){\n'
    switch+='\n'.join(f'case {program_id(n)}u:return s3_world_{n}(profile,material,inputs);' for n in PROGRAMS)+'\n}return vec4(1,0,1,1);}\n'
    a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text('// PRIVATE GENERATED GAME EQUATIONS. NEVER COMMIT.\n'+'\n'.join(sorted(declarations))+'\n'+'\n'.join(code)+'\n'+switch)
    a.output.with_suffix('.json').write_text(json.dumps(proof,indent=2));print('World equation roundtrips:',len(proof))
if __name__=='__main__':main()
