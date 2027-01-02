"""Builds the boss, a flying wing 800 m across, and its parts from numbers and exports them as FBX.

blender --background --python Tools/blender/build_boss.py -- <output folder> [--preview]
Then run build_boss() of Tools/import_models.py in the Unreal Editor. Metres; X is forward, Y is left (Unreal mirrors it to right), Z is up.
The places of the parts and the boxes that stop shots are in Source/SkyCombat/Combat/SkyBoss.cpp; keep in step with them.
"""
import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector, noise

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_models as base

base.SLOT_COLORS.update({'Hull': (0.17, 0.19, 0.22), 'Window': (1.0, 0.75, 0.35), 'Burnt': (0.015, 0.014, 0.013)})
Model, export = base.Model, base.export

# Half width, leading edge, trailing edge, thickness.
STATIONS = [(0, 165, -118, 52), (30, 140, -116, 51), (60, 112, -110, 47), (76, 88, -84, 35), (140, 56, -112, 33), (202, 27, -139, 30), (213, 21, -114, 27),
            (300, -22, -149, 23.5), (374, -60, -182, 21), (404, -77, -140, 12), (416, -88, -112, 3)]
# Blunt at the front: share of the chord, share of half the thickness.
PROFILE = [(0, .03), (.008, .25), (.025, .48), (.06, .72), (.12, .91), (.20, .99), (.30, 1), (.48, 1), (.62, .97), (.75, .86), (.87, .62), (.96, .32), (1, .08)]


def sweep(side, out, ahead, up):
    """OnWing of SkyBoss.cpp."""
    s, c = math.sin(math.radians(24)), math.cos(math.radians(24))
    return Vector((10 - out * s + ahead * c, side * (50 + out * c + ahead * s), up))


ENGINES = [sweep(side, out, ahead, 0) for side in (-1, 1) for out, ahead in ((70, -80), (215, -52))]
RADAR = Vector((20, 0, 26))
LAUNCHERS = [p for side in (-1, 1) for p in (sweep(side, 120, 15, 19), Vector((-20, side * 35, -26.5)))]
TURRETS = [p for side in (-1, 1) for p in (sweep(side, 250, 15, 15), sweep(side, 110, 10, -20), sweep(side, 290, 10, -15))]


def between(points, t):
    for a, b in zip(points, points[1:]):
        if t <= b[0]:
            k = (t - a[0]) / (b[0] - a[0])
            return [p + (q - p) * k for p, q in zip(a[1:], b[1:])]
    return list(points[-1][1:])


def share(x, y):
    """How far back on the chord a place is, 0-1."""
    front, back, _ = between(STATIONS, abs(y))
    return (front - x) / (front - back)


def surface(x, y, top):
    _, _, thick = between(STATIONS, abs(y))
    return (1 if top else -1) * thick / 2 * between(PROFILE, min(max(share(x, y), 0), 1))[0]


def near_part(x, y, top, margin):
    for spots, radius in ((LAUNCHERS, 17), (TURRETS, 11), ([RADAR], 20)):
        for p in spots:
            if (p.z > 0) == top and math.hypot(p.x - x, p.y - y) < radius + margin:
                return True
    return False


def plate(m, corners, top, height, slot='Hull', inset=.25):
    """A raised plate that follows the surface."""
    way = 1 if top else -1
    middle = sum((Vector(c) for c in corners), Vector((0, 0))) / 4
    low = [Vector((x, y, surface(x, y, top) - way * 1.0)) for x, y in corners]
    high = []
    for x, y in corners:
        p = Vector((x, y)).lerp(middle, inset / max((Vector((x, y)) - middle).length, .1))
        high.append(Vector((p.x, p.y, surface(p.x, p.y, top) + way * height)))
    m.loft([low, high], slot, cap_start=False)


def on_surface(m, x, y, top, size, slot, sink=.3):
    way = 1 if top else -1
    m.box((x, y, surface(x, y, top) + way * (size[2] / 2 - sink)), size, slot)


