"""Original Skell gunmetal stepped dial. Orthographic XZ face, Y depth."""
import bpy
import bmesh
import math

def sculpt_dial(scene,metal,edge,black,finish):
    # Recessed flat centre, shallow raised shoulder, fine machined bright
    # bevel, and fluted lower skirt. Geometry provides the material breaks.
    bsdf=metal.node_tree.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value=(.072,.078,.074,1)
    bsdf.inputs['Metallic'].default_value=.86
    for node in metal.node_tree.nodes:
        if node.bl_idname=='ShaderNodeTexWave':node.rings_direction='Y'
        if node.bl_idname=='ShaderNodeMapRange':
            node.inputs['To Min'].default_value=.34
            node.inputs['To Max'].default_value=.39
        if node.bl_idname=='ShaderNodeBump':node.inputs['Strength'].default_value=.045
    bevel=edge.copy();bevel.name='Dark nickel shoulder'
    bevel.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=(.19,.21,.20,1)
    bevel.node_tree.nodes.get('Principled BSDF').inputs['Roughness'].default_value=.25
    # (radius, depth, flute amplitude, material of next segment)
    profile=[(.001,-.205,0,0),(1.56,-.205,0,0),(1.67,-.211,0,0),
        (1.75,-.248,0,1),(1.84,-.264,0,1),(1.96,-.248,0,1),
        (2.04,-.191,0,2),(2.12,-.126,.010,2),(2.31,-.062,.058,2),
        (2.38,.019,.058,2),(2.38,.115,.058,2),(2.32,.167,0,2),(.001,.167,0,2)]
    n=288;verts=[];faces=[];mats=[]
    for radius,depth,flute,_ in profile:
        for i in range(n):
            a=2*math.pi*i/n
            # Rounded grooves, 48 actual scallops, not painted spokes.
            r=radius-flute*(.5+.5*math.cos(48*a))**2
            verts.append((r*math.cos(a),depth,r*math.sin(a)))
    for j in range(len(profile)-1):
        for i in range(n):
            k=j*n+i;faces.append((k,k+n,(j+1)*n+(i+1)%n,j*n+(i+1)%n))
            mats.append(profile[j][3])
    faces.extend((tuple(reversed(range(n))),tuple(range((len(profile)-1)*n,len(profile)*n))))
    mats.extend((0,2))
    mesh=bpy.data.meshes.new('Stepped fluted dial profile');mesh.from_pydata(verts,[],faces);mesh.update()
    obj=bpy.data.objects.new('Stepped gunmetal dial',mesh);scene.collection.objects.link(obj);finish(obj,metal,obj.name)
    obj.data.materials.append(bevel);obj.data.materials.append(black)
    for p,mat in zip(mesh.polygons,mats):p.material_index=mat
    bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces));bm.to_mesh(mesh);bm.free()
    return obj
