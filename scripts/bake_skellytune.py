"""Original procedural Blender source. Blender is an OFFLINE asset tool only.
Run: blender -b -t 4 --python-exit-code 1 --python scripts/bake_skellytune.py -- reports/blender
Coordinates match the existing 280x280 JUCE orb. No external models/textures.
"""
import bpy
import math
import os
import sys
from pathlib import Path
from mathutils import Vector, Matrix
sys.path.insert(0, str(Path(__file__).resolve().parent))
from anatomy_sculpt import sculpt_head, sculpt_hand, sculpt_foot, sculpt_shoulder, sculpt_torso, growth

OUT = Path(sys.argv[sys.argv.index("--")+1]).resolve()
OUT.mkdir(parents=True, exist_ok=True)
TILE = 384
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
# Ubuntu's distribution Cycles lacks OpenImageDenoise. For that explicit
# authoring environment, raise the sampling budget and render without OIDN.
# The verified official Blender runtime still uses its CPU denoiser.
no_oidn = os.environ.get("SKELLY_BLENDER_NO_DENOISE") == "1"
scene.cycles.samples = 96 if no_oidn else 48
scene.cycles.use_denoising = not no_oidn
scene.cycles.use_adaptive_sampling = True
scene.cycles.adaptive_threshold = .035 if no_oidn else .025
scene.cycles.device = "CPU"
scene.render.resolution_x = scene.render.resolution_y = TILE
scene.render.resolution_percentage = 100
scene.render.film_transparent = True
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
scene.render.image_settings.color_depth = "8"
scene.view_settings.view_transform = "AgX" if bpy.app.version >= (4,0,0) else "Filmic"
world = bpy.data.worlds.new("Dark studio")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.09,0.12,0.10,1)
world.node_tree.nodes["Background"].inputs[1].default_value = .35
scene.world = world

def material(name, color, rough=.38, metallic=0, transmission=0):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color,1)
    m.use_nodes = True
    p = m.node_tree.nodes.get("Principled BSDF")
    p.inputs["Base Color"].default_value = (*color,1)
    p.inputs["Roughness"].default_value = rough
    p.inputs["Metallic"].default_value = metallic
    tr = p.inputs.get("Transmission Weight") or p.inputs.get("Transmission")
    if tr is not None:
        tr.default_value = transmission
    p.inputs["IOR"].default_value = 1.46
    return m

bone = material("Porous warm ivory",(.68,.61,.46),.40)
joint = material("Cortical bone",(.49,.44,.33),.45)
tooth = material("Enamel",(.82,.76,.61),.32)
cavity = material("Deep socket",(.012,.022,.015),.8)
skin = material("Matte organic skin",(.30,.145,.088),.60)
skin.node_tree.nodes.get("Principled BSDF").inputs.get("Subsurface Weight",skin.node_tree.nodes.get("Principled BSDF").inputs.get("Subsurface")).default_value = .065
skin_hi = material("Soft facial planes",(.34,.17,.105),.57)
skin_dark = material("Lips and recesses",(.095,.036,.023),.54)
nail = material("Keratin nail",(.36,.215,.158),.48)
iris = material("Muted iris",(.04,.085,.045),.27)
white = material("Eye whites",(.26,.23,.18),.48)
metal = material("Satin nickel",(.28,.31,.30),.24,.92)
# Fine circular toolgrain on the actual metal cap. No visible decorative rings.
def satin_toolgrain(mat):
    nodes=mat.node_tree.nodes;links=mat.node_tree.links;bsdf=nodes.get('Principled BSDF')
    coords=nodes.new('ShaderNodeTexCoord');wave=nodes.new('ShaderNodeTexWave')
    wave.wave_type='RINGS';wave.rings_direction='Z';wave.inputs['Scale'].default_value=210
    wave.inputs['Distortion'].default_value=0;links.new(coords.outputs['Generated'],wave.inputs['Vector'])
    rough=nodes.new('ShaderNodeMapRange');rough.inputs['To Min'].default_value=.265;rough.inputs['To Max'].default_value=.295
    links.new(wave.outputs['Fac'],rough.inputs['Value']);links.new(rough.outputs['Result'],bsdf.inputs['Roughness'])
    bump=nodes.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.075;bump.inputs['Distance'].default_value=.0011
    links.new(wave.outputs['Fac'],bump.inputs['Height']);links.new(bump.outputs['Normal'],bsdf.inputs['Normal'])
    anis=bsdf.inputs.get('Anisotropic IOR Level') or bsdf.inputs.get('Anisotropic')
    if anis is not None:anis.default_value=.18
