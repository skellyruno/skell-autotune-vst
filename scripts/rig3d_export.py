"""Create an editable Blender armature and compact weighted 3D mesh export."""
import bpy, math, struct, json
from pathlib import Path
from mathutils import Vector

# Runtime space: x right, y down, z depth (camera looks +z).
BONES=[('torso',-1,(140,145,0),(140,88,0)),('head',0,(140,78,0),(140,46,0))]
for side,s in [('L',-1),('R',1)]:
    i=len(BONES)
    BONES += [('upper_arm.'+side,0,(140+s*26,97,0),(140+s*38,137,1.25)),
              ('forearm.'+side,i,(140+s*38,137,1.25),(140+s*43,176,-.5)),
              ('hand.'+side,i+1,(140+s*43,176,-.5),(140+s*43,190,-1.5)),
              ('thigh.'+side,0,(140+s*10,164,0),(140+s*14,197,.75)),
              ('shin.'+side,i+3,(140+s*14,197,.75),(140+s*18,231,0)),
              ('foot.'+side,i+4,(140+s*18,231,0),(140+s*23,237,-5))]

def to_world(v):return Vector(((v[0]-140)/50,v[2]/50,(140-v[1])/50))
def to_screen(v):return (140+50*v.x,140-50*v.z,50*v.y)
def ramp(a,b,v):
    t=max(0,min(1,(v-a)/(b-a)));return t*t*(3-2*t)

def weights(p,head=False):
    x,y,z=p;ax=abs(x-140);i=2 if x<140 else 8
    if head:return [(1,1.)]
    if y<91 and ax<9:
        w=(1-ramp(75,91,y))*(1-ramp(4,9,ax));return [(0,1-w),(1,w)]
    arm=ramp(19+max(0,min(9,(y-101)*.10)),33+max(0,min(6,(y-101)*.08)),ax)*ramp(87,106,y)*(1-ramp(197,217,y))
    leg=ramp(152,175,y)*ramp(0,14,ax)*(1-ramp(28,49+10*ramp(190,220,y),ax))
    if arm>=leg:
        m=ramp(126,148,y);t=ramp(166,184,y)
        return [(0,1-arm),(i,arm*(1-m)),(i+1,arm*m*(1-t)),(i+2,arm*m*t)]
    m=ramp(187,207,y);t=ramp(224,238,y)
    return [(0,1-leg),(i+3,leg*(1-m)),(i+4,leg*m*(1-t)),(i+5,leg*m*t)]

