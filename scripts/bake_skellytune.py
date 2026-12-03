"""Original procedural Blender source. Blender is an OFFLINE asset tool only.
Run: blender -b -t 4 --python-exit-code 1 --python scripts/bake_skellytune.py -- reports/blender
Coordinates match the existing 280x280 JUCE orb. No external models/textures.
"""
import bpy
import math
import os
import sys
from pathlib import Path
from mathutils import Vector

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
iris = material("Muted iris",(.04,.085,.045),.27)
white = material("Eye whites",(.26,.23,.18),.48)
metal = material("Satin nickel",(.28,.31,.30),.24,.92)
edge = material("Machined bevel",(.44,.47,.45),.17,.95)
black = material("Blackened steel",(.027,.032,.029),.31,.7)
glass = material("Smoky emerald glass",(.04,.18,.068),.12,.05,.82)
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
    cranium=ell("Cranium",140,52,18,13,16,bone,.045)
    ell("Maxilla",140,64,11.8,8,6.8,bone,-.09)
    # True concave sockets carved into the cranium, rather than black decals.
    for s in (-1,1):
        tool=ell("Socket cutter",140+s*8,55,6.3,8,6.4,cavity,-.245)
        cut(cranium,tool)
        ell("Socket interior",140+s*8,55,5.8,3.2,5.7,cavity,-.105)
        ell("Zygomatic arch",140+s*12,62,5.8,5.1,3.0,bone,-.07)
        tube("Brow ridge",[(140+s*2.5,49,-.16),(140+s*8,47.5,-.20),(140+s*13,50,-.13)],1.4)
    ell("Nasal recess",140,62,2.6,2,3.8,cavity,-.24)
    tube("Mandible",[(128,63,0),(129,73,-.04),(134,77,-.12),(146,77,-.12),(151,73,-.04),(152,63,0)],2.5,joint)
    for row,y in ((0,69.3),(1,73.0)):
        for i in range(8):
            x=132+i*2.25
            ell("Individual tooth",x,y,1.04,1.7,1.6 if row==0 else 1.3,tooth,-.23+.012*abs(i-3.5))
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
    if h < .92: skull()
    if h <= 0: return
    # Grow soft tissue from the original skull landmarks. The surface only
    # reaches the facial bones near the later stages, rather than jumping.
    f=h*h*(3-2*h)
    g=.23+.77*f
    ell("Forehead",140,49,(16.8+2*f)*g,(13+3*f)*g,14.2*g,skin,.025)
    ell("Facial mask",140,60,(11.5+5*f)*g,(10+4*f)*g,(14+2*f)*g,skin_hi,-.035)
    ell("Jaw volume",140,72,(10+3*f)*g,(8+3*f)*g,8.4*g,skin,-.035)
    for sign in (-1,1):
        ell("Cheek plane",140+sign*9,63,(4.4+2*f)*g,6.2*g,7*g,skin_hi,-.14*f)
        ell("Ear",140+sign*(15+2.7*f),57,2.7*g,3.1*g,4.8*g,skin,-.005)
    ell("Nasal bridge",140,61,2.5*g,4.0*g,5.4*g,skin_hi,-.25*f)
    ell("Nose tip",140,65,3*g,3*g,2.5*g,skin_hi,-.32*f)
    ell("Lower lip",140,73.6,4.2*g,1.8*g,1.3*g,skin,-.25*f)
    if h>=.5: fuse_skin("Continuous facial sculpture",.009)
    if h>=.375:
        e=.55+.45*f
        for sign in (-1,1):
            x=140+sign*7.6
            # Deep-set, narrow eyes; no protruding toy eyeballs.
            ell("Eye recess",x,55.8,3.6*e,1.1,1.4*e,skin_dark,-.285*f-.085)
            ell("Eye globe",x,55.9,2.55*e,1.0,0.84*e,white,-.285*f-.100)
            ell("Iris",x,55.9,.70*e,.7,.75*e,iris,-.285*f-.119)
            tube("Upper eyelid",[(x-3.1*e,55.9,-.285*f-.106),(x,54.6,-.285*f-.125),(x+3.1*e,55.9,-.285*f-.106)],.66*e,skin)
            tube("Lower eyelid",[(x-2.9*e,56.1,-.285*f-.107),(x,57.0,-.285*f-.116),(x+2.9*e,56.1,-.285*f-.107)],.40*e,skin)
            tube("Brow plane",[(x-3.6*e,51.8,-.26*f-.055),(x,50.7,-.28*f-.060),(x+3.7*e,52.1,-.26*f-.055)],.83*e,skin)
            ell("Nostril",140+sign*1.45,66.6,.68*e,1.0,.55*e,skin_dark,-.32*f-.035)
        tube("Mouth",[(135.5,72,-.24*f),(140,72.2,-.32*f),(144.5,72,-.24*f)],.38*e,skin_dark)
    # Keep neck registration while reducing the toy-like cranial proportions.
    # Scale all head geometry around the base of the jaw in one transform.
    from mathutils import Matrix
    pivot=P(140,78,0)
    k=1-.12*f
    transform=Matrix.Translation(pivot) @ Matrix.Scale(k,4) @ Matrix.Translation(-pivot)
    bpy.context.view_layer.update()
    for obj in list(bpy.data.objects):
        if obj not in permanent:
            obj.matrix_world=transform @ obj.matrix_world

