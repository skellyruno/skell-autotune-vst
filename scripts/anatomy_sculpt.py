"""Original continuous craniofacial and extremity geometry for Blender."""
import math
import bpy
from mathutils import Matrix

def growth(h,end):
    t=max(0.,min(1.,h/end))
    return t*t*(3-2*t)

def sculpt_head(h,c):
    P,ell,tube,finish=(c[k] for k in ('P','ell','tube','finish'))
    skin,hi,dark,iris,white=(c[k] for k in ('skin','skin_hi','skin_dark','iris','white'))
    original_objects=set(bpy.data.objects)
    if h<.92:c['skull']()
    if h<=0:return
    # The skin approaches its final size before the bones retreat fully.
    f=growth(h,.875);g=.30+.70*f
    retreat=growth(max(0.,h-.34),.54)
    if retreat>0:
        pivot=P(140,64,0)
        shrink=Matrix.Translation(pivot) @ Matrix.Diagonal((1-.38*retreat,1-.48*retreat,1-.34*retreat,1)) @ Matrix.Translation(-pivot)
        bpy.context.view_layer.update()
        for obj in set(bpy.data.objects)-original_objects:
            obj.matrix_world=shrink @ obj.matrix_world
    rings=[(35,.05,.001,.001),(35.7,4.9,.105,.094),(37.7,9.5,.18,.16),(41,13.2,.23,.23),(46,15.1,.265,.27),(50,15.3,.273,.29),(54,14.7,.24,.29),(58,14.2,.245,.275),(62,14.0,.27,.24),(66,12.9,.255,.20),(70,12.1,.245,.16),(74,10.1,.239,.125),(76,7.6,.204,.085),(77.5,3.8,.135,.045),(78,.10,.009,.006)]
    def interp(y):
        for i in range(len(rings)-1):
            b,d=rings[i:i+2]
            if y<=d[0]:
                a,e=rings[max(0,i-1)],rings[min(len(rings)-1,i+2)]
                t=max(0.,min(1.,(y-b[0])/(d[0]-b[0])))
                # Monotone Hermite tangents avoid overshoot near the crown and chin.
                def tangent(l,r):return 2*l*r/(l+r) if l*r>0 else 0.
                span=d[0]-b[0];out=[]
                for j in (1,2,3):
                    delta=(d[j]-b[j])/span
                    m0=tangent((b[j]-a[j])/max(1e-6,b[0]-a[0]),delta)
                    m1=tangent(delta,(e[j]-d[j])/max(1e-6,e[0]-d[0]))
                    out.append((2*t**3-3*t*t+1)*b[j]+(t**3-2*t*t+t)*span*m0+(-2*t**3+3*t*t)*d[j]+(t**3-t*t)*span*m1)
                return tuple(out)
        return rings[-1][1:]
    def ga(x,y,cx,cy,sx,sy):return math.exp(-.5*((x-cx)/sx)**2-.5*((y-cy)/sy)**2)
    def relief(x,y):
        r=0.
        for s in (-1,1):
            # Supraorbital ridge, tear trough, zygomatic plane and masseter.
            r+=.081*ga(x,y,s*7.5,55.3,3.2,2.2)-.050*ga(x,y,s*7.6,51.4,4.3,1.7)-.081*ga(x,y,s*10.1,60.5,3.7,2.8)+.040*ga(x,y,s*9.6,65.2,2.9,2.3)-.025*ga(x,y,s*10.0,69.0,2.9,3.2)-.028*ga(x,y,s*2.1,64.9,1.2,1.45)
            r+=.018*ga(x,y,s*4.2,67.4,.8,2.3)-.022*ga(x,y,s*3.2,69.8,1.2,1.35)
        return r-.095*ga(x,y,0,59.1,1.65,4.5)-.163*ga(x,y,0,63.8,1.65,1.65)-.029*(ga(x,y,2.1,65,1.0,1.15)+ga(x,y,-2.1,65,1.0,1.15))-.031*ga(x,y,0,70.2,3.9,1.1)-.039*ga(x,y,0,72.3,3.4,1)+.025*ga(x,y,0,73.8,4.5,.75)+.020*ga(x,y,0,66.9,1.2,1.05)+.024*ga(x,y,0,68.8,0.62,1.55)+.014*ga(x,y,0,75.0,3.7,.95)+.025*(ga(x,y,5.2,69.7,1.3,3.0)+ga(x,y,-5.2,69.7,1.3,3.0))
    def frontal(x,y):
        width,front,_=interp(y);co=math.sqrt(max(0.,1-(x/max(.01,width))**2))
        return -.005-front*co+relief(x,y)*co*co
    n=96;rows=88;vs=[];fs=[]
    for j in range(rows):
        y=35+43*j/(rows-1);width,front,back=interp(y)
        for i in range(n):
            a=2*math.pi*i/n;co=math.cos(a);x=width*math.sin(a);d=-.005-(front if co>=0 else back)*co
            if co>0:d+=relief(x,y)*co*co
            vs.append(tuple(P(140+x*g,78+(y-78)*g,d*g)))
    for j in range(rows-1):
        for i in range(n):
            a=j*n+i;b=j*n+(i+1)%n;fs.append((a,a+n,b+n,b))
    fs.extend((tuple(range(n)),tuple(reversed(range((rows-1)*n,rows*n)))))
    me=bpy.data.meshes.new('Craniofacial anatomy');me.from_pydata(vs,[],fs);me.update()
    obj=bpy.data.objects.new('Anatomical face surface',me);bpy.context.scene.collection.objects.link(obj);finish(obj,skin,'Anatomical face surface')
    import bmesh
    bm=bmesh.new();bm.from_mesh(me);bmesh.ops.recalc_face_normals(bm,faces=bm.faces);bm.to_mesh(me);bm.free()
    # Anatomically localized pigmentation on the registered face mesh.
    # Cooler sockets, warmer cheeks, lips and nasal tip are material detail,
    # not painted symbols. Retain the base skin's roughness and SSS nodes.
    facial=skin.copy();facial.name='Craniofacial skin pigment'
    pigment=me.color_attributes.new(name='AnatomicalPigment',type='FLOAT_COLOR',domain='POINT')
    for v in me.vertices:
        x=v.co.x*50/g;y=78+(140-v.co.z*50-78)/g
        front=max(0.,min(1.,-v.co.y/g/.12))
        cheek=front*(ga(x,y,9,61,4,3.4)+ga(x,y,-9,61,4,3.4))
        socket=front*(ga(x,y,7.5,55,3.4,2.4)+ga(x,y,-7.5,55,3.4,2.4))
        nose=front*ga(x,y,0,64.7,2.1,2.3)
        lip=front*ga(x,y,0,71.5,3.6,1.25)
        mottling=.015*math.sin(x*2.1+y*.83)*math.sin(y*1.93)
        pigment.data[v.index].color=(max(.05,.30+.05*cheek+.045*nose+.055*lip-.035*socket+mottling),
            max(.025,.145-.016*cheek-.02*lip-.025*socket+mottling*.4),
            max(.02,.088+.006*cheek+.012*lip-.006*socket+mottling*.3),1)
    nodes=facial.node_tree.nodes;links=facial.node_tree.links;attr=nodes.new('ShaderNodeVertexColor');attr.layer_name=pigment.name
    bsdf=nodes.get('Principled BSDF');links.new(attr.outputs['Color'],bsdf.inputs['Base Color'])
    add_skin_microgeometry(facial)
    obj.data.materials.clear();obj.data.materials.append(facial)
    def pos(x,y,off=0):return (140+x*g,78+(y-78)*g,(frontal(x,y)+off)*g)
    # Registered soft-tissue patches use the same facial coordinates as
    # the underlying continuous face. Eyelids taper back into the brow
    # and cheek instead of appearing as separate round tubes.
    def patch(name, samples, mat):
        width=len(samples[0]);vertices=[tuple(P(*pos(x,y,depth))) for row in samples for x,y,depth in row]
        faces=[(j*width+i,(j+1)*width+i,(j+1)*width+i+1,j*width+i+1) for j in range(len(samples)-1) for i in range(width-1)]
        mesh=bpy.data.meshes.new(name);mesh.from_pydata(vertices,[],faces);mesh.update()
        bm=bmesh.new();bm.from_mesh(mesh)
        if sum(face.normal.y for face in bm.faces)>0:bmesh.ops.reverse_faces(bm,faces=list(bm.faces))
        bm.to_mesh(mesh);bm.free()
        obj=bpy.data.objects.new(name,mesh);bpy.context.scene.collection.objects.link(obj);finish(obj,mat,name)
    if h>=.5:
        for s in (-1,1):
            x=s*7.5;y=55.4;px,py,pz=pos(x,y,-.006)
            ell('Orbital aperture',px,py,3.18*g,.66*g,1.13*g,dark,pz)
            px,py,pz=pos(x,y,-.015)
            ell('Recessed sclera',px,py,2.68*g,.68*g,.83*g,white,pz)
            ell('Iris',px,py,.79*g,.64*g,.79*g,iris,pz-.013*g)
            ell('Pupil',px,py,.32*g,.36*g,.34*g,dark,pz-.022*g)
            for upper in (True,False):
                rows=[]
                for j in range(5):
                    t=j/4;row=[]
                    for i in range(33):
                        u=2*i/32-1;arc=max(0,1-u*u)**.65
                        dx=(3.15+.60*t)*u
                        yy=y+(.16*s*u)+(-1 if upper else 1)*((.82 if upper else .73)+t*(1.58 if upper else 1.20))*arc
                        depth=-(.019 if upper else .015)*(1-t)**2*arc+.001*t
                        row.append((x+dx,yy,depth))
                    rows.append(row)
                patch('Upper orbital eyelid' if upper else 'Lower orbital eyelid',rows,skin)
            # Fine crease is deliberately shallow and discontinuous at the canthi.
            tube('Upper eyelid crease',[pos(x-2.7,54.35,-.014),pos(x,53.75,-.019),pos(x+2.7,54.4,-.014)],.075*g,dark)
            tube('Muted eyebrow',[pos(x-3.8,51.7,-.009),pos(x,50.95,-.013),pos(x+3.8,52,-.009)],.11*g,dark)
            px,py,pz=pos(s*1.4,65.65,-.004);ell('Nostril',px,py,.60*g,.34*g,.30*g,dark,pz)
            ex=140+s*15*g;ey=78+(58-78)*g
            ell('Auricle',ex-s*.25*g,ey,1.95*g,1.9*g,4.15*g,skin,.036*g);ell('Concha',ex+s*.12*g,ey,1.02*g,.46*g,1.90*g,dark,-.010*g)
            tube('Helix',[(ex,ey-3.5*g,-.015*g),(ex+s*1.35*g,ey-1.7*g,-.005*g),(ex+s*1.35*g,ey+1.4*g,-.002*g),(ex,ey+3*g,-.012*g)],.32*g,skin)
        # A narrow recessed lip separation with continuous upper/lower lip
        # surfaces, tapering naturally into the corners of the mouth.
        lip=skin.copy();lip.name='Subtle vermilion';lp=lip.node_tree.nodes.get('Principled BSDF')
        for link in list(lp.inputs['Base Color'].links):lip.node_tree.links.remove(link)
        lp.inputs['Base Color'].default_value=(.31,.128,.082,1);lip.diffuse_color=(.31,.128,.082,1)
        def seam(x):return 71.45-.35*math.exp(-((abs(x)-1.25)/.85)**2)+.12*abs(x)/4.4
        for upper in (True,False):
            rows=[]
            for j in range(5):
                t=j/4;row=[]
                for i in range(33):
                    u=2*i/32-1;arc=max(0,1-u*u)**.75;x=4.4*u
                    y=seam(x)+(-1 if upper else 1)*arc*(.10+t*(.72 if upper else .95))
                    depth=-.010*arc*math.sin(math.pi*(.25+.75*t))+.002*t
                    row.append((x,y,depth))
                rows.append(row)
            patch('Upper vermilion' if upper else 'Lower vermilion',rows,lip)
        tube('Lip separation',[pos(x,seam(x),-.009*(1-abs(x)/4.4)) for x in (-4.4,-2.5,-1.25,0,1.25,2.5,4.4)],.065*g,dark)
    # Adult cranial proportions: reduce excess crown height and width as
    # soft tissue matures. The jaw pivot stays registered to the neck.
    pivot=P(140,78,0)
    # Keep the head adult-sized without exaggerating the visible neck.
    # The small vertical translation is staged with tissue growth only.
    transform=Matrix.Translation(P(140,140+1.8*f,0)) @ Matrix.Translation(pivot) @ Matrix.Diagonal((1-.13*f,1-.11*f,1-.12*f,1)) @ Matrix.Translation(-pivot)
    bpy.context.view_layer.update()
    for obj in list(bpy.data.objects):
        if obj not in original_objects:obj.matrix_world=transform @ obj.matrix_world