def build_hull():
    m = Model('SM_Boss')
    widths = []
    for (a, *_), (b, *_) in zip(STATIONS, STATIONS[1:]):
        steps = max(1, round((b - a) / 16))
        widths += [a + (b - a) * i / steps for i in range(steps)]
    widths.append(STATIONS[-1][0])
    rings = []
    for y in [-w for w in reversed(widths[1:])] + widths:
        front, back, thick = between(STATIONS, abs(y))
        upper = [Vector((front + (back - front) * t, y, thick / 2 * h)) for t, h in PROFILE]
        rings.append(upper + [Vector((p.x, p.y, -p.z)) for p in reversed(upper)])
    m.loft(rings, 'Hull')

    for side in (-1, 1):
        # The same seed on both sides: built alike, as a real machine would be.
        rng = random.Random(7)
        for top in (True, False):
            # Armour plates of many sizes.
            y = 3.0
            while y < 385:
                deep = rng.uniform(7, 17)
                x = 160 - rng.uniform(0, 10)
                while x > -185:
                    long = rng.choice((8, 12, 18, 26))
                    corners = [(x, side * (y + .5)), (x, side * (y + deep - .5)), (x - long + 1, side * (y + deep - .5)), (x - long + 1, side * (y + .5))]
                    if all(.05 < share(*c) < .95 for c in corners) and rng.random() < .62 and not near_part(x - long / 2, side * (y + deep / 2), top, max(long, deep) * .6):
                        plate(m, corners, top, rng.choice((.25, .4, .4, .7, 1.1)))
                    x -= long
                y += deep
            # Small things in groups: vents, boxes, pipes. They give the eye something to measure by.
            for _ in range(75):
                cx, cy = rng.uniform(-150, 130), rng.uniform(6, 375)
                along = rng.random() < .5
                for i in range(rng.randint(3, 9)):
                    x, y = (cx - i * 3.4, cy) if along else (cx + rng.uniform(-5, 5), cy + rng.uniform(-6, 6))
                    size = (2.4, rng.uniform(2, 5), 1.3) if along else (rng.uniform(1, 5), rng.uniform(1, 4), rng.uniform(.8, 2.6))
                    if .06 < share(x, side * y) < .92 and not near_part(x, side * y, top, 4):
                        on_surface(m, x, side * y, top, size, 'Dark' if along else 'Trim' if rng.random() < .25 else 'Hull')
            # Ducts out to the wing tip.
            for t, wide in ((.16, 2.2), (.58, 3.2), (.61, 1.4)):
                y = 80.0
                while y < 372:
                    ends = []
                    for w in (y, y + 10.6):
                        front, back, _ = between(STATIONS, w)
                        ends.append(front + (back - front) * t)
                    if not near_part(ends[0], side * (y + 5), top, 6):
                        plate(m, [(ends[0] + wide / 2, side * y), (ends[1] + wide / 2, side * (y + 10.6)), (ends[1] - wide / 2, side * (y + 10.6)), (ends[0] - wide / 2, side * y)], top, 1.5, 'Hull')
                    y += 11.4
        # Rows of lit windows behind the leading edge.
        for t, chance in ((.014, .8), (.034, .55)):
            y = 4.0
            while y < 330:
                front, back, _ = between(STATIONS, y)
                if int(y / 21) % 4 != 3 and rng.random() < chance:
                    on_surface(m, front + (back - front) * t, side * y, True, (.8, .9, .8), 'Window', .5)
                y += 3.2

        # Engine ducts: a mouth on top of the wing, running back into the engine.
        for p in (e for e in ENGINES if e.y * side > 0):
            start = p.x + 112
            lift = surface(p.x + 70, p.y, True)
            m.tube([(start - 9, 12.5, 6.2, 9, lift, 5), (start, 14, 7.5, 9, lift, 5), (start - 1, 15, 8.5, 9, lift, 5), (start - 24, 15.5, 9, 10, lift, 4.5), (p.x + 46, 15, 10, 14, lift * .6, 4),
                    (p.x + 24, 14.5, 14, 14, 0, 3.5), (p.x + 16, 14, 13.2, 13.2, 0, 3.5)], 'Hull', y=p.y, sides=32, rake=.5, cap_start=False)
            m.tube([(start - 8.8, 12.6, 6.3, 9, lift, 5), (start - 1.2, 13.8, 7.3, 9, lift, 5)], 'Dark', y=p.y, sides=32, rake=.5, cap_end=False)
            for k in range(-2, 3):
                m.box((start - 4, p.y + k * 5, lift + 2), (7, .5, 10), 'Trim')
            for k in range(7):
                m.box((start - 30 - k * 5, p.y, lift * (1 - k * .05) + 9.2 - k * .1), (2.2, 15, 1.2), 'Dark')

        # Collars that the turrets sit in, and the launchers' footings.
        for p in (t for t in TURRETS if t.y * side > 0):
            way = 1 if p.z > 0 else -1
            floor = surface(p.x, p.y, p.z > 0) - way * 2
            rim = p.z - way * 1.5
            at = Matrix.Translation(Vector((p.x, p.y, 0)))
            m.stack([(floor, 0, 11, 11, 2), (rim - way * 2, 0, 10, 10, 2), (rim, 0, 8.6, 8.6, 2), (rim, 0, 7.3, 7.3, 2), (rim - way * 4, 0, 7.2, 7.2, 2)], 'Hull', sides=24, matrix=at)
        for p in (l for l in LAUNCHERS if l.y * side > 0):
            way = 1 if p.z > 0 else -1
            m.box((p.x, p.y, p.z - way * 4.5), (36, 26, 5), 'Hull', bevel=1.2, segments=1)

        # Bay doors below, with a lit edge.
        for cx in (52, -62):
            plate(m, [(cx + 22, side * 2), (cx + 22, side * 20), (cx - 22, side * 20), (cx - 22, side * 2)], False, 1.3, 'Hull')
            for k in range(13):
                on_surface(m, cx + 20 - k * 3.3, side * 21.2, False, (1.4, .5, 1.0), 'Window', .2)

    # Bridge near the nose: two decks with windows all round.
    deck = surface(88, 0, True)
    for z, x0, x1, wide in ((deck - 2, 112, 56, 17), (deck + 4.5, 102, 60, 12), (deck + 10, 92, 64, 7.5)):
        m.tube([(x0, wide * .55, 2.2, 3, z, 3.5), (x0 - 7, wide, 5.6, 4, z, 4), (x1 + 8, wide, 5.6, 4, z, 4), (x1, wide * .7, 2.5, 3, z, 3.5)], 'Hull', sides=32)
        for side in (-1, 1):
            for k in range(int((x0 - x1 - 18) / 2.4)):
                m.box((x0 - 9 - k * 2.4, side * (wide - .1), z + 2.6), (1.3, .7, .9), 'Window')
        for k in range(-3, 4):
            m.box((x0 - 3.1, k * wide * .17, z + 3.3), (1.5, wide * .12, .8), 'Window')
    m.stack([(deck + 15, 0, .6, .6, 2), (deck + 29, 0, .15, .15, 2)], 'Trim', sides=8, matrix=Matrix.Translation(Vector((74, 0, 0))))
    m.box((74, 0, deck + 21), (.5, 9, .5), 'Trim')
    m.box((74, 0, deck + 24), (.5, 5, .5), 'Trim')

    # Spine behind the radar.
    m.tube([(-6, 7, 3, 6, 23, 4), (-14, 10, 8, 8, 23, 4), (-60, 10, 8, 10, 22, 4), (-96, 7, 6, 10, 15, 3.5), (-117, 3, 2, 5, 5, 3)], 'Hull', sides=32)
    for side in (-1, 1):
        for row in range(2):
            for k in range(22):
                if (k * 7 + row * 3) % 5:
                    m.box((-16 - k * 2.0, side * 9.9, 25 + row * 2.4), (1.0, .6, .8), 'Window')
    for k in range(6):
        m.box((-20 - k * 7, 0, 31.2), (4, 12 - k * .4, 1.6), 'Dark' if k % 2 else 'Trim')
    return m.finish(sharp=30)


