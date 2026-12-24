"""Orthographic views matching the drawing (1 px = 1 px) and perspectives.

Usage:   blender.exe --background fokker_e3.blend --python render_views.py
Then:    python compare_drawing.py

With "-- name1 name2" at the end only these images are rendered. That allows
several Blender runs at the same time.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'renders')
os.makedirs(OUT, exist_ok=True)
S = 330.0

# section of the drawing (x0, y0, x1, y1) and pixel of the model origin
VIEWS = {
    'side': dict(box=(420, 1290, 2900, 2170), origin=(767.5, 1615.5),
                 right=(0, 1, 0), top=(0, 0, 1)),
    'front': dict(box=(0, 0, 3310, 930), origin=(1656, 420.5),
                  right=(1, 0, 0), top=(0, 0, 1)),
    'plan': dict(box=(420, 2270, 2900, 5590), origin=(759.5, 3929.5),
                 right=(0, 1, 0), top=(-1, 0, 0)),
}

sc = bpy.context.scene
sc.render.engine = 'BLENDER_WORKBENCH'
sc.render.film_transparent = True
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGBA'
sc.view_settings.view_transform = 'Standard'
sh = sc.display.shading
sh.light, sh.color_type = 'STUDIO', 'MATERIAL'
sh.show_cavity = True
sh.show_object_outline = True
sh.object_outline_color = (0, 0, 0)
sc.display.render_aa = '16'

cam = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
sc.collection.objects.link(cam)
sc.camera = cam
cam.data.clip_end = 200


def aim_camera(pos, right, top):
    r, o = Vector(right).normalized(), Vector(top).normalized()
    m = Matrix((r, o, r.cross(o))).transposed().to_4x4()
    m.translation = pos
    cam.matrix_world = m


ONLY = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def render_image(name, b, h):
    if ONLY and name not in ONLY:
        return
    sc.render.resolution_x, sc.render.resolution_y = b, h
    sc.render.resolution_percentage = 100
    sc.render.filepath = os.path.join(OUT, name + '.png')
    bpy.ops.render.render(write_still=True)


cam.data.type = 'ORTHO'
for name, a in VIEWS.items():
    x0, y0, x1, y1 = a['box']
    r, o = Vector(a['right']), Vector(a['top'])
    mx, my = (x0 + x1) / 2 - a['origin'][0], a['origin'][1] - (y0 + y1) / 2
    aim_camera(r * mx / S + o * my / S + r.cross(o) * 30, r, o)
    cam.data.ortho_scale = max(x1 - x0, y1 - y0) / S
    render_image('ortho_' + name, x1 - x0, y1 - y0)

# flat texture without light: to compare the crosses with the drawing
sh.light, sh.color_type = 'FLAT', 'TEXTURE'
sh.show_cavity = sh.show_object_outline = False
sc.view_settings.exposure = 0
for n in ('side', 'plan'):
    a = VIEWS[n]
    x0, y0, x1, y1 = a['box']
    r, o = Vector(a['right']), Vector(a['top'])
    mx, my = (x0 + x1) / 2 - a['origin'][0], a['origin'][1] - (y0 + y1) / 2
    aim_camera(r * mx / S + o * my / S + r.cross(o) * 30, r, o)
    cam.data.ortho_scale = max(x1 - x0, y1 - y0) / S
    render_image('texture_' + n, x1 - x0, y1 - y0)

# perspectives with the real materials
cam.data.type = 'PERSP'
sc.render.engine = 'BLENDER_EEVEE'
sc.render.film_transparent = False
sc.view_settings.view_transform = 'AgX'
sc.view_settings.look = 'AgX - High Contrast'
sc.view_settings.exposure = 0.0
world = bpy.data.worlds.new('Sky')
sc.world = world
world.use_nodes = True
hg = next(n for n in world.node_tree.nodes if n.type == 'BACKGROUND')
hg.inputs['Color'].default_value = (0.50, 0.55, 0.62, 1)
hg.inputs['Strength'].default_value = 0.55
sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN'))
sun.data.energy = 4.0
sun.data.angle = math.radians(1.5)
sun.rotation_euler = (math.radians(48), 0, math.radians(62))
sc.collection.objects.link(sun)
for name, pos, target, focal in (
        ('persp_front', (6.5, -10.5, 3.2), (0.2, 1.5, -0.2), 50),
        ('persp_rear', (8.0, 13.0, 5.0), (0, 2.0, 0), 50),
        ('persp_top', (5.0, -4.0, 11.0), (0.3, 1.8, 0), 50),
        ('detail_nose', (3.0, -4.6, 1.3), (0, 0.0, -0.15), 60),
        ('detail_gun', (1.7, -1.3, 1.5), (-0.05, 0.15, 0.5), 60),
        ('detail_ribs', (3.6, 4.4, 1.6), (2.9, 1.0, 0.05), 60),
        ('detail_fuselage', (5.6, 3.0, 1.0), (0, 2.9, 0.0), 50),
        ('detail_tail', (3.4, 8.6, 1.3), (0, 5.7, 0.1), 60),
        ('detail_engine', (0.9, -3.0, 0.25), (0.0, -0.6, -0.05), 75),
        ('detail_propeller', (1.5, -2.2, 0.9), (0.40, -0.8, 0.40), 65),
        ('detail_wheel', (3.4, -1.0, -0.9), (1.0, 0.15, -1.15), 85),
        ('detail_skid', (1.9, 6.6, -0.35), (0, 5.55, -0.3), 75),
        ('detail_bottom', (5.5, -7.5, -5.5), (0.3, 1.0, -0.2), 50),
        ('cockpit_pilot', None, (0, -0.30, 0.10), 18),
        ('cockpit_front', (-0.02, 1.02, 0.42), (-0.02, 0.45, 0.20), 26),
        ('cockpit_top', (0.0, 1.05, 2.1), (0.0, 0.80, 0.0), 62),
        ('cockpit_seat', (0.55, 0.10, 1.25), (0.0, 1.10, 0.0), 45),
        ('cockpit_section', (6.0, 0.75, 0.05), (0, 0.75, 0.0), 110),
        ('cockpit_oblique', (-1.6, 2.6, 1.7), (0.0, 0.75, 0.2), 50),
        ('movement_cockpit', (-0.02, 1.02, 0.42), (-0.02, 0.45, 0.20), 26),
        ('movement_neutral', (0, 14.0, 1.0), (0, 1.5, 0), 55),
        ('movement_right', (0, 14.0, 1.0), (0, 1.5, 0), 55),
        ('movement_tail', (3.4, 8.6, 1.3), (0, 5.7, 0.1), 60)):
    # control values: Warp, Elevator, Rudder
    values = {'movement_right': (1, 1, 1), 'movement_tail': (0, 1, 1),
              'movement_cockpit': (1, 1, 1)}
    for k, w in zip(('Warp', 'Elevator', 'Rudder'),
                    values.get(name, (0, 0, 0))):
        bpy.data.objects['Fokker_E3'][k] = float(w)
    bpy.data.objects['Fokker_E3'].update_tag()
    cam.data.lens = focal
    cam.data.clip_start = 0.02
    sc.view_settings.exposure = 0.9 if 'cockpit' in name else 0.0
    # cutaway: hide the skin to compare it with the factory photo
    for o in ('Fuselage', 'Wing_left', 'Wing_right', 'Cowling', 'Fuselage_parts'):
        bpy.data.objects[o].hide_render = name == 'cockpit_section'
    pos = pos or bpy.data.objects['Pilot_eye'].matrix_world.translation
    forward = (Vector(target) - Vector(pos)).normalized()
    r = forward.cross(Vector((0, 0, 1))).normalized()
    aim_camera(Vector(pos), r, r.cross(forward))
    render_image(name, 1800, 1000)
