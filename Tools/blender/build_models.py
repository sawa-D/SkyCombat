"""Builds the jet and the cockpit parts from numbers and exports them as FBX.

blender --background --python Tools/blender/build_models.py -- <output folder> [--preview]
Then run Tools/import_models.py in the Unreal Editor. X is forward, Y is left (Unreal mirrors it to right), Z is up.
The jet is in metres. Cockpit parts are written in centimetres and scaled on export.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

SLOT_COLORS = {
    'Body': (0.20, 0.23, 0.27), 'Glass': (0.02, 0.025, 0.03), 'Dark': (0.012, 0.013, 0.015), 'Metal': (0.16, 0.15, 0.14), 'Hot': (1.0, 0.35, 0.08),
    'Missile': (0.55, 0.56, 0.56), 'Shell': (0.035, 0.038, 0.045), 'Rubber': (0.012, 0.012, 0.014), 'Trim': (0.22, 0.23, 0.25), 'Red': (0.5, 0.02, 0.012), 'Light': (0.1, 0.9, 0.45),
}


class Model:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.slots = []

    def slot(self, name):
        if name not in self.slots:
            self.slots.append(name)
        return self.slots.index(name)

    def face(self, vertices, slot):
        try:
            made = self.bm.faces.new(vertices)
        except ValueError:
            return None
        made.material_index = self.slot(slot)
        made.smooth = True
        return made

    def loft(self, rings, slot, cap_start=True, cap_end=True):
        """Skin over rings of points; every ring has the same number of points."""
        made = [[self.bm.verts.new(p) for p in ring] for ring in rings]
        count = len(rings[0])
        for a, b in zip(made, made[1:]):
            for i in range(count):
                self.face((a[i], a[(i + 1) % count], b[(i + 1) % count], b[i]), slot)
        if cap_start:
            self.face(list(reversed(made[0])), slot)
        if cap_end:
            self.face(made[-1], slot)

    def tube(self, sections, slot, y=0.0, sides=28, rake=0.0, **caps):
        """Body along X. Section: x, half width, height above, height below, centre z, squareness (2 = oval)."""
        rings = []
        for x, width, top, bottom, z, power in sections:
            ring = []
            for i in range(sides):
                angle = 2 * math.pi * (i + 0.5) / sides
                c, s = math.cos(angle), math.sin(angle)
                dy = math.copysign(abs(c) ** (2 / power), c) * width
                dz = math.copysign(abs(s) ** (2 / power), s) * (top if s > 0 else bottom)
                ring.append(Vector((x + rake * dz, y + dy, z + dz)))
            rings.append(ring)
        self.loft(rings, slot, **caps)

    def stack(self, sections, slot, sides=28, matrix=None, **caps):
        """Body along Z. Section: z, centre x, half depth (x), half width (y), squareness."""
        rings = []
        for z, cx, depth, width, power in sections:
            ring = []
            for i in range(sides):
                angle = 2 * math.pi * (i + 0.5) / sides
                c, s = math.cos(angle), math.sin(angle)
                p = Vector((cx + math.copysign(abs(c) ** (2 / power), c) * depth, math.copysign(abs(s) ** (2 / power), s) * width, z))
                ring.append(matrix @ p if matrix else p)
            rings.append(ring)
        self.loft(rings, slot, **caps)

    def wing(self, stations, slot):
        """Wing with a real profile. Station: leading edge point, trailing edge point, thickness, direction of 'up'."""
        profile = [(0.0, 0.0), (0.02, 0.30), (0.08, 0.62), (0.22, 0.95), (0.42, 1.0), (0.66, 0.72), (0.86, 0.34), (1.0, 0.03)]
        rings = []
        for front, back, thickness, up in stations:
            front, back, up = Vector(front), Vector(back), Vector(up).normalized()
            upper = [front.lerp(back, t) + up * h * thickness * 0.5 for t, h in profile]
            lower = [front.lerp(back, t) - up * h * thickness * 0.5 for t, h in profile[1:]]
            rings.append(upper + list(reversed(lower)))
        self.loft(rings, slot)

    def box(self, center, size, slot, bevel=0.0, segments=3, matrix=None):
        part = bmesh.new()
        bmesh.ops.create_cube(part, size=1.0)
        bmesh.ops.scale(part, vec=Vector(size), verts=part.verts)
        if bevel:
            bmesh.ops.bevel(part, geom=list(part.edges), offset=bevel, segments=segments, profile=0.5, affect='EDGES')
        transform = Matrix.Translation(Vector(center)) @ (matrix or Matrix.Identity(4))
        self.join(part, slot, transform)

    def join(self, part, slot, transform):
        lookup = {v: self.bm.verts.new(transform @ v.co) for v in part.verts}
        for face in part.faces:
            self.face([lookup[v] for v in face.verts], slot)
        part.free()

    def finish(self, scale=1.0, sharp=32.0):
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        bmesh.ops.scale(self.bm, vec=Vector((scale,) * 3), verts=self.bm.verts)
        mesh = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(mesh)
        self.bm.free()
        for name in self.slots:
            material = bpy.data.materials.get(name) or bpy.data.materials.new(name)
            material.diffuse_color = (*SLOT_COLORS[name], 1.0)
            mesh.materials.append(material)
        mesh.set_sharp_from_angle(angle=math.radians(sharp))
        mesh.uv_layers.new(name='UVMap')
        item = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(item)
        return item


def missile(m, x, y, z, length=3.0, radius=0.085):
    front, back = x + length / 2, x - length / 2
    m.tube([(front, 0.005, 0.005, 0.005, z, 2), (front - 0.12, radius * 0.6, radius * 0.6, radius * 0.6, z, 2), (front - 0.35, radius, radius, radius, z, 2),
            (back, radius, radius, radius, z, 2)], 'Missile', y=y, sides=12)
    for turn in range(4):
        angle = math.pi / 4 + turn * math.pi / 2
        out = Vector((0, math.cos(angle), math.sin(angle)))
        up = Vector((0, -out.z, out.y))
        hub = Vector((0, y, z))
        for front_x, chord, span in ((back + 0.45, 0.42, 0.24), (front - 0.55, 0.28, 0.17)):
            m.wing([(hub + out * radius * 0.8 + Vector((front_x, 0, 0)), hub + out * radius * 0.8 + Vector((front_x - chord, 0, 0)), 0.02, up),
                    (hub + out * (radius + span) + Vector((front_x - chord * 0.6, 0, 0)), hub + out * (radius + span) + Vector((front_x - chord, 0, 0)), 0.012, up)], 'Missile')


def build_jet():
    m = Model('SM_Jet')
    # Forward body with a soft edge along the side, running out between the engines.
    m.tube([(8.70, .012, .012, .012, -.12, 2), (8.40, .085, .075, .075, -.12, 1.95), (7.90, .19, .165, .16, -.11, 1.9), (7.20, .32, .27, .26, -.09, 1.85), (6.40, .45, .38, .36, -.06, 1.8),
            (5.50, .57, .48, .45, -.03, 1.8), (4.50, .68, .56, .52, 0, 1.85), (3.40, .80, .61, .56, 0, 1.95), (2.20, .95, .62, .56, 0, 2.1), (.80, 1.12, .61, .54, 0, 2.3),
            (-1.0, 1.25, .58, .48, 0, 2.5), (-3.0, 1.25, .52, .42, 0, 2.5), (-5.0, 1.02, .42, .34, 0, 2.4), (-6.6, .62, .28, .22, 0, 2.2), (-7.9, .28, .12, .10, 0, 2), (-8.5, .10, .05, .05, 0, 2)], 'Body', sides=36)
    # Pitot tube.
    m.tube([(9.35, .006, .006, .006, -.12, 2), (8.62, .018, .018, .018, -.12, 2)], 'Metal', sides=8)
    # Canopy with its two frames, and the spine behind it.
    canopy = [(5.75, .03, .03, .1, .40, 2), (5.45, .20, .20, .2, .40, 2.05), (5.00, .33, .39, .2, .42, 2.1), (4.40, .42, .57, .2, .44, 2.1), (3.70, .45, .66, .2, .45, 2.1),
              (3.00, .44, .64, .2, .45, 2.1), (2.30, .39, .53, .2, .46, 2.1), (1.70, .31, .38, .2, .47, 2.1), (1.30, .20, .24, .2, .48, 2)]
    m.tube(canopy, 'Glass', sides=32)
    for x, width, height, z in ((4.72, .385, .50, .432), (1.98, .355, .46, .465)):
        m.tube([(x + .055, width + .008, height + .008, .2, z, 2.1), (x + .05, width + .024, height + .024, .2, z, 2.1), (x - .05, width + .034, height + .034, .2, z, 2.1), (x - .055, width + .014, height + .014, .2, z, 2.1)], 'Body', sides=32)
    m.tube([(2.05, .34, .36, .2, .47, 2.2), (1.2, .40, .40, .2, .45, 2.3), (-.5, .42, .32, .2, .42, 2.4), (-2.8, .36, .20, .2, .38, 2.4), (-4.6, .20, .08, .2, .30, 2.2)], 'Body')
    m.wing([((.9, 0, .80), (.45, 0, .80), .03, (0, 1, 0)), ((.62, 0, 1.08), (.42, 0, 1.08), .02, (0, 1, 0))], 'Body')
    for side in (-1, 1):
        y = side * 1.08
        # Raked square intake that turns into a round engine. The inside is dark.
        m.tube([(1.75, .33, .36, .36, -.17, 5), (2.62, .41, .47, .47, -.17, 6), (3.02, .45, .52, .52, -.17, 6), (3.00, .475, .545, .545, -.17, 6), (2.5, .50, .56, .56, -.17, 5), (1.0, .54, .57, .57, -.16, 4),
                (-1.0, .58, .56, .56, -.13, 3.2), (-3.4, .60, .56, .56, -.10, 2.6), (-5.6, .60, .57, .57, -.08, 2.2), (-7.0, .55, .55, .55, -.08, 2.05)], 'Body', y=y * .93, sides=32, rake=.34, cap_start=False, cap_end=False)
        m.tube([(1.75, .33, .36, .36, -.17, 5), (2.60, .405, .465, .465, -.17, 6)], 'Dark', y=y * .93, sides=32, rake=.34, cap_end=False)
        # Nozzle: overlapping petals, with a glowing disc deep inside.
        petals = []
        for x, radius, notch in ((-6.92, .555, 0), (-7.12, .57, 0), (-7.60, .52, .012), (-8.10, .425, .02), (-8.08, .395, .02), (-7.55, .43, 0)):
            petals.append([Vector((x, y * .93 + math.cos(a) * r, -.08 + math.sin(a) * r)) for i in range(48) for a, r in [(2 * math.pi * i / 48, radius - (notch if i % 3 == 0 else 0))]])
        m.loft(petals, 'Metal', cap_start=False, cap_end=False)
        m.tube([(-7.55, .43, .43, .43, -.08, 2), (-7.54, .02, .02, .02, -.08, 2)], 'Hot', y=y * .93, sides=24)
        # Strake, wing, tail and fin.
        m.wing([((5.45, side * .50, .06), (-.6, side * .50, .06), .13, (0, 0, 1)), ((3.7, side * .93, .05), (-.6, side * .93, .05), .11, (0, 0, 1)), ((2.0, side * 1.62, .03), (-.6, side * 1.62, .03), .10, (0, 0, 1))], 'Body')
        m.wing([((2.15, side * 1.35, .02), (-4.35, side * 1.35, .02), .30, (0, 0, 1)), ((-2.05, side * 5.55, -.08), (-3.95, side * 5.55, -.08), .10, (0, 0, 1)), ((-2.30, side * 5.80, -.085), (-3.95, side * 5.80, -.085), .05, (0, 0, 1))], 'Body')
        m.wing([((-5.55, side * 1.45, -.10), (-8.05, side * 1.45, -.10), .14, (0, 0, 1)), ((-7.35, side * 3.45, -.18), (-8.85, side * 3.45, -.18), .06, (0, 0, 1)), ((-7.60, side * 3.62, -.19), (-8.85, side * 3.62, -.19), .03, (0, 0, 1))], 'Body')
        lean = Vector((0, side * .36, .93))
        up = Vector((0, .93, -side * .36))
        foot = Vector((0, side * 1.42, .22))
        m.wing([(foot + Vector((-3.55, 0, 0)), foot + Vector((-7.05, 0, 0)), .17, up), (foot + lean * 2.75 + Vector((-6.05, 0, 0)), foot + lean * 2.75 + Vector((-7.75, 0, 0)), .07, up),
                (foot + lean * 2.92 + Vector((-6.35, 0, 0)), foot + lean * 2.92 + Vector((-7.75, 0, 0)), .03, up)], 'Body')
        m.wing([((-5.0, side * 1.25, -.52), (-6.6, side * 1.25, -.52), .06, (0, 1, side * .4)), ((-5.7, side * 1.50, -1.02), (-6.6, side * 1.50, -1.02), .03, (0, 1, side * .4))], 'Body')
        # Weapons: wingtip rail, and one pylon under the wing.
        m.box((-2.9, side * 5.86, -.09), (2.0, .09, .10), 'Body', bevel=.03, segments=2)
        missile(m, -2.65, side * 5.98, -.10)
        m.wing([((-.55, side * 3.25, -.05), (-2.65, side * 3.25, -.05), .10, (0, 1, 0)), ((-.85, side * 3.25, -.42), (-2.45, side * 3.25, -.42), .08, (0, 1, 0))], 'Body')
        missile(m, -1.45, side * 3.25, -.53, length=3.5, radius=.10)
        # Gun port, or its opposite number.
        m.box((3.3, side * .80, .27), (.9, .05, .07), 'Dark', bevel=.02, segments=2)
    return m.finish()


def build_stick():
    """Grip on a shaft with a rubber boot. The origin is the foot, where it pivots."""
    m = Model('SM_Stick')
    boot = [(-.4, 0, 3.3, 3.3, 2.6)]
    for i in range(5):
        r = 3.0 - i * .42
        boot += [(.1 + i * .52, 0, r, r, 2.4), (.38 + i * .52, 0, r - .42, r - .42, 2.4)]
    m.stack(boot, 'Rubber', sides=32)
    m.stack([(2.0, 0, .78, .78, 2), (4.5, 0, .78, .78, 2)], 'Trim', sides=24)
    m.stack([(4.1, 0, 1.35, 1.35, 2), (4.25, 0, 1.55, 1.55, 2), (4.65, 0, 1.55, 1.55, 2), (4.8, 0, 1.4, 1.4, 2)], 'Trim', sides=32)
    # Palm swell, waist, and a head that leans over the top.
    m.stack([(4.75, .05, 1.70, 1.45, 2.4), (4.95, .05, 2.05, 1.75, 2.5), (5.35, .05, 2.10, 1.80, 2.5), (6.2, .0, 1.75, 1.55, 2.3), (7.2, -.10, 1.85, 1.68, 2.2), (8.2, -.10, 1.90, 1.72, 2.2),
             (9.2, .05, 1.72, 1.58, 2.3), (10.0, .25, 1.80, 1.68, 2.5), (10.7, .42, 2.10, 1.98, 2.7), (11.4, .55, 2.25, 2.12, 2.8), (12.1, .62, 2.15, 2.04, 2.7), (12.55, .66, 1.80, 1.72, 2.5), (12.80, .68, 1.20, 1.15, 2.3)], 'Shell', sides=40)
    # Rubber panels on the grip.
    for side in (-1, 1):
        m.box((-.1, side * 1.52, 7.6), (2.2, .5, 2.6), 'Rubber', bevel=.22)
    for i in range(4):
        m.box((-1.86, 0, 6.6 + i * .52), (.22, 1.9, .26), 'Rubber', bevel=.09, segments=2)
    # Face toward the pilot: hat switch, thumb button, side button. Trigger in front.
    tilt = Matrix.Rotation(math.radians(-52), 4, 'Y')
    face = Matrix.Translation(Vector((-1.05, 0, 11.75)))
    hat = face @ tilt @ Matrix.Translation(Vector((0, .55, 0)))
    m.stack([(-.3, 0, .62, .62, 2), (.16, 0, .62, .62, 2), (.24, 0, .52, .52, 2)], 'Trim', sides=24, matrix=hat)
    m.stack([(.2, 0, .24, .24, 2), (.5, 0, .22, .22, 2), (.55, 0, .42, .42, 2), (.74, 0, .44, .44, 2), (.82, 0, .30, .30, 2)], 'Rubber', sides=20, matrix=hat)
    red = face @ tilt @ Matrix.Translation(Vector((.1, -.72, 0)))
    m.stack([(-.3, 0, .50, .50, 2), (.12, 0, .50, .50, 2), (.18, 0, .42, .42, 2)], 'Trim', sides=24, matrix=red)
    m.stack([(.1, 0, .34, .34, 2), (.36, 0, .34, .34, 2), (.44, 0, .24, .24, 2)], 'Red', sides=20, matrix=red)
    m.box((1.85, 0, 9.5), (.9, .8, 1.5), 'Trim', bevel=.2, matrix=Matrix.Rotation(math.radians(14), 4, 'Y'))
    return m.finish(scale=.01, sharp=38)


def build_stick_base():
    """Arm beside the seat that carries a stick. The origin is where the stick is mounted."""
    m = Model('SM_StickBase')
    m.box((-22, 0, -2.4), (58, 9.6, 3.6), 'Shell', bevel=.9, segments=4)
    m.box((.2, 0, -.55), (9.2, 8.0, .7), 'Trim', bevel=.3)
    m.box((-15, 0, -.45), (17, 6.6, .6), 'Rubber', bevel=.28)
    m.box((-36, 0, -.2), (22, 7.6, 1.4), 'Rubber', bevel=.65, segments=4)
    for side in (-1, 1):
        m.box((-22, side * 4.86, -2.1), (46, .16, .22), 'Light', bevel=.05, segments=2)
    for i in range(3):
        m.box((-9.4 - i * 1.5, 0, -.1), (.7, 1.1, .5), ('Red', 'Trim', 'Trim')[i], bevel=.14, segments=2)
    return m.finish(scale=.01, sharp=38)


def build_console():
    """Small box below the view with a sloping face. The origin is its middle."""
    m = Model('SM_Console')
    # Side outline (x, z), swept across.
    outline = [(9.5, -2.6), (10, -2.0), (10, 1.35), (9.7, 1.8), (9.2, 2.0), (2.5, 2.0), (1.8, 1.85), (-9.4, -1.2), (-10, -1.7), (-10, -2.2), (-9.5, -2.6)]
    rings = []
    for y, inset in ((-12, .7), (-11.75, .28), (-11.2, 0), (11.2, 0), (11.75, .28), (12, .7)):
        ring = []
        for x, z in outline:
            ring.append(Vector((x - math.copysign(inset, x), y, z - math.copysign(min(inset, abs(z)), z))))
        rings.append(ring)
    m.loft(rings, 'Shell')
    slope = Matrix.Rotation(math.radians(-15.2), 4, 'Y')
    middle = Vector((-3.9, 0, .28))
    m.box(middle, (9.6, 20.4, .3), 'Rubber', bevel=.12, matrix=slope)
    def on_face(forward, across, height=.2):
        return middle + slope @ Vector((forward, across, height))
    m.box(on_face(1.1, 0), (5.2, 8.6, .22), 'Trim', bevel=.1, matrix=slope)
    m.box(on_face(1.1, 0, .30), (4.6, 8.0, .1), 'Dark', bevel=.04, matrix=slope)
    for i in range(5):
        m.box(on_face(-2.9, -3.2 + i * 1.6), (.7, 1.1, .34), 'Trim', bevel=.12, matrix=slope)
        m.box(on_face(-2.25, -3.2 + i * 1.6, .16), (.16, .8, .16), 'Light', bevel=.04, segments=1, matrix=slope)
    for side in (-1, 1):
        for i in range(2):
            at = Matrix.Translation(on_face(1.9 - i * 2.6, side * 7.2, .1)) @ slope
            m.stack([(0, 0, .62, .62, 2), (.32, 0, .62, .62, 2), (.38, 0, .5, .5, 2)], 'Trim', sides=20, matrix=at)
            m.stack([(.3, 0, .17, .17, 2), (1.25, .28, .15, .15, 2), (1.42, .32, .23, .23, 2), (1.6, .34, .2, .2, 2)], 'Trim', sides=14, matrix=at)
        m.box(on_face(-2.9, side * 7.2), (1.2, 2.4, .3), 'Red' if side > 0 else 'Trim', bevel=.12, matrix=slope)
    return m.finish(scale=.01, sharp=38)


def build_flame():
    """Exhaust flame, one unit long behind the origin; scaled by the game."""
    m = Model('SM_Flame')
    rings = [(0, .39), (-.12, .43), (-.35, .40), (-.65, .26), (-.88, .11), (-1.0, .02)]
    m.loft([[Vector((x, math.cos(2 * math.pi * i / 20) * r, math.sin(2 * math.pi * i / 20) * r)) for i in range(20)] for x, r in rings], 'Hot')
    return m.finish()


def export(item, folder):
    for other in bpy.context.scene.objects:
        other.select_set(other == item)
    bpy.context.view_layer.objects.active = item
    bpy.ops.export_scene.fbx(filepath=os.path.join(folder, item.name + '.fbx'), use_selection=True, object_types={'MESH'}, mesh_smooth_type='FACE',
                             add_leaf_bones=False, bake_anim=False, use_triangles=True)


def preview(items, folder):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_cavity = True
    scene.display.shading.show_shadows = True
    scene.render.resolution_x, scene.render.resolution_y = 960, 620
    camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.clip_start = .001
    for item in items:
        for other in items:
            other.hide_render = other != item
        corners = [Vector(c) for c in item.bound_box]
        center = sum(corners, Vector()) / 8
        size = max((c - center).length for c in corners)
        for name, way in (('back', (-1, -.55, .55)), ('front', (1, .7, .35)), ('top', (-.01, 0, 1)), ('side', (0, -1, .02)), ('low', (.6, -.8, -.6))):
            way = Vector(way).normalized()
            camera.location = center + way * size * 2.6
            camera.rotation_euler = (-way).to_track_quat('-Z', 'Y').to_euler()
            scene.render.filepath = os.path.join(folder, f'{item.name}_{name}.png')
            bpy.ops.render.render(write_still=True)


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    folder = os.path.abspath(arguments[0])
    os.makedirs(folder, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    items = [build_jet(), build_stick(), build_stick_base(), build_console(), build_flame()]
    for item in items:
        export(item, folder)
        print('MODEL', item.name, 'triangles', sum(len(p.vertices) - 2 for p in item.data.polygons), 'size', tuple(round(v, 3) for v in item.dimensions))
    if '--preview' in arguments:
        preview(items, folder)


if __name__ == '__main__':
    main()
