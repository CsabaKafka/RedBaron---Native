"""Views of the watch tower, optionally with the Fokker E.III as a size reference.

Usage:   blender.exe --background tower.blend --python render_views.py [-- name1 name2]
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "common")]
from paths import FOKKER_BLEND

# Name: (camera, target or axis, focal length or width in m, Fokker, width x height in pixels)
IMAGES = {
    "ortho_front": ("ortho", (0, 1, 0), 15.5, False, (900, 1200)),
    "ortho_side": ("ortho", (-1, 0, 0), 15.5, False, (900, 1200)),
    "persp_front": ((-13, -27, 2.2), (0, 0, 6.4), 28, True, (1000, 1200)),
    "persp_below": ((3.2, -6.5, 1.7), (-0.2, 0.6, 7.0), 16, False, (1000, 1200)),
    "persp_cabin": ((-9, -13, 15.5), (0, 0, 11.0), 40, False, (1600, 1000)),
    "persp_rear": ((18, 20, 5), (0, 0, 6.6), 30, False, (1000, 1200)),
}
only = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else list(IMAGES)
sc = bpy.context.scene
sc.render.engine = "BLENDER_EEVEE"
sc.eevee.taa_render_samples = 32
sc.view_settings.view_transform = "AgX"
sc.view_settings.look = "AgX - Medium High Contrast"
cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
sc.collection.objects.link(cam)
sc.camera = cam
cam.data.clip_end = 1000

world = sc.world = bpy.data.worlds.new("Sky")
world.use_nodes = True
hg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
hg.inputs["Color"].default_value = (0.42, 0.55, 0.75, 1)
hg.inputs["Strength"].default_value = 0.7
sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
sun.data.energy, sun.data.angle = 4.2, math.radians(1)
sun.rotation_euler = (math.radians(50), 0, math.radians(35))
sc.collection.objects.link(sun)
bpy.ops.mesh.primitive_plane_add(size=600)
meadow = bpy.context.object
grass = bpy.data.materials.new("Meadow")
grass.use_nodes = True
grass.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.13, 0.13, 0.05, 1)
grass.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1
meadow.data.materials.append(grass)


def fokker():
    """Loads the E.III built in model-sources/aircraft/fokker-e3; position: standing on wheels and skid."""
    with bpy.data.libraries.load(FOKKER_BLEND, link=False) as (source, target):
        target.objects = source.objects
    s = bpy.data.collections.new("Fokker")
    for o in target.objects:
        if o is not None and o.type in ("MESH", "EMPTY"):
            s.objects.link(o)
    sc.collection.children.link(s)
    bpy.context.view_layer.update()

    def lowest(test):
        return min((o.matrix_world @ v.co for o in s.objects if o.type == "MESH" and test(o.name)
                    for v in o.data.vertices), key=lambda p: p.z)
    wheel, tail_skid = lowest(lambda n: n.startswith("Wheel")), lowest(lambda n: n.startswith("Tail_skid"))
    tilt = math.atan2(tail_skid.z - wheel.z, tail_skid.y - wheel.y)
    turn = Matrix.Rotation(-tilt, 4, "X")
    everything = [turn @ o.matrix_world @ Vector(e) for o in s.objects if o.type == "MESH" for e in o.bound_box]
    center = (min(p.y for p in everything) + max(p.y for p in everything)) / 2
    sc.collection.children.unlink(s)
    return s, Matrix.Translation((0, -center, -(turn @ wheel).z)) @ turn


def place_aircraft(s, m, x, y, z, angle=0):
    o = bpy.data.objects.new("E3", None)
    o.instance_type, o.instance_collection = "COLLECTION", s
    o.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(angle), 4, "Z") @ m
    sc.collection.objects.link(o)
    return o


if __name__ == "__main__":
    plane = None
    if any(IMAGES[n][3] for n in only):
        plane = place_aircraft(*fokker(), 6.5, -8.5, 0, -35)
    for name in only:
        spot, target, extent, with_plane, (w, h) = IMAGES[name]
        sc.render.resolution_x, sc.render.resolution_y = w, h
        if plane:
            plane.hide_render = not with_plane
        sc.view_settings.exposure = 0.3
        if spot == "ortho":
            forward = Vector(target)
            r = forward.cross(Vector((0, 0, 1)))
            pos = Vector((0, 0, 6.8)) - forward * 60
            cam.data.type, cam.data.ortho_scale = "ORTHO", extent
        else:
            pos = Vector(spot)
            forward = (Vector(target) - pos).normalized()
            r = forward.cross(Vector((0, 0, 1))).normalized()
            cam.data.type, cam.data.lens = "PERSP", extent
        m = Matrix((r, r.cross(forward), -forward)).transposed().to_4x4()
        m.translation = pos
        cam.matrix_world = m
        sc.render.filepath = os.path.join(HERE, "renders", name + ".png")
        bpy.ops.render.render(write_still=True)