def sculpt_hand(s,f,c):
    ell,shaft,skin=(c[k] for k in ('ell','shaft','skin'));x=140+s*43
    ell('Thenar eminence',x-s*1.7,181,2.1*f,2.65*f,4.1*f,skin,-.055)
    for off,ln in [(-2.7,6.5),(-.95,8.4),(.9,8),(2.7,5.8)]:
        tip=x+s*(off*1.22+.25)
        shaft('Tapered finger',(x+s*off,184,-.025),(tip,184+ln,-.047),[(0,1.05*f,1.10*f),(.20,.98*f,.96*f),(.42,.83*f,.83*f),(.54,.94*f,.87*f),(.72,.72*f,.72*f),(.85,.74*f,.72*f),(1,.52*f,.55*f)],skin)
        # Distal nail is a small physical curved plate, not a dark line.
        if f>.65:ell('Fingernail',tip,183.7+ln,.45*f,.14*f,.65*f,c['nail'],-.056-.009*f)
    shaft('Opposable thumb',(x-s*2,178,-.035),(x-s*5.7,185.1,-.075),[(0,1.65*f,1.55*f),(.27,1.47*f,1.4*f),(.65,1.14*f,1.06*f),(1,.72*f,.76*f)],skin)

def sculpt_foot(s,f,c):
    ell,shaft,skin=(c[k] for k in ('ell','shaft','skin'));x=140+s*18
    ell('Calcaneal heel',x,234,3.6*f,4.5*f,3.1*f,skin,.03);ell('Instep',x+s*2.2,234.4,4.5*f,5.3*f,2.75*f,skin,-.05);ell('Forefoot',x+s*4.5,236.1,4*f,3.7*f,1.9*f,skin,-.125)
    for i in range(5):
        xx=x+s*(1.1+i*1.65);ln=3.6-i*.42
        width=(1.30 if i==0 else .98-.065*i)*f
        shaft('Graduated toe',(xx,236.2,-.13),(xx+s*.65,236.2+ln,-.19),[(0,width,width),(.45,width*.96,width*.88),(1,width*.64,width*.61)],skin)
        if f>.65:ell('Toenail',xx+s*.65,236.1+ln,width*.58,.15*f,.48*f,c['nail'],-.197-.009*f)

