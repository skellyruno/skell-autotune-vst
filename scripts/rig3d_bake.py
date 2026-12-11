import sys,os,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from rig3d_export import build_and_export
import bpy
out=Path(sys.argv[sys.argv.index('--')+1]);out.mkdir(parents=True,exist_ok=True)
source=Path(__file__).with_name('bake_skellytune.py')
ctx={'__file__':str(source),'__name__':'skellytune_authoring'}
# Use same registered sculpt definitions, without replaying the full atlas bake.
exec(compile(source.read_text().split('# All states have the same orthographic framing.')[0],str(source),'exec'),ctx)
manifest={}
for i in (0,4,8):
    ctx['clear_geometry']();ctx['body'](i/8)
    body=set(bpy.data.objects)-ctx['permanent'];ctx['head'](i/8)
    head=set(bpy.data.objects)-ctx['permanent']-body
    manifest[str(i)]=build_and_export(out/f'rig_{i:02d}.sk3d',body,head)
(out/'rig_manifest.json').write_text(json.dumps(manifest,indent=2))