def skeleton_body():
    for i in range(15):
        ell("Vertebra",140,80+i*5.0,2.5,2.5,2.2,bone,.12)
    tube("Cervical spine",[(140,78,.10),(140,87,.12),(140,93,.12)],1.6,joint)
    for s in (-1,1):
        tube("Clavicle",[(140,89,-.1),(140+s*12,91,-.10),(140+s*26,96,0)],1.6)
        ell("Scapula",140+s*15,105,4.2,1.6,8.5,joint,.26)
        for r in range(7):
            y=96+r*6.2
            reach=15+10*math.sin((r+1)*math.pi/9)
            tube("Curved three-dimensional rib",[(140,y,.12),(140+s*reach*.65,y-1,.22),
                (140+s*reach,y+3,0),(140+s*reach*.70,y+8,-.23),(140+s*3,y+9,-.25)],1.23 if r<5 else 1.0)
        ell("Iliac crest",140+s*10,151,9.0,4,6.8,bone,.02)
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
        for i in range(5):
            x=wrist[0]+(i-2)*1.55
            longbone("Finger", (x,180,-.02),(x+s*(i-2)*.5,188+(2-abs(i-2)),-.03),.70)
        hip=(140+s*10,164,0); knee=(140+s*14,197,.015); ankle=(140+s*18,231,0)
        longbone("Femur",hip,knee,2.55)
        ell("Knee joint",knee[0],197,2.7,2.7,2.8,joint,.015)
        ell("Patella",knee[0],197,2.7,2.0,3.3,bone,-.07)
        longbone("Tibia",knee,ankle,1.9)
        longbone("Fibula",(knee[0]+s*3,198,.02),(ankle[0]+s*1.4,230,.02),1.0)
        ell("Ankle joint",ankle[0],231.5,2.6,2.6,3.4,joint)
        ell("Tarsal bones",ankle[0]+s*2,234,5.8,3.6,3.0,bone,-.05)
        for i in range(4):
            longbone("Foot metatarsal",(ankle[0]+s*i,234,-.04),(ankle[0]+s*(i+4),238,-.06),.7)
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
    f=h*h*(3-2*h)
    if f<=0: return
    # Continuous rib-to-pelvis envelope with a narrower waist and a soft neck.
    shaft("Continuous torso",(140,80,.015),(140,173,.015),
        [(0,2+5*f,2+5*f),(.10,3+10*f,3+8*f),(.19,3+23*f,3+12*f),
         (.29,4+24*f,4+15*f),(.47,4+18*f,4+12*f),(.65,3+15*f,3+10*f),
         (.82,4+17*f,4+12*f),(.94,3+14*f,3+9*f),(1,3+10*f,3+7*f)],skin)
    for s in (-1,1):
        ell("Pectoral muscle",140+s*11,104,10*f,5.5*f,8*f,skin_hi,-.18)
        ell("Trapezius",140+s*11,91,11*f,7*f,5.8*f,skin)
        arm=[(21,96,0,7.8,7.0),(25,100,0,8.1,7.5),(28,109,.01,7.2,6.6),
             (32,119,.02,6.8,6.5),(36,131,.025,4.8,5.1),(38,137,.025,4.2,4.6),
             (40,146,.015,5.3,5.3),(41.5,156,.005,4.7,4.7),(43,169,-.01,3.2,3.1),
             (43,177,-.01,3.0,2.8),(43,181,-.02,4.0,2.8),(43,186,-.02,3.1,2.2)]
        swept_limb("Continuous shoulder arm and wrist",[(140+s*x,y,d,rx,ry) for x,y,d,rx,ry in arm],f)
        for i in range(5):
            x=140+s*43+(i-2)*1.45
            shaft("Finger",(x,183,-.02),(x+s*(i-2)*.48,190+(2-abs(i-2)),-.03),
                [(0,1.08*f,1.1*f),(.5,.95*f,.95*f),(1,.64*f,.68*f)],skin)
        leg=[(8,158,0,10.5,9.4),(10,166,0,10.2,9.2),(11,177,.01,9.3,8.6),
             (13,190,.015,6.0,6.2),(14,197,.015,4.7,5.1),(15,204,.01,5.4,5.5),
             (16,213,.005,6.1,5.8),(17,221,0,4.5,4.8),(18,230,0,3.1,3.4),
             (18.5,234,-.01,3.1,3.1)]
        swept_limb("Continuous hip thigh knee and calf",[(140+s*x,y,d,rx,ry) for x,y,d,rx,ry in leg],f)
        ell("Foot",140+s*21,234,8*f,5*f,4.4*f,skin)
    if h>=.375: fuse_skin("Continuous body sculpture",.010)