def build_and_export(out,body_objects,head_objects):
    out=Path(out);out.parent.mkdir(parents=True,exist_ok=True)
    # Extract evaluated geometry with baked world transforms. Decimate only
    # the runtime copy; the original high resolution sculpt remains in Blender.
    deps=bpy.context.evaluated_depsgraph_get(); verts=[]; faces=[]; meshes=[]; pigmented_vertices=0
    arm=bpy.data.armatures.new('SkellyTune armature');rig=bpy.data.objects.new('SkellyTune 3D rig',arm);bpy.context.scene.collection.objects.link(rig)
    bpy.ops.object.select_all(action='DESELECT');rig.select_set(True);bpy.context.view_layer.objects.active=rig;bpy.ops.object.mode_set(mode='EDIT')
    for name,parent,a,b in BONES:
        bone=arm.edit_bones.new(name);bone.head=to_world(a);bone.tail=to_world(b)
        if parent>=0:bone.parent=arm.edit_bones[BONES[parent][0]]
    bpy.ops.object.mode_set(mode='OBJECT');rig.show_in_front=True
    for obj in sorted(body_objects|head_objects,key=lambda x:x.name):
        if obj.type not in ('MESH','CURVE'):continue
        is_head=obj in head_objects;ev=obj.evaluated_get(deps)
        me=bpy.data.meshes.new_from_object(ev,preserve_all_data_layers=True,depsgraph=deps);me.transform(obj.matrix_world);me.update()
        new=bpy.data.objects.new(obj.name+' rig mesh',me);bpy.context.scene.collection.objects.link(new)
        # Cap large fused meshes and retain smaller teeth/finger pieces.
        budget=4500 if 'body sculpture' in obj.name.lower() else 2500 if 'face surface' in obj.name.lower() else 110
        if len(me.polygons)>budget:
            d=new.modifiers.new('Runtime LOD','DECIMATE');d.ratio=budget/len(me.polygons)
            bpy.context.view_layer.objects.active=new;bpy.ops.object.modifier_apply(modifier=d.name)
        me=new.data;me.calc_loop_triangles();base=len(verts)
        mat=next((m for m in me.materials if m),None);rgb=tuple(mat.diffuse_color[:3]) if mat else (.6,.6,.6)
        pigment=me.color_attributes.get('AnatomicalPigment')
        if pigment is not None and pigment.domain!='POINT':pigment=None
        # Snapshot RNA color data BEFORE creating or modifying deform groups.
        # Vertex-group writes can reallocate mesh custom-data storage and
        # invalidate the color attribute handle (observed NaN RGB in rig_08).
        colors=None if pigment is None else [tuple(c.color[:3]) for c in pigment.data]
        if colors is not None:
            if len(colors)!=len(me.vertices) or not all(math.isfinite(x) and 0<=x<=1 for c in colors for x in c):
                raise ValueError(f'{obj.name}: invalid evaluated anatomical pigment')
        groups=[new.vertex_groups.new(name=b[0]) for b in BONES]
        for v in me.vertices:
            p=to_screen(v.co);n=(v.normal.x,-v.normal.z,v.normal.y)
            ws=[(j,w) for j,w in weights(p,is_head) if w>1e-7];total=sum(w for _,w in ws)
            ids=[j for j,w in ws];ww=[w/total for j,w in ws]
            for j,w in zip(ids,ww):groups[j].add([v.index],w,'REPLACE')
            ids+=(4-len(ids))*[0];ww+=(4-len(ww))*[0.]
            color=colors[v.index] if colors is not None else rgb
            if colors is not None:pigmented_vertices+=1
            verts.append((*p,*n,*color,*ids,*ww))
        for t in me.loop_triangles:faces.append(tuple(base+i for i in t.vertices))
        mod=new.modifiers.new('Live 3D skinning','ARMATURE');mod.object=rig;new.parent=rig;meshes.append(new)
    # Original geometry is retained in a hidden collection for editing.
    for obj in body_objects|head_objects:obj.hide_render=True;obj.hide_set(True)
    with out.open('wb') as fp:
        fp.write(struct.pack('<4sIII',b'SK3D',len(BONES),len(verts),len(faces)))
        for name,parent,p,_ in BONES:fp.write(struct.pack('<i3f',parent,*p))
        for v in verts:fp.write(struct.pack('<9f4B4f',*v))
        for t in faces:fp.write(struct.pack('<3I',*t))
    # An actual poseable .blend, not simply a collection of neutral meshes.
    # Editable demonstration action: independently keyframe twelve articulated
    # limb joints, the head and torso. Saved at neutral frame, not posed mesh.
    for frame, phase in ((1,0.0),(21,1.7),(41,3.4),(61,5.1),(81,0.0)):
        for j,(name,parent,_,_) in enumerate(BONES):
            pb=rig.pose.bones[name];pb.rotation_mode='XYZ'
            amount=0.0 if frame in (1,81) else 1.0
            a=(.05,.07,.045) if j<2 else (.16,.09,.12)
            pb.rotation_euler=tuple(amount*a[k]*math.sin(phase*(.85+.16*k)+j*.53) for k in range(3))
            pb.keyframe_insert(data_path='rotation_euler',frame=frame,group=name)
    bpy.context.scene.frame_start=1;bpy.context.scene.frame_end=81;bpy.context.scene.frame_set(1)
    bpy.ops.wm.save_as_mainfile(filepath=str(out.with_suffix('.blend')),compress=True)
    print('RIG3D',out.name,len(BONES),len(verts),len(faces))
    return {'bones':len(BONES),'vertices':len(verts),'triangles':len(faces),'pigmented_vertices':pigmented_vertices}