satin_toolgrain(metal)
edge = material("Machined bevel",(.44,.47,.45),.17,.95)
black = material("Blackened steel",(.027,.032,.029),.31,.7)
glass = material("Smoky emerald glass",(.84,.95,.87),.12,0,1.0)
# Absorption belongs in the glass wall volume, not an opaque solid sphere.
absorb=glass.node_tree.nodes.new("ShaderNodeVolumeAbsorption")
absorb.inputs["Color"].default_value=(.22,.76,.39,1)
absorb.inputs["Density"].default_value=.48
glass.node_tree.links.new(absorb.outputs["Volume"],glass.node_tree.nodes.get("Material Output").inputs["Volume"])
inside = material("Dark emerald chamber",(.013,.055,.024),.29,.12)
# Subtle procedural roughness on bone and skin, no etched knob ornament.
for mat, scale, strength in ((bone,36,.16),(skin,42,.08),(skin_hi,42,.08)):
    nodes = mat.node_tree.nodes
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    noise.inputs["Detail"].default_value = 2
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = .018
    mat.node_tree.links.new(noise.outputs["Fac"],bump.inputs["Height"])
    mat.node_tree.links.new(bump.outputs["Normal"],nodes.get("Principled BSDF").inputs["Normal"])

# Stable object-space micro-pigment and roughness, not glossy plastic.
for mat,base in ((skin,(.30,.145,.088)),(skin_hi,(.34,.17,.105))):
    nodes=mat.node_tree.nodes;links=mat.node_tree.links;bsdf=nodes.get("Principled BSDF")
    coords=nodes.new("ShaderNodeTexCoord");pigment=nodes.new("ShaderNodeTexNoise")
    pigment.inputs["Scale"].default_value=18; pigment.inputs["Detail"].default_value=3
    links.new(coords.outputs["Generated"],pigment.inputs["Vector"])
    ramp=nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position=.14; ramp.color_ramp.elements[0].color=(*tuple(v*.84 for v in base),1)
    ramp.color_ramp.elements[1].position=.86; ramp.color_ramp.elements[1].color=(*tuple(v*1.13 for v in base),1)
    links.new(pigment.outputs["Fac"],ramp.inputs["Fac"]);links.new(ramp.outputs["Color"],bsdf.inputs["Base Color"])
    rough=nodes.new("ShaderNodeMapRange");rough.inputs["To Min"].default_value=.49;rough.inputs["To Max"].default_value=.68
    links.new(pigment.outputs["Fac"],rough.inputs["Value"]);links.new(rough.outputs["Result"],bsdf.inputs["Roughness"])
    scatter=bsdf.inputs.get("Subsurface Weight") or bsdf.inputs.get("Subsurface")
    if scatter is not None:scatter.default_value=.075
    if bsdf.inputs.get("Subsurface Radius") is not None:bsdf.inputs["Subsurface Radius"].default_value=(1,.45,.23)
    if bsdf.inputs.get("Subsurface Scale") is not None:bsdf.inputs["Subsurface Scale"].default_value=.035

def P(x,y,depth=0):
    return Vector(((x-140)/50,depth,(140-y)/50))

def look(obj, target):
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat("-Z","Y").to_euler()

bpy.ops.object.camera_add(location=(0,-11,0))
cam=bpy.context.object
look(cam,(0,0,0))
cam.data.type="ORTHO"
cam.data.ortho_scale=5.6
scene.camera=cam
def light(name, loc, power, color, size, target=(0,0,0)):
    data=bpy.data.lights.new(name,"AREA")
    data.energy=power
    data.color=color
    data.shape="DISK"
    data.size=size
    obj=bpy.data.objects.new(name,data)
    scene.collection.objects.link(obj)
    obj.location=loc
    look(obj,target)
    return obj
light("Broad studio key",(-3,-5,5),520,(1,.91,.78),4)
light("Cool fill",(3,-4,1),145,(.76,.87,1),3)
light("Emerald rim",(2,2,2),420,(.26,1,.38),3)
light("Lower reflection",(-1,-1,-4),80,(.55,.79,.66),2)
permanent=set(bpy.data.objects)

