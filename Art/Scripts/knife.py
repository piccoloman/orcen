"""Generate the resistance's field knife in meters, Z pointing from grip to tip."""
from pathlib import Path
from math import tau, cos, sin
import bpy
from mathutils import Vector

ART = Path(__file__).resolve().parents[1]
for folder in ("Blender", "Exports", "Previews"):
    (ART / folder).mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 1
blade_length, grip_length = .365, .142
guard = grip_length / 2

def finish(name, tint, metal, rough):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    node = mat.node_tree.nodes.get("Principled BSDF")
    node.inputs["Base Color"].default_value = (*tint, 1.)
    node.inputs["Metallic"].default_value = metal
    node.inputs["Roughness"].default_value = rough
    return mat

materials = [finish(*args) for args in (
    ("ColdSteel", (.28,.36,.44), .78, .31),
    ("HonedEdge", (.84,.88,.94), .68, .22),
    ("WornBrass", (.64,.31,.07), .72, .35),
    ("Oxide", (.11,.025,.015), 0, .65),
    ("Bluing", (.023,.03,.045), .54, .42))]
verts, faces, indices = [], [], []

def extrude(rings, surface):
    count = len(rings[0])
    offset = len(verts)
    for ring in rings:
        verts.extend(ring)
    for i in range(len(rings)-1):
        start = offset+i*count
        for j in range(count):
            a, b = start+j, start+(j+1)%count
            faces.append((a,b,b+count,a+count))
            indices.append(surface[j%len(surface)])
    faces.extend([tuple(reversed(range(offset,offset+count))), tuple(range(len(verts)-count,len(verts)))])
    indices.extend([surface[0]]*2)

def collar(z, h, w, d, material, bevel=.001, sides=10):
    rings = []
    for u, k in ((-.5,.85), (-.5+bevel/h,1),(.5-bevel/h,1),(.5,.85)):
        rings.append([(w*k*cos(tau*(i+.5)/sides),d*k*sin(tau*(i+.5)/sides),z+u*h) for i in range(sides)])
    extrude(rings,[material])

# Asymmetric blade with a dark fuller, a bright bevel and a clipped point.
profile = [(-1,0),(-.78,-.78),(-.30,-1),(-.22,-.65),(-.08,-.65),
           (0,-1),(.75,-.69),(1,0),(.75,.69),(0,1),(-.08,.65),(-.22,.65),(-.30,1),(-.78,.78)]
extrude([[(dx+x*w,y*t,guard+z*blade_length) for x,y in profile]
         for z,dx,w,t in ((0,0,.021,.006),(.1,0,.023,.006),(.68,.001,.022,.005),(.86,-.003,.017,.004),(1,-.012,.0003,.0003))],
        [1,0,0,4,0,0,1,1,0,0,4,0,0,1])
collar(0,grip_length,.019,.014,4)
for i in range(10):
    collar((i-4.5)*.012,.0118,.020,.015,3, .0015)
for side in (-1,1):
    collar(side*(guard-.006),.012,.021,.017,2)
collar(-guard-.012,.024,.023,.019,4,.005,8)
collar(-guard-.024,.005,.019,.015,2)
collar(guard+.004,.016,.066,.020,2,.003,8)
collar(guard+.018,.012,.027,.011,4,.002,8)
collar(guard+.025,.005,.026,.010,2)

mesh = bpy.data.meshes.new("SM_Knife")
mesh.from_pydata(verts,[],faces)
mesh.update()
knife = bpy.data.objects.new("SM_Knife",mesh)
scene.collection.objects.link(knife)
for mat in materials:
    mesh.materials.append(mat)
for face, i in zip(mesh.polygons,indices):
    face.material_index = i
bpy.context.view_layer.objects.active = knife
knife.select_set(True)
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.uv.smart_project(island_margin=.003)
bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.export_scene.gltf(filepath=str(ART / "Exports"/"SM_Knife.glb"),export_format='GLB',use_selection=True)
scene.world = bpy.data.worlds.new("Studio")
scene.world.color=(.038,.045,.063)
focus = Vector((0,0,.17))
def point_at(obj, xyz):
    obj.location = xyz
    obj.rotation_euler = (focus-obj.location).to_track_quat('-Z','Y').to_euler()
for i,(loc,power,size) in enumerate([((-.36,-.46,.5),9,.6),((.32,.15,.33),13,.3),((.36,-.6,-.15),5,.25)]):
    light = bpy.data.lights.new('Area',type='AREA')
    light.energy, light.size = power, size
    obj = bpy.data.objects.new(f"Light_{i}",light)
    scene.collection.objects.link(obj)
    point_at(obj,loc)
camera = bpy.data.cameras.new("Knife")
camera.type = 'ORTHO'
camera.ortho_scale = .64
scene.camera = bpy.data.objects.new("Preview",camera)
scene.collection.objects.link(scene.camera)
point_at(scene.camera,(.45,-1.2,.43))
scene.camera.rotation_euler.rotate_axis('Z',.47)
scene.render.engine='CYCLES'
scene.cycles.samples = 12
scene.render.resolution_x,scene.render.resolution_y = 576,832
scene.render.resolution_percentage=100
scene.render.filepath = str(ART / "Previews"/"SM_Knife.png")
bpy.ops.wm.save_as_mainfile(filepath=str(ART/"Blender"/"SM_Knife.blend"))
bpy.ops.render.render(write_still=True)