def body(h):
    if h<.92: skeleton_body()
    flesh_body(h)

def render(name):
    scene.render.filepath=str(OUT/(name+".png"))
    bpy.ops.render.render(write_still=True)

# All states have the same orthographic framing. Heads are separate so the
# existing voice-reactive bounce remains live; no offline animation runtime.
for i in ([0,4,8] if os.environ.get("SKELLY_ART_PREVIEW")=="1" else range(9)):
    h=i/8
    clear_geometry(); body(h)
    render("body_%02d"%i)
    clear_geometry(); head(h)
    render("head_%02d"%i)
# Editable reference scenes, not screenshot mockups.
for h,name in ((0,"skeleton"),(1,"humanized")):
    clear_geometry(); body(h); head(h)
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(name+".blend")),compress=True)
clear_geometry()
# True 3D glass with internal dark chamber, physical rim and studio reflections.
# Strip lighting avoids three bright circular lamp reflections.
key=bpy.data.objects["Broad studio key"]; key.data.shape="RECTANGLE"
key.data.size=4.8; key.data.size_y=1.35; key.data.energy=320
key.location=(-4,-4,5); look(key,(0,0,0))
fill=bpy.data.objects["Cool fill"]; fill.data.shape="RECTANGLE"
fill.data.size=.85; fill.data.size_y=4.8; fill.data.energy=65
bpy.data.objects["Lower reflection"].data.energy=14
ell("Inner emerald chamber",140,140,112,112,112,inside,segments=96,rings=64)
ell("Thick outer glass sphere",140,140,122,122,122,glass,segments=128,rings=64)
bpy.ops.mesh.primitive_torus_add(major_segments=96,minor_segments=16,
    location=P(140,140,-.02),rotation=(math.pi/2,0,0),major_radius=2.53,minor_radius=.07)
finish(bpy.context.object,black,"Blackened mounting ring")
bpy.ops.mesh.primitive_torus_add(major_segments=96,minor_segments=16,
    location=P(140,140,-.04),rotation=(math.pi/2,0,0),major_radius=2.61,minor_radius=.038)
finish(bpy.context.object,edge,"Thin nickel rim")
render("orb")
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"orb.blend"),compress=True)
clear_geometry()
# Smooth turned-metal dial, camera looking directly down the rotational axis.
# Wide uninterrupted cap with a rounded bevel, no decorative lines or logos.
key.data.energy=520; key.data.size=4.8; key.data.size_y=3.0
fill.data.energy=115; fill.data.size=2.5; fill.data.size_y=4.8
bpy.ops.mesh.primitive_cylinder_add(vertices=128,radius=2.38,depth=.32,
    location=(0,0,0),rotation=(math.pi/2,0,0))
obj=finish(bpy.context.object,metal,"Turned metal dial cap")
mod=obj.modifiers.new("Machined chamfer","BEVEL"); mod.width=.11; mod.segments=6
obj.modifiers.new("Weighted normals","WEIGHTED_NORMAL")
render("knob")
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"knob.blend"),compress=True)
print("SKELLYTUNE_BLENDER_BAKE_COMPLETE", bpy.app.version_string)