def clear_geometry():
    for obj in list(bpy.data.objects):
        if obj not in permanent:
            bpy.data.objects.remove(obj,do_unlink=True)

def finish(obj, mat, name):
    obj.name=name
    obj.data.materials.append(mat)
    if obj.type=="MESH":
        for p in obj.data.polygons:
            p.use_smooth=True
    return obj

def ell(name, x,y, rx,ry,rz, mat=bone, depth=0, segments=24, rings=16):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segments,ring_count=rings,location=P(x,y,depth))
    obj=bpy.context.object
    obj.scale=(rx/50,ry/50,rz/50)
    return finish(obj,mat,name)

def tube(name, points, radius, mat=bone):
    cu=bpy.data.curves.new(name,"CURVE")
    cu.dimensions="3D"
    cu.resolution_u=12
    cu.bevel_depth=radius/50
    cu.bevel_resolution=3
    spl=cu.splines.new("BEZIER")
    spl.bezier_points.add(len(points)-1)
    for bp,pt in zip(spl.bezier_points,points):
        bp.co=P(*pt)
        bp.handle_left_type=bp.handle_right_type="AUTO"
    obj=bpy.data.objects.new(name,cu)
    scene.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj

def shaft(name,a,b,profile,mat=bone,n=20):
    """Tapered closed elliptical cross-sections along the actual bone axis."""
    a,b=P(*a),P(*b)
    axis=(b-a).normalized()
    u=axis.cross(Vector((0,1,0))).normalized()
    if u.length < .01:
        u=axis.cross(Vector((1,0,0))).normalized()
    v=axis.cross(u).normalized()
    verts=[]
    for t,rx,ry in profile:
        p=a+(b-a)*t
        for i in range(n):
            ang=2*math.pi*i/n
            verts.append(tuple(p+u*(rx/50*math.cos(ang))+v*(ry/50*math.sin(ang))))
    faces=[tuple(reversed(range(n)))]
    for j in range(len(profile)-1):
        for i in range(n):
            k=j*n+i
            faces.append((k,j*n+(i+1)%n,(j+1)*n+(i+1)%n,k+n))
    faces.append(tuple(range((len(profile)-1)*n,len(profile)*n)))
    me=bpy.data.meshes.new(name); me.from_pydata(verts,[],faces); me.update()
    obj=bpy.data.objects.new(name,me); scene.collection.objects.link(obj)
    finish(obj,mat,name)
    mod=obj.modifiers.new("Rounded surfaces","SUBSURF"); mod.levels=1; mod.render_levels=1
    return obj

def longbone(name,a,b,r):
    return shaft(name,a,b,[(0,.72*r,.72*r),(.055,1.15*r,r),(.16,.8*r,.85*r),
        (.48,.55*r,.65*r),(.82,.76*r,.8*r),(.95,1.15*r,r),(1,.7*r,.7*r)])

def cut(obj, tool):
    bpy.context.view_layer.objects.active=obj
    mod=obj.modifiers.new("Anatomical recess","BOOLEAN")
    mod.operation="DIFFERENCE"; mod.solver="EXACT"; mod.object=tool
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(tool,do_unlink=True)