def wreck(item, name, strength, holes, seed, keep=()):
    """A burnt and bent copy of a part, with holes torn in it."""
    import bmesh
    mesh = item.data.copy()
    mesh.name = name
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    long = [e for e in bm.edges if e.calc_length() > strength * 3]
    bmesh.ops.subdivide_edges(bm, edges=long, cuts=2, use_grid_fill=True)
    rng = random.Random(seed)
    spots = [rng.choice(list(bm.verts)).co.copy() for _ in range(holes)]
    # Welded first, or the pieces would drift apart.
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=.01)
    for v in bm.verts:
        v.co += noise.noise_vector(v.co * .16 + Vector((seed, 0, 0))) * strength + noise.noise_vector(v.co * .6) * strength * .35
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if any((f.calc_center_median() - s).length < strength * 2.2 for s in spots)], context='FACES')
    # Both sides of the torn skin are seen.
    inner = bmesh.ops.duplicate(bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces))['geom']
    bmesh.ops.reverse_faces(bm, faces=[f for f in inner if isinstance(f, bmesh.types.BMFace)])
    # One material for all that is burnt.
    names = [material.name for material in mesh.materials]
    left = ['Burnt'] + [n for n in names if n in keep]
    for f in bm.faces:
        f.material_index = left.index(names[f.material_index]) if names[f.material_index] in keep else 0
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.clear()
    for n in left:
        mesh.materials.append(bpy.data.materials[n])
    mesh.set_sharp_from_angle(angle=math.radians(25))
    made = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(made)
    return made


