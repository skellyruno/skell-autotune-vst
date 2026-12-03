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
    rings=[(35,1,.02,.025),(37,8,.17,.14),(41,13.7,.24,.23),(46,15.6,.27,.27),(50,15.8,.275,.29),(54,15.0,.24,.29),(58,14.5,.245,.275),(62,14.4,.27,.24),(66,13.4,.255,.20),(70,12.4,.245,.16),(74,10.2,.229,.125),(76,7.4,.198,.085),(77.5,3.8,.135,.045),(78,.65,.04,.015)]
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
            r+=.069*ga(x,y,s*7.5,55.2,3.1,2.5)-.034*ga(x,y,s*8,51.2,4,1.6)-.061*ga(x,y,s*10,61,3.7,2.8)+.032*ga(x,y,s*10.5,68,2.8,3.1)-.024*ga(x,y,s*2,64.9,1.1,1.45)
        return r-.085*ga(x,y,0,59.1,1.65,4.3)-.145*ga(x,y,0,64,1.75,1.65)-.029*(ga(x,y,2.1,65,1.0,1.15)+ga(x,y,-2.1,65,1.0,1.15))-.031*ga(x,y,0,70.2,3.9,1.1)-.039*ga(x,y,0,72.3,3.4,1)+.025*ga(x,y,0,73.8,4.5,.75)+.020*ga(x,y,0,66.9,1.2,1.05)+.014*ga(x,y,0,69,0.55,1.25)+.014*ga(x,y,0,75.0,3.7,.95)+.025*(ga(x,y,5.2,69.7,1.3,3.0)+ga(x,y,-5.2,69.7,1.3,3.0))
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
    obj.data.materials.clear();obj.data.materials.append(facial)
    def pos(x,y,off=0):return (140+x*g,78+(y-78)*g,(frontal(x,y)+off)*g)
    if h>=.5:
        for s in (-1,1):
            x=s*7.5;y=55.4;px,py,pz=pos(x,y,-.009)
            ell('Almond eye aperture',px,py,3.10*g,.78*g,1.15*g,dark,pz)
            px,py,pz=pos(x,y,-.023)
            ell('Subtle sclera',px,py,2.42*g,.65*g,.74*g,white,pz);ell('Iris',px,py,.71*g,.64*g,.71*g,iris,pz-.014*g);ell('Pupil',px,py,.30*g,.40*g,.33*g,dark,pz-.025*g)
            tube('Upper eyelid',[pos(x-3.25,55.4,-.025),pos(x,54.25,-.04),pos(x+3.25,55.4,-.025)],.43*g,skin)
            tube('Lower eyelid',[pos(x-3.15,55.6,-.023),pos(x,56.35,-.037),pos(x+3.15,55.6,-.023)],.29*g,skin)
            tube('Muted eyebrow',[pos(x-3.8,51.6,-.015),pos(x,50.9,-.017),pos(x+3.8,52,-.015)],.19*g,dark)
            px,py,pz=pos(s*1.3,65.8,-.006);ell('Nostril',px,py,.73*g,.47*g,.35*g,dark,pz)
            ex=140+s*15*g;ey=78+(58-78)*g
            ell('Auricle',ex,ey,2.5*g,2.1*g,4.5*g,skin,.012*g);ell('Concha',ex+s*.35*g,ey,1.15*g,.70*g,2.2*g,dark,-.035*g)
            tube('Helix',[(ex,ey-3.5*g,-.015*g),(ex+s*1.8*g,ey-1.7*g,-.028*g),(ex+s*1.8*g,ey+1.4*g,-.022*g),(ex,ey+3*g,-.012*g)],.42*g,hi)
        tube('Cupid bow lip separation',[pos(-4.3,71.5,-.009),pos(-1.4,71,-.014),pos(0,71.4,-.015),pos(1.4,71,-.014),pos(4.3,71.5,-.009)],.20*g,dark)
    pivot=P(140,78,0);transform=Matrix.Translation(pivot) @ Matrix.Scale(1-.095*f,4) @ Matrix.Translation(-pivot)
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
    shaft('Sloping trapezius',(140+s*4,84,0),(140+s*23,97,.025),[(0,2.8*f,3.5*f),(.27,4.8*f,5*f),(.65,4.9*f,5.4*f),(1,4*f,4.1*f)],skin)
    ell('Deltoid cap',140+s*24,99,6.9*f,7.1*f,7.4*f,skin,.015)

def sculpt_torso(f,c):
    # One registered quad surface: anatomical relief is sculpted into the
    # continuous ring topology, rather than pasted-on chest/abdominal spheres.
    P,finish,ell,skin=(c[k] for k in ('P','finish','ell','skin'))
    raw=[(80,2+5*f,2+5*f),(85,3+5.5*f,3+5.5*f),(94,3+18*f,3+9*f),
         (102,4+23*f,4+12*f),(112,4+21*f,4+13*f),(124,4+18*f,4+11*f),
         (139,3+15*f,3+9.8*f),(151,4+15.5*f,4+10.2*f),
         (162,3+15*f,3+9*f),(173,3+9*f,3+7*f)]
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
        return (-2.6*ga(ax,y,10,106,8,5.3)+.95*ga(ax,y,0,107,2.1,8)
            +1.25*ga(ax,y,11,116,8.1,1.5)-.8*ga(ax,y,7,122,5.5,4.5)
            -1.15*ga(ax,y,5.8,130,4.3,3.5)-.75*ga(ax,y,5.4,139,4.0,3.4)
            +.6*ga(ax,y,0,132,1.2,12)+.6*ga(ax,y,0,143,1.8,2.3)
            -1.35*ga(ax,y,14,151,3.3,4.5)+.55*ga(ax,y,9,158,3.4,2.6)
            -.8*ga(ax,y,13,94,7,1.9))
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
    ell('Continuous neck',140,79,5.8*f,5.3*f,8*f,skin,.015)