def sculpt_shoulder(s,f,c):
    ell,shaft,skin=(c[k] for k in ('ell','shaft','skin'))
    shaft('Sloping trapezius',(140+s*4,82,0),(140+s*23,96,.025),[(0,3.2*f,3.7*f),(.27,5.5*f,5.4*f),(.65,5.0*f,5.5*f),(1,4*f,4.1*f)],skin)
    # Continuous sternocleidomastoid volume; fused with the neck and torso.
    shaft('Sternocleidomastoid',(140+s*4.0,78,.005),(140+s*2.6,94,-.13),
          [(0,1.7*f,1.8*f),(.35,2.5*f,2.6*f),(.65,2.2*f,2.2*f),(1,1.5*f,1.3*f)],skin,n=24)
    ell('Deltoid cap',140+s*23.6,99.8,6.5*f,6.7*f,7.1*f,skin,.006)

def sculpt_torso(f,c):
    # One registered quad surface: anatomical relief is sculpted into the
    # continuous ring topology, rather than pasted-on chest/abdominal spheres.
    P,finish,ell,skin=(c[k] for k in ('P','finish','ell','skin'))
    raw=[(80,2+5.6*f,2+5.2*f),(85,3+6.5*f,3+5.5*f),(94,3+19*f,3+9*f),
         (102,4+22*f,4+12.7*f),(112,4+21*f,4+13.4*f),(124,4+18.3*f,4+11.7*f),
         (139,3+15.5*f,3+10.2*f),(151,4+16.4*f,4+10.9*f),
         (162,3+16.2*f,3+10.0*f),(173,3+10.6*f,3+8.0*f)]
    def section(y):
        for i in range(len(raw)-1):
            b,d=raw[i:i+2]
            if y<=d[0]:
                a,e=raw[max(0,i-1)],raw[min(i+2,len(raw)-1)]
                t=max(0.,min(1.,(y-b[0])/(d[0]-b[0])));t2=t*t;t3=t2*t
                return tuple(max(.4,.5*(2*b[k]+(-a[k]+d[k])*t+(2*a[k]-5*b[k]+4*d[k]-e[k])*t2+(-a[k]+3*b[k]-3*d[k]+e[k])*t3)) for k in (1,2))
        return raw[-1][1:]
    def ga(x,y,cx,cy,sx,sy):return math.exp(-.5*((x-cx)/sx)**2-.5*((y-cy)/sy)**2)
    def relief(x,y):
        # Clavicles, pectorals, sternum, rib margins, abdominal planes and iliac crest.
        ax=abs(x)
        return (-3.3*ga(ax,y,10.5,105,8.2,5.5)+1.45*ga(ax,y,0,107,1.75,8)
            +1.45*ga(ax,y,11,116,8.1,1.6)-1.0*ga(ax,y,7,122,5.5,4.5)
            -1.15*ga(ax,y,5.8,130,4.3,3.5)-.75*ga(ax,y,5.4,139,4.0,3.4)
            +.6*ga(ax,y,0,132,1.2,12)+.6*ga(ax,y,0,143,1.8,2.3)
            -1.35*ga(ax,y,14,151,3.3,4.5)+.55*ga(ax,y,9,158,3.4,2.6)
            -1.1*ga(ax,y,13,94,7,1.8)+.55*ga(ax,y,8,97,4.7,1.6)
            -.6*ga(ax,y,11,126,3.1,6.6)+.9*ga(ax,y,0,92.8,2.0,1.75)
            -1.1*ga(ax,y,15,98,6.6,1.55)+.65*ga(ax,y,10.5,138,2.3,5.4))
    n=96;rows=94;verts=[];faces=[]
    for j in range(rows):
        y=80+93*j/(rows-1);width,depth=section(y)
        for i in range(n):
            angle=2*math.pi*i/n;co=math.cos(angle);x=width*math.sin(angle)
            d=.015-depth*co/50
            if co>0:d+=relief(x/max(.35,f),y)*f*co*co/50
            verts.append(tuple(P(140+x,y,d)))
    for j in range(rows-1):
        for i in range(n):
            a=j*n+i;b=j*n+(i+1)%n;faces.append((a,a+n,b+n,b))
    faces.extend((tuple(range(n)),tuple(reversed(range((rows-1)*n,rows*n)))))
    me=bpy.data.meshes.new('Registered anatomical trunk');me.from_pydata(verts,[],faces);me.update()
    import bmesh
    bm=bmesh.new();bm.from_mesh(me);bmesh.ops.recalc_face_normals(bm,faces=bm.faces);bm.to_mesh(me);bm.free()
    obj=bpy.data.objects.new('Sculpted anatomical trunk',me);bpy.context.scene.collection.objects.link(obj);finish(obj,skin,'Sculpted anatomical trunk')
    # Overlap the registered jaw, then flare toward the clavicles.
    shaft=c['shaft']
    shaft('Continuous neck',(140,75,.034),(140,91,.010),
          [(0,5.2*f,4.8*f),(.18,5.8*f,5.2*f),(.42,5.7*f,5.2*f),
           (.72,6.7*f,5.8*f),(1,8.5*f,6.2*f)],skin,n=32)