def burnt():
    material = bpy.data.materials.new('Burnt')
    material.diffuse_color = (*base.SLOT_COLORS['Burnt'], 1)
    return material


def build_engine():
    m = Model('SM_BossEngine')
    m.tube([(30, 12.5, 12, 12, 0, 3.5), (22, 14, 13.2, 13.2, 0, 3.2), (4, 15, 14, 14, 0, 2.6), (-10, 14.6, 14, 14, 0, 2.2), (-14, 13.6, 13.4, 13.4, 0, 2)], 'Hull', sides=40, cap_end=False)
    for x, slot, wide in ((15, 'Trim', 1.2), (-1, 'Red', 2.2), (-9, 'Trim', 1.0)):
        m.tube([(x + wide, 14.4, 13.6, 13.6, 0, 2.7), (x + wide * .8, 15.6, 14.8, 14.8, 0, 2.5), (x - wide * .8, 15.6, 14.8, 14.8, 0, 2.5), (x - wide, 14.4, 13.6, 13.6, 0, 2.5)], slot, sides=40)
    petals = []
    for x, radius, notch in ((-12, 13.0, 0), (-16, 13.4, 0), (-24, 12.4, .5), (-31, 10.4, .7), (-30.8, 9.8, .7), (-22, 11.4, 0), (-15, 11.0, 0)):
        petals.append([Vector((x, math.cos(a) * r, math.sin(a) * r)) for i in range(60) for a, r in [(2 * math.pi * i / 60, radius - (notch if i % 4 == 0 else 0))]])
    m.loft(petals, 'Metal', cap_start=False, cap_end=False)
    m.tube([(-19, 11.5, 11.5, 11.5, 0, 2), (-18.9, .2, .2, .2, 0, 2)], 'Hot', sides=40)
    m.tube([(-16, 4, 4, 4, 0, 2), (-22, 3.4, 3.4, 3.4, 0, 2), (-27, .4, .4, .4, 0, 2)], 'Metal', sides=20)
    for i in range(10):
        turn = Matrix.Rotation(2 * math.pi * (i + .5) / 10, 4, 'X')
        m.box(turn @ Vector((7, 0, 14.4)), (9, 2, 1.6), 'Dark' if i % 2 else 'Hull', matrix=turn)
        m.box(turn @ Vector((-19, 0, 13.3)), (7, .9, .9), 'Trim', matrix=turn)
    return m.finish(sharp=30)


def build_radar():
    m = Model('SM_BossRadar')
    m.stack([(-5, 0, 17, 17, 2), (1, 0, 17, 17, 2), (2, 0, 16, 16, 2)], 'Hull', sides=40)
    m.stack([(1.5, 0, 15.6, 15.6, 2), (3.4, 0, 15.6, 15.6, 2), (3.6, 0, 14.5, 14.5, 2)], 'Red', sides=40)
    m.stack([(z, 0, r, r, 2) for z, r in [(3.4 + math.sin(a) * 12, max(math.cos(a) * 15, .1)) for a in [math.pi / 2 * i / 9 for i in range(10)]]], 'Missile', sides=20)
    for i in range(8):
        turn = Matrix.Rotation(2 * math.pi * i / 8, 4, 'Z')
        m.box(turn @ Vector((16.5, 0, 1)), (3, 2.4, 4), 'Trim', matrix=turn)
    return m.finish(sharp=12)


def build_launcher():
    m = Model('SM_BossLauncher')
    m.box((0, 0, -1), (28, 18, 7), 'Hull', bevel=1.0, segments=1)
    m.box((0, 0, 2.4), (25.5, 15.5, 1), 'Red')
    for i in range(4):
        for side in (-1, 1):
            x, y = -9 + i * 6, side * 3.8
            at = Matrix.Translation(Vector((x, y, 0)))
            m.stack([(2, 0, 2.7, 3.3, 6), (4.2, 0, 2.7, 3.3, 6), (4.2, 0, 2.2, 2.8, 6), (1, 0, 2.2, 2.8, 6)], 'Trim', sides=24, matrix=at, cap_start=False)
            m.stack([(2.9, 0, 2.25, 2.85, 6), (3.0, 0, 2.2, 2.8, 6)], 'Dark', sides=24, matrix=at)
            m.stack([(2.8, 0, 1.3, 1.3, 2), (3.8, 0, .9, .9, 2), (4.7, 0, .1, .1, 2)], 'Missile', sides=14, matrix=at)
            # Lid, folded open.
            m.box((x, side * 8.3, 5.4), (4.8, .5, 5), 'Hull', matrix=Matrix.Rotation(-side * .35, 4, 'X'))
    return m.finish(sharp=30)


