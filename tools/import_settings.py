"""Export UI fields from Coppermine config_spec.yml and Holly's Windows options.
Run with the two release source roots as arguments. Requires PyYAML.
"""
import json
from pathlib import Path
import re
import sys
import yaml

def xbox(spec, menu):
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
    controls = {}
    for label, path, hint in re.findall(r'(?:Toggle|ChevronCombo)\(\s*"([^"]+)",\s*&g_config\.([\w.]+),\s*"([^"\\]*)"\s*\)', menu):
        controls[path] = (label, hint)
    for label, path in re.findall(r'(?:ChevronCombo|FilePicker)\(\s*"([^"]+)",\s*&?g_config\.([\w.]+)', menu):
        controls.setdefault(path, (label, ""))
    controls.update({
        "general.log_upload.token": ("GitHub token", "Fine-grained token with Contents read and write access to the log repository."),
        "general.log_upload.repo": ("GitHub repository", ""), "general.log_upload.branch": ("Log branch", ""),
        "sys.mem_limit": ("System memory", "Xbox RAM in MiB."),
        "audio.volume_limit": ("Output volume limit", ""), "display.quality.surface_scale": ("Internal resolution scale", ""),
        "display.renderer": ("Graphics renderer", ""), "input.gamepad_mappings": ("Controller mappings", ""),
        "net.nat.forward_ports": ("Port forwarding rules", ""), "sys.files.dvd_path": ("DVD image", "")
    })
    groups = {"general.updates":"Updates","general.log_upload":"Log upload","perf":"Performance",
              "general.snapshots.shortcuts":"Snapshot shortcuts","general.snapshots":"Snapshots",
              "general.launcher":"Startup","input.bindings":"Controllers","input.keyboard_controller_scancode_map":"Keyboard bindings",
              "input":"Options","display":"Renderer","display.quality":"Renderer","display.window":"Window",
              "display.ui":"Interface","audio":"Quality","net":"Adapter","sys":"System configuration","sys.files":"Files"}
    for f in fields:
        section, key = f["section"], f["key"]
        root = section.split(".")[0]
        f["page"] = "Snapshots" if section.startswith("general.snapshots") else {"general":"General","perf":"General","input":"Input","display":"Display","audio":"Audio","net":"Network","sys":"System"}[root]
        group = groups.get(section, section.split(".")[-1].replace("_"," ").capitalize())
        if section=="general":
            group = "Miscellaneous" if key in ("screenshot_dir","games_dir","skip_boot_anim") else "Advanced"
        if section.startswith("input.peripherals."): group = "Expansion slots - "+section.split(".")[-1].replace("port","Port ")
        if key=="volume_limit": group="Volume"
        f["group"] = group
        f["title"], f["hint"] = controls.get(section+"."+key,(key.replace("_"," ").capitalize(),""))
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
for name, fields in [("xbox",xbox(yaml.safe_load((Path(sys.argv[1])/"config_spec.yml").read_text()), (Path(sys.argv[1])/"ui/xui/main-menu.cc").read_text(encoding="utf-8"))),
                     ("dreamcast",dreamcast(Path(sys.argv[2])))]:
    (out/(name+"-settings.json")).write_text(json.dumps(fields,indent=1)+"\n",encoding="utf-8")
    print(name,len(fields))
