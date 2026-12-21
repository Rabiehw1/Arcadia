"""Synchronize the native renderer in sibling emulator checkouts."""
from pathlib import Path
import json,sys
root=Path(__file__).resolve().parent
banks=root.parents[1]/'assets/branding/renderer'
info=json.loads((banks/'banks.json').read_text())
hosts={
'Scarab/src':['Scarab'],
'Holly/core':['Holly'],
'Titan/apps/ymir-sdl3/src':['Titan'],
'Original-Xbox/ui':['Coppermine'],
'Reality/shared/arcadia-startup':['Reality'],
'Gamecube-and-Wii/Source/Core/DolphinQt':['Gekko','Broadway'],
'Wyvern/wyvern-qt':['Wyvern'],
'Kraken/kraken':['Kraken'],
'Xbox360/src/xenia/app':['Waternoose']}
def shader(key):
    pieces={'Power-On':['Title-flicker','Power-On'],'Broadway':['Ribbon','Broadway'],'Gekko':['Gekko']}
    names=pieces.get(key,['armor' if key in ('Wyvern','Kraken') else 'assembly'])
    prefix='#version 330\n#define '+key.upper().replace('-','_')+'\n'
    return prefix+'\n'.join((root/'shaders'/(n+'.glsl')).read_text() for n in ['common']+names)
def header(keys):
    s='// Generated from Arcadia/tools/opening-renderer. Modified 2026-12-21.\n'
    if 'Wyvern' in keys:s+='// SPDX-FileCopyrightText: 2026 Wyvern contributors\n// SPDX-License-Identifier: GPL-3.0+\n'
    if 'Kraken' in keys:s+='// Modified by Kraken contributors, 2026-12-21.\n'
    code=(root/'renderer.h').read_text()
    if 'Wyvern' in keys:
        code=code.split('\n',1)[1]
    s+=code+'\nnamespace arcadia_intro {\n'
    for key in ['Power-On']+keys:
        id=key.replace('-','')
        textures=info.get(key,[])
        layers='nullptr'
        if textures:
            layers=id+'Layers'
            s+='inline constexpr Layer '+layers+'[] = {\n'
            for name,w,h,ch in textures:
                s+=f'    {{"{name}",{w},{h},{ch}}},\n'
            s+='};\n'
        s+='inline constexpr Scene '+id+'{"'+key+'.bin",R"GLSL('+shader(key)+')GLSL",'+layers+','+str(len(textures))+'};\n'
    return s+'} // namespace arcadia_intro\n'
if __name__=='__main__':
    assert sorted(info)==sorted(key for names in hosts.values() for key in names)
    for name,layers in info.items():
        expected=sum(w*h*c for _,w,h,c in layers)
        assert (banks/(name+'.bin')).stat().st_size==expected,name
    for path,keys in hosts.items():
        target=root.parents[2]/path/'ArcadiaRenderer.h'
        if not target.parent.exists():continue
        if '--check' in sys.argv:assert target.read_text()==header(keys),target
        else:target.write_text(header(keys))
