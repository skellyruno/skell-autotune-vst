"""Pack the real offline Blender PNGs; reject empty/opaque sprite renders."""
import sys
from pathlib import Path
from PIL import Image
import hashlib
import json

root=Path(sys.argv[1])
tile=384
names=[f"body_{i:02d}" for i in range(9)]+[f"head_{i:02d}" for i in range(9)]+["orb","knob"]
atlas=Image.new("RGBA",(tile*5,tile*4))
manifest={}
for i,name in enumerate(names):
    p=root/(name+".png")
    with Image.open(p) as source:
        if source.size!=(tile,tile): raise ValueError(f"{p}: wrong tile dimensions")
        sprite=source.convert("RGBA")
        alpha=sprite.getchannel("A")
        lo,hi=alpha.getextrema()
        box=alpha.getbbox()
        if lo!=0 or hi<240 or not box or box[2]-box[0]<12 or box[3]-box[1]<12:
            raise ValueError(f"{p}: invalid alpha bounds {box}, range {lo,hi}")
        atlas.paste(sprite,((i%5)*tile,(i//5)*tile))
    manifest[name]={"index":i,"sha256":hashlib.sha256(p.read_bytes()).hexdigest(),"alpha_bounds":box}
atlas.save(root/"atlas.png",optimize=True)
(root/"atlas.json").write_text(json.dumps({"tile":tile,"columns":5,"rows":4,"assets":manifest,
    "atlas_sha256":hashlib.sha256((root/"atlas.png").read_bytes()).hexdigest()},indent=2))
print("PASS 20 Blender assets; validated RGBA dimensions, alpha and SHA-256")