def skull():
    cranium=ell("Cranium",140,51,17,14.3,16.8,bone,.045,segments=64,rings=40)
    ell("Occipital vault",140,48,13.2,12.4,11.5,bone,.10,segments=40,rings=24)
    maxilla=ell("Maxilla",140,64,11.4,8.2,7.1,bone,-.09)
    # True concave sockets carved into the cranium, rather than black decals.
    for s in (-1,1):
        tool=ell("Socket cutter",140+s*7.7,55.5,5.9,8.6,4.9,cavity,-.245,segments=40,rings=24)
        tool.rotation_euler.y=s*.16
        cut(cranium,tool)
        interior=ell("Socket interior",140+s*7.7,55.5,5.35,2.7,4.4,cavity,-.105)
        interior.rotation_euler.y=s*.16
        tube("Zygomatic arch",[(140+s*7,62,-.155),(140+s*13,61,-.09),(140+s*15,57,.07)],1.7,bone)
        ell("Mastoid process",140+s*12.8,62.5,2.6,3.4,3.8,joint,.065)
        tube("Brow ridge",[(140+s*2.5,49,-.16),(140+s*8,47.5,-.20),(140+s*13,50,-.13)],1.4)
    # Paired tapered cavities give the nasal aperture real depth.
    for side in (-1,1):
        tool=ell("Nasal aperture cutter",140+side*1.0,63.0,1.8,4.1,3.5,cavity,-.235,segments=32,rings=20)
        tool.rotation_euler.y=side*.20
        cut(maxilla,tool)
        ell("Nasal aperture interior",140+side*.98,63.1,1.48,1.5,2.85,cavity,-.135)
    tube("Nasal bridge",[(140,57,-.19),(140,59,-.225),(140,61,-.24)],.82,bone)
    tube("Nasal septum",[(140,61,-.205),(140,64,-.192),(140,66,-.16)],.35,joint)
    tube("Mandible",[(128,63,0),(129,73,-.04),(134,77,-.12),(146,77,-.12),(151,73,-.04),(152,63,0)],2.5,joint)
    for row,y in ((0,69.3),(1,73.0)):
        for i in range(10):
            x=131.7+i*1.84
            edge=abs(i-4.5)/4.5
            ell("Individual tooth",x,y-.45*edge,.84+.08*edge,1.6,1.45 if row==0 else 1.15,tooth,-.245+.065*edge*edge)
    ell("Chin",140,77,7,4,2.4,bone,-.08)

def fuse_skin(name, voxel):
    # Weld actual overlapping soft-tissue volumes into one closed surface.
    # Apply subdivision before remeshing; preserve independently modeled eyes.
    objects=[o for o in bpy.data.objects if o.type=="MESH" and not o.get("fused_skin",False) and
        any(m in (skin,skin_hi) for m in o.data.materials)]
    if not objects: return
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    bpy.ops.object.join()
    obj=bpy.context.object
    obj.data.remesh_voxel_size=voxel
    bpy.ops.object.voxel_remesh()
    obj.name=name; obj["fused_skin"]=True
    obj.data.materials.clear(); obj.data.materials.append(skin)
    mod=obj.modifiers.new("Continuous sculpt smoothing","SMOOTH")
    mod.factor=.68; mod.iterations=8
    for poly in obj.data.polygons: poly.use_smooth=True
    return obj

def head(h):
    sculpt_head(h, globals())

