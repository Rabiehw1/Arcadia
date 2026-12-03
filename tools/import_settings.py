"""Export UI fields from Coppermine config_spec.yml and Holly's Windows options.
Run with the two release source roots as arguments. Requires PyYAML.
"""
import json
from pathlib import Path
import re
import sys
import yaml

def xbox(spec):
    fields = []
    def visit(path, node):
        if isinstance(node, str):
            node = {"type": node}
        if "type" not in node:
            for key, value in node.items():
                visit([*path, key], value)
            return
        kind = node["type"]
        default = node.get("default", {"string": "", "bool": False, "array": []}.get(kind, 0))
        fields.append(dict(section=".".join(path[:-1]), key=path[-1], kind=kind, default=default,
                           choices=node.get("values", [])))
    visit([], spec)
    return fields

def dreamcast(root):
    cfg = root / "core/cfg"
    data = (cfg / "option.cpp").read_text()
    # Preprocess the release's Windows x64 branches. Omit device-specific
    # optional backends; additional settings present in emu.cfg are discovered at runtime.
    data = re.sub(r'^#include[^\n]*', '', data, flags=re.M)
    import subprocess
    data = subprocess.check_output(["cpp", "-P", "-D_WIN32", "-DHOST_CPU=2", "-DCPU_ARM=1",
                                    "-DUSE_DX11", "-DUSE_OPENGL", "-x", "c++", "-"],
                                   input=data, text=True)
    fields = {}
    def add(section, key, kind, default=None, choices=None):
        fields[(section,key)] = dict(section=section,key=key,kind=kind,default=default,choices=choices or [])
    pattern = r'Option(?:<(.+?)>|(String))\s*(?:\w+)?\s*\(\s*"([^"]+)"\s*([^;{}]*?)\)(?=[,;}])'
    for m in re.finditer(pattern, data):
        typ, _, key, args = m.groups()
        typ = (typ or "string").split(",")[0]
        parts = [p.strip() for p in args.lstrip(", ").split(",")]
        section = parts[1].strip('"') if len(parts)>1 else "config"
        kind = {"bool":"bool","float":"number","int":"integer","int64_t":"integer","MapleDeviceType":"integer"}.get(typ,"string")
        literal = parts[0]
        default = None
        if literal in ("true","false"): default = literal=="true"
        elif re.fullmatch(r'-?\d+',literal): default = int(literal)
        elif literal.startswith('"') and literal.endswith('"'): default = literal[1:-1]
        elif not literal: default = {"bool":False,"integer":0,"number":0,"string":""}[kind]
        if re.fullmatch(r'[\w.-]+',section): add(section,key,kind,default)
    add("config","aica.Volume","integer",100)
    add("config","pvr.rend","enum","2",["0","3","4","5","1","2","6"])
    return list(fields.values())

out = Path(__file__).resolve().parents[1] / "assets"
for name, fields in [("xbox",xbox(yaml.safe_load((Path(sys.argv[1])/"config_spec.yml").read_text()))),
                     ("dreamcast",dreamcast(Path(sys.argv[2])))]:
    (out/(name+"-settings.json")).write_text(json.dumps(fields,indent=1)+"\n",encoding="utf-8")
    print(name,len(fields))