def pigment_body(obj,skin):
    # Anatomically registered pigment after voxel fusion, so joins and
    # generated UV boundaries do not produce different skin colours.
    # Retain point-domain data for the actual 3D export as well as the bake.
    if obj is None:return
    bpy.context.view_layer.update()
    mat=skin.copy();mat.name='Continuous anatomical skin pigment'
    attr=obj.data.color_attributes.new(name='AnatomicalPigment',type='FLOAT_COLOR',domain='POINT')
    def ga(x,y,cx,cy,sx,sy):return math.exp(-.5*((x-cx)/sx)**2-.5*((y-cy)/sy)**2)
    for v in obj.data.vertices:
        p=obj.matrix_world @ v.co;x=abs(p.x*50);y=140-p.z*50
        front=max(0.,min(1.,-p.y/.12))
        knees=ga(x,y,14,197,5.2,4.0);elbows=ga(x,y,38,137,4.0,5.0)
        digits=ga(x,y,43,184,5.0,6.0);shoulder=ga(x,y,25,100,6.4,6.0)
        warm=.58*knees+.48*elbows+.44*digits+.18*shoulder
        sternum=front*ga(x,y,0,106,2.0,10.0)
        clavicle=front*ga(x,y,14,94,6.5,2.7)
        mottling=.006*math.sin(x*2.9+y*.83)*math.sin(y*1.61)
        attr.data[v.index].color=(.30+.045*warm+.020*clavicle-.014*sternum+mottling,
            .145-.017*warm+.009*clavicle-.009*sternum+mottling*.5,
            .088+.009*warm+.005*clavicle-.002*sternum+mottling*.35,1)
    nodes=mat.node_tree.nodes;links=mat.node_tree.links
    pigment=nodes.new('ShaderNodeVertexColor');pigment.layer_name=attr.name
    links.new(pigment.outputs['Color'],nodes.get('Principled BSDF').inputs['Base Color'])
    add_skin_microgeometry(mat)
    obj.data.materials.clear();obj.data.materials.append(mat)


def add_skin_microgeometry(mat):
    # Fine isotropic pores, a subtle real surface response rather than painted speckle.
    nodes=mat.node_tree.nodes;links=mat.node_tree.links
    bsdf=nodes.get('Principled BSDF');coords=nodes.new('ShaderNodeTexCoord')
    pore=nodes.new('ShaderNodeTexNoise');pore.inputs['Scale'].default_value=86
    pore.inputs['Detail'].default_value=2; pore.inputs['Roughness'].default_value=.65
    links.new(coords.outputs['Object'],pore.inputs['Vector'])
    bump=nodes.new('ShaderNodeBump');bump.inputs['Strength'].default_value=.095
    bump.inputs['Distance'].default_value=.0009
    links.new(pore.outputs['Fac'],bump.inputs['Height'])
    links.new(bump.outputs['Normal'],bsdf.inputs['Normal'])