def skeleton_body():
    for i in range(15):
        ell("Vertebra",140,80+i*5.0,2.5,2.5,2.2,bone,.12)
    tube("Cervical spine",[(140,78,.10),(140,87,.12),(140,93,.12)],1.6,joint)
    for s in (-1,1):
        tube("Clavicle",[(140,89,-.1),(140+s*12,91,-.10),(140+s*26,96,0)],1.6)
        ell("Scapula",140+s*15,105,4.2,1.6,8.5,joint,.26)
        for r in range(9):
            y=94+r*4.95
            reach=13+12*math.sin((r+1)*math.pi/11)
            tip=3 if r<7 else 8+(r-7)*3
            tube("Curved three-dimensional rib",[(140,y,.15),(140+s*reach*.62,y-1,.24),
                (140+s*reach,y+2.5,.025),(140+s*reach*.76,y+6,-.225),(140+s*tip,y+7,-.26)],1.04 if r<6 else .85)
        ell("Iliac crest",140+s*10,151,8.1,4.3,6.6,bone,.02)
        tube("Iliac crest rim",[(140+s*5,145,.13),(140+s*13,144,.05),(140+s*17,149,-.05)],1.1,bone)
        tube("Pelvic arch",[(140+s*15,151,.02),(140+s*11,164,0),(140+s*5,166,-.08),(140,160,-.13)],1.9)
        ell("Hip joint",140+s*10,163,3.2,3.2,3.0,joint)
        shoulder=(140+s*26,97,0); elbow=(140+s*38,137,.025); wrist=(140+s*43,176,-.01)
        ell("Shoulder ball",shoulder[0],97,2.65,2.6,2.8,joint)
        longbone("Humerus",shoulder,elbow,2.25)
        ell("Elbow joint",elbow[0],137,2.3,2.3,2.5,joint,.025)
        for offset in (-1.4,1.4):
            longbone("Radius and ulna",(elbow[0]+offset,elbow[1],elbow[2]),(wrist[0]+offset,176,-.01),1.1)
        ell("Wrist joint",wrist[0],176.5,2.35,2.0,2.9,joint,-.01)
        ell("Carpals",wrist[0],179,3.5,2.0,3.1,bone,-.02)
        for i,(off,ln) in enumerate([(-2.7,6.5),(-.95,8.4),(.9,8),(2.7,5.8)]):
            x=wrist[0]+s*off
            longbone("Metacarpal",(wrist[0]+s*off*.65,178,-.02),(x,184,-.025),.61)
            for seg in range(3):
                a=seg/3; b=(seg+1)/3
                longbone("Phalanx",(x+s*off*.18*a,184+ln*a,-.025-.022*a),(x+s*off*.18*b,184+ln*b,-.025-.022*b),.58-.08*seg)
        longbone("Thumb metacarpal",(wrist[0]-s*1.9,179,-.03),(wrist[0]-s*3.8,182,-.05),.78)
        longbone("Thumb phalanx",(wrist[0]-s*3.8,182,-.05),(wrist[0]-s*5.7,185.1,-.075),.57)
        hip=(140+s*10,164,0); knee=(140+s*14,197,.015); ankle=(140+s*18,231,0)
        longbone("Femur",hip,knee,2.55)
        ell("Knee joint",knee[0],197,2.7,2.7,2.8,joint,.015)
        ell("Patella",knee[0],197,2.7,2.0,3.3,bone,-.07)
        longbone("Tibia",knee,ankle,1.9)
        longbone("Fibula",(knee[0]+s*3,198,.02),(ankle[0]+s*1.4,230,.02),1.0)
        ell("Ankle joint",ankle[0],231.5,2.6,2.6,3.4,joint)
        ell("Tarsal bones",ankle[0]+s*2,234,5.8,3.6,3.0,bone,-.05)
        for i in range(5):
            x=ankle[0]+s*(1.1+i*1.65)
            longbone("Foot metatarsal",(ankle[0]+s*(i*.88),234,-.04),(x,236.2,-.13),.64)
            longbone("Toe phalanx",(x,236.2,-.13),(x+s*.65,239.8-i*.42,-.19),.48)
    tube("Sternum",[(140,93,-.24),(140,111,-.30),(140,130,-.25)],2.1)
    ell("Sacrum",140,153,4.8,4,8,bone,.10)

def swept_limb(name, rings, f):
    # A continuous anatomically tapered limb: one mesh from root to wrist/ankle.
    # Ring coordinates are (x,y,depth, width-radius, depth-radius) in orb space.
    n=24; verts=[]; faces=[]
    centers=[P(x,y,d) for x,y,d,_,_ in rings]
    for j,(_,_,_,rx,ry) in enumerate(rings):
        axis=(centers[min(j+1,len(rings)-1)]-centers[max(0,j-1)]).normalized()
        u=axis.cross(Vector((0,1,0))).normalized(); v=axis.cross(u).normalized()
        for i in range(n):
            ang=2*math.pi*i/n
            verts.append(tuple(centers[j]+u*(rx*f/50*math.cos(ang))+v*(ry*f/50*math.sin(ang))))
    faces.append(tuple(reversed(range(n))))
    for j in range(len(rings)-1):
        for i in range(n):
            k=j*n+i; q=j*n+(i+1)%n; faces.append((k,q,q+n,k+n))
    faces.append(tuple(range((len(rings)-1)*n,len(rings)*n)))
    me=bpy.data.meshes.new(name); me.from_pydata(verts,[],faces); me.update()
    obj=bpy.data.objects.new(name,me); scene.collection.objects.link(obj)
    finish(obj,skin,name)
    mod=obj.modifiers.new("Continuous anatomical surface","SUBSURF"); mod.levels=2; mod.render_levels=2
    return obj

