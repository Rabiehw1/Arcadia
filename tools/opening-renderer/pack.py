"""Build static texture banks from the extracted Arcadia asset collection."""
from pathlib import Path
import gzip, json, sys
import cv2 as cv
import numpy as np

source=Path(sys.argv[1]).resolve()/'Scene-source'
out=Path(__file__).resolve().parents[2]/'assets/branding/renderer'
sys.path.insert(0,str(source))
out.mkdir(exist_ok=True)
cv.setNumThreads(1)
banks={}
def write(name,**layers):
    info=[]
    with (out/(name+'.bin')).open('wb') as f:
        for key,a in layers.items():
            assert a.dtype==np.uint8
            info.append([key,a.shape[1],a.shape[0],a.shape[2] if a.ndim==3 else 1])
            f.write(a.tobytes())
    banks[name]=info

for name in ('Broadway','Gekko'):
    src=source/'Opening-Scenes/assets'
    layers={}
    for spec in json.loads((src/(name+'.json')).read_text()):
        raw=gzip.decompress((src/spec['file']).read_bytes())
        layers[spec['uniform']]=np.frombuffer(raw,np.uint8).reshape(spec['height'],spec['width'],spec['channels'])
    write(name,**layers)

for name,parts in {
    'Holly':['top','left','right','traces'],
    'Coppermine':['crystal','left','right','bottom'],
    'Reality':['prism','core','inlay','emblem'],
    'Scarab':['beetle','left','right'],
    'Titan':['sphere','ring','seams_s','seams_r'],
    'Waternoose':['inner','outer','green','lines']
}.items():
    d=np.load(source/'emulator-openings'/name.lower()/'layers.npz')
    def mask(k):
        if k not in d: return np.zeros_like(d['im'][:,:,0])
        a=d[k]
        return a if a.dtype==np.uint8 else np.uint8(np.clip(a*255,0,255))
    def rgb(k):
        return d[k] if name=='Waternoose' else d[k][:,:,::-1]
    flags=[mask(k) for k in parts]
    if name=='Scarab': flags.append(np.zeros_like(flags[0]))
    if name=='Reality':
        ids=np.argmax(d['pieces'],axis=0)
        flags[2]=np.uint8((ids+1)*32)*(d['pieces'].max(axis=0)>0)
    extra={'sphereMap':rgb('sphere_art')} if name=='Titan' else {}
    write(name,art=rgb('im'),plate=rgb('plate'),parts=np.dstack(flags),
          detail=np.dstack([mask(k) for k in ('title','sub' if name=='Scarab' else 'tag','lines','traces')]),**extra)

# Render only the static artwork components. No timeline frames are stored.
import light, wyvern, kraken, typeart
def layer(fn):
    light.begin(1344)
    light.cv.clear(0)
    fn()
    return light.buf.copy()
for n,mod in enumerate((wyvern,kraken)):
    def armor():
        if not n:
            for side in (1,-1):
                with mod.mirror(side): mod.wings(6.,1.,1.)
            mod.neck(6.,1.)
            mod.head(6.,1.)
            mod.chest(6.,1.)
        else:
            for side in (1,-1):
                with mod.mirror(side):
                    for j in range(4): mod.tentacle(j,6.)
            mod.mask(6.,1.)
    def field():
        if not n:
            mod.base(0x111a2a,0x04070b)
            mod.pylon_field(5.7)
        else:
            mod.base(0x171518,0x03060c)
            mod.traces(5.7)
    def scene(fn):
        return layer(fn)
    write(('Wyvern','Kraken')[n],art=scene(armor),plate=scene(field)[:,:,:3],
          caption=scene(lambda:typeart.lettering(n,2.,0))[540:714,300:1044])
(out/'banks.json').write_text(json.dumps(banks,indent=2)+'\n')