def build_turret():
    """Turns freely about its middle, X towards the target."""
    m = Model('SM_BossTurret')
    rings = [(math.sin(a) * 7, max(math.cos(a) * 7, .05)) for a in [-math.pi / 2 + math.pi * i / 14 for i in range(15)]]
    m.tube([(x, r, r, r, 0, 2) for x, r in reversed(rings)], 'Hull', sides=28)
    m.tube([(1.0, 6.9, 6.9, 6.9, 0, 2), (1.0, 7.3, 7.3, 7.3, 0, 2), (-1.0, 7.3, 7.3, 7.3, 0, 2), (-1.0, 6.9, 6.9, 6.9, 0, 2)], 'Red', sides=28)
    m.box((5.2, 0, 0), (4.5, 7.5, 4.2), 'Trim', bevel=.6, segments=1)
    for side in (-1, 1):
        y = side * 2.1
        m.tube([(13, .75, .75, .75, 0, 2), (6, 1.15, 1.15, 1.15, 0, 2)], 'Trim', y=y, sides=14)
        m.tube([(19, .55, .55, .55, 0, 2), (12, .55, .55, .55, 0, 2)], 'Metal', y=y, sides=14)
        m.tube([(19.4, .55, .55, .55, 0, 2), (19.2, .85, .85, .85, 0, 2), (17.4, .85, .85, .85, 0, 2), (17.2, .55, .55, .55, 0, 2)], 'Dark', y=y, sides=14)
    return m.finish(sharp=30)


def preview(items, folder):
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_cavity = True
    scene.display.shading.show_shadows = True
    scene.render.resolution_x, scene.render.resolution_y = 1400, 800
    camera = bpy.data.objects.new('Camera', bpy.data.cameras.new('Camera'))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.clip_start, camera.data.clip_end = .5, 5000

    def take(name, target, way, distance):
        way = Vector(way).normalized()
        camera.location = Vector(target) + way * distance
        camera.rotation_euler = (-way).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = os.path.join(folder, name + '.png')
        bpy.ops.render.render(write_still=True)

    hull, *parts = items
    for item in parts:
        item.location = {'SM_BossEngine': (0, 0, 0), 'SM_BossRadar': (0, 50, 0), 'SM_BossLauncher': (0, 95, 0), 'SM_BossTurret': (0, 135, 0)}[item.name.replace('Broken', '')]
        item.location.x -= 60 if 'Broken' in item.name else 0
    hull.hide_render = True
    take('parts_front', (-30, 65, 0), (.8, .25, .7), 190)
    take('parts_back', (-30, 65, 0), (-.9, -.25, .6), 190)
    # Put together as in the game.
    hull.hide_render = False
    for item in parts:
        item.hide_render = True
    for name, spots in (('SM_BossEngine', ENGINES), ('SM_BossRadar', [RADAR]), ('SM_BossLauncher', LAUNCHERS), ('SM_BossTurret', TURRETS)):
        for p in spots:
            copy = bpy.data.objects.new('copy', bpy.data.objects[name].data)
            scene.collection.objects.link(copy)
            copy.location = p
            if name == 'SM_BossLauncher' and p.z < 0:
                copy.rotation_euler = (math.pi, 0, 0)
    take('whole_front', (-30, 0, 0), (1, .5, .45), 850)
    take('whole_top', (-30, 0, 0), (-.05, 0, 1), 850)
    take('whole_back', (-30, 0, 0), (-1, .4, .4), 800)
    take('whole_low', (-30, 0, 0), (.6, -.6, -.7), 800)
    take('near_bridge', (40, 0, 20), (.9, .8, .5), 190)
    take('near_engine', (-90, 90, 0), (-.9, .6, .6), 190)


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:]
    folder = os.path.abspath(arguments[0])
    os.makedirs(folder, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    burnt()
    items = [build_hull()]
    for made, strength, holes in ((build_engine(), 2.2, 5), (build_radar(), 2.4, 5), (build_launcher(), 1.6, 3), (build_turret(), 1.5, 3)):
        items += [made, wreck(made, made.name + 'Broken', strength, holes, len(items), keep=('Hot',))]
    for item in items:
        export(item, folder)
        print('MODEL', item.name, 'triangles', sum(len(p.vertices) - 2 for p in item.data.polygons), 'size', tuple(round(v, 1) for v in item.dimensions), [s.name for s in item.data.materials])
    if '--preview' in arguments:
        preview(items, folder)


main()