def flesh_body(h):
    f=growth(h,.875)
    if f<=0: return
    # Continuous rib-to-pelvis envelope with a narrower waist and a soft neck.
    sculpt_torso(f,globals())
    for s in (-1,1):
        sculpt_shoulder(s,f,globals())
        arm=[(21,96,0,7.3,6.8),(25,100,0,7.7,7.5),(28,107,-.015,6.7,6.8),
             (30,114,-.032,6.2,6.9),(33,122,-.016,5.8,6.2),(36,131,.025,4.6,4.7),
             (38,137,.025,4.0,4.7),(39,141,.01,4.8,5.2),(40,147,-.014,5.1,5.0),
             (41.5,156,-.005,4.4,4.3),(43,165,-.015,3.4,3.2),(43,173,-.01,2.8,2.7),
             (43,177,-.01,2.9,2.6),(43,181,-.02,3.7,2.6),(43,186,-.02,3.0,2.1)]
        swept_limb("Continuous shoulder arm and wrist",[(140+s*x,y,d,rx,ry) for x,y,d,rx,ry in arm],f)
        sculpt_hand(s,f,globals())
        leg=[(8,158,0,10.1,9.6),(10,166,-.015,10.0,9.6),(11,174,-.045,9.1,9.2),
             (12,182,-.042,7.8,8.1),(13,190,-.008,5.9,6.0),(14,197,-.04,4.8,5.3),
             (14.5,201,.01,4.4,4.5),(15,205,.055,5.4,5.7),(16,211,.068,6.0,6.2),
             (17,219,.045,4.8,5.0),(18,226,.006,3.35,3.5),(18,230,0,2.9,3.25),
             (18.5,234,-.01,3.1,3.1)]
        swept_limb("Continuous hip thigh knee and calf",[(140+s*x,y,d,rx,ry) for x,y,d,rx,ry in leg],f)
        sculpt_foot(s,f,globals())
    if h>=.375: fuse_skin("Continuous body sculpture",.0075)

def body(h):
    if h<.92:
        before=set(bpy.data.objects)
        skeleton_body()
        # Late tissue growth surrounds the bone volume. Retract ribs about
        # the chest axis and extremity surfaces in place, not a final-stage pop.
        retreat=growth(max(0.,h-.50),.375)
        if retreat>0:
            bpy.context.view_layer.update()
            for obj in set(bpy.data.objects)-before:
                corners=[obj.matrix_world @ Vector(corner) for corner in obj.bound_box]
                center=sum(corners,Vector())/8
                chest=any(k in obj.name for k in ('rib','Sternum','Vertebra','Scapula','Clavicle','Cervical','Iliac','Pelvic','Sacrum'))
                if chest:center.x=0
                shrink=Matrix.Translation(center) @ Matrix.Diagonal((1-.45*retreat,1-.60*retreat,1-.13*retreat,1)) @ Matrix.Translation(-center)
                obj.matrix_world=Matrix.Translation((0,.065*retreat,0)) @ shrink @ obj.matrix_world
    flesh_body(h)

def render(name):
    scene.render.filepath=str(OUT/(name+".png"))
    bpy.ops.render.render(write_still=True)

# All states have the same orthographic framing. Heads are separate so the
# existing voice-reactive bounce remains live; no offline animation runtime.
for i in ([int(os.environ["SKELLY_ART_STAGE"])] if "SKELLY_ART_STAGE" in os.environ else ([0,4,8] if os.environ.get("SKELLY_ART_PREVIEW")=="1" else range(9))):
    h=i/8
    clear_geometry(); body(h)
    render("body_%02d"%i)
    clear_geometry(); head(h)
    render("head_%02d"%i)
if "SKELLY_ART_STAGE" in os.environ:
    sys.exit(0)
# Editable reference scenes, not screenshot mockups.
for h,name in ((0,"skeleton"),(1,"humanized")):
    clear_geometry(); body(h); head(h)
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(name+".blend")),compress=True)
clear_geometry()
# True 3D glass with internal dark chamber, physical rim and studio reflections.
# Strip lighting avoids three bright circular lamp reflections.
key=bpy.data.objects["Broad studio key"]; key.data.shape="ELLIPSE"
key.data.size=4.2; key.data.size_y=1.25; key.data.energy=210
key.location=(-4,-4,6); look(key,(0,0,0))
fill=bpy.data.objects["Cool fill"]; fill.data.shape="ELLIPSE"
fill.data.size=.40; fill.data.size_y=5.1; fill.data.energy=32
bpy.data.objects["Lower reflection"].data.energy=0
bpy.data.objects["Emerald rim"].data.energy=165
glass.node_tree.nodes.get("Principled BSDF").inputs["Roughness"].default_value=.125
ell("Inner emerald chamber",140,140,112,112,112,inside,segments=96,rings=64)
shell=ell("Hollow optical glass wall",140,140,122,122,122,glass,segments=128,rings=96)
bpy.context.view_layer.objects.active=shell
bpy.ops.object.select_all(action="DESELECT");shell.select_set(True)
bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
wall=shell.modifiers.new("Actual 4.5-unit glass wall","SOLIDIFY");wall.thickness=.09;wall.offset=-1
wall.use_even_offset=True
bpy.ops.mesh.primitive_torus_add(major_segments=96,minor_segments=16,
    location=P(140,140,-.02),rotation=(math.pi/2,0,0),major_radius=2.53,minor_radius=.07)
finish(bpy.context.object,black,"Blackened mounting ring")
bpy.ops.mesh.primitive_torus_add(major_segments=96,minor_segments=16,
    location=P(140,140,-.04),rotation=(math.pi/2,0,0),major_radius=2.61,minor_radius=.038)
finish(bpy.context.object,edge,"Thin nickel rim")
# The hollow dielectric shell has many more noisy indirect paths than the
# opaque artwork. Spend the extra offline samples only on this one tile.
# The existing Linux CI build has no OIDN; high sampling must work there.
previous_sampling=(scene.cycles.samples,scene.cycles.adaptive_threshold,
    scene.cycles.adaptive_min_samples,scene.cycles.sample_clamp_indirect,scene.cycles.blur_glossy)
scene.cycles.samples=512 if no_oidn else 128
scene.cycles.adaptive_threshold=.009
scene.cycles.adaptive_min_samples=64 if no_oidn else 32
scene.cycles.sample_clamp_indirect=3.0
scene.cycles.blur_glossy=.7
render("orb")
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"orb.blend"),compress=True)
(scene.cycles.samples,scene.cycles.adaptive_threshold,
    scene.cycles.adaptive_min_samples,scene.cycles.sample_clamp_indirect,scene.cycles.blur_glossy)=previous_sampling
clear_geometry()
# Smooth turned-metal dial, camera looking directly down the rotational axis.
# Wide uninterrupted cap with a rounded bevel, no decorative lines or logos.
key.data.shape="RECTANGLE"; key.data.energy=520; key.data.size=4.8; key.data.size_y=3.0
fill.data.shape="RECTANGLE"; fill.data.energy=115; fill.data.size=2.5; fill.data.size_y=4.8
# Restore the established hardware illumination before baking the knob.
key.location=(-4,-4,5); look(key,(0,0,0))
bpy.data.objects["Lower reflection"].data.energy=14
bpy.data.objects["Emerald rim"].data.energy=420
# Lathe the uninterrupted cap from a slightly crowned, eased profile.
# A narrow chamfer and blackened lower skirt are actual material boundaries.
profile=[(.001,-.215),(1.15,-.211),(1.95,-.195),(2.12,-.182),(2.20,-.166),
         (2.29,-.129),(2.35,-.070),(2.38,-.005),(2.38,.125),(2.33,.158),(.001,.158)]
n=192;verts=[];faces=[]
for r,d in profile:
    for i in range(n):
        a=2*math.pi*i/n;verts.append((r*math.cos(a),d,r*math.sin(a)))
for j in range(len(profile)-1):
    for i in range(n):
        k=j*n+i;faces.append((k,k+n,(j+1)*n+(i+1)%n,j*n+(i+1)%n))
faces.extend((tuple(reversed(range(n))),tuple(range((len(profile)-1)*n,len(profile)*n))))
me=bpy.data.meshes.new("Lathed dial profile");me.from_pydata(verts,[],faces);me.update()
obj=bpy.data.objects.new("Crowned machined dial cap",me);scene.collection.objects.link(obj);finish(obj,metal,obj.name)
import bmesh
bm=bmesh.new();bm.from_mesh(me);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces));bm.to_mesh(me);bm.free()
obj.data.materials.append(edge);obj.data.materials.append(black)
for p in me.polygons:
    r=math.hypot(p.center.x,p.center.z)
    p.material_index=2 if p.center.y>-.002 else (1 if r>2.2 else 0)
# Toolgrain is generated in the lathe plane (XZ), never axial stripes.
for node in metal.node_tree.nodes:
    if node.bl_idname=='ShaderNodeTexWave':node.rings_direction='Y' 
render("knob")
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"knob.blend"),compress=True)
print("SKELLYTUNE_BLENDER_BAKE_COMPLETE", bpy.app.version_string)
