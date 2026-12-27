"""Build the dead-end sidewalk plaza slab (12 x 6 m) that replaces the asphalt DeadEndCover at closed arms.

Blender local: closed arm points +Y, same footprint as SM_Road_DeadEndCover_12x6 (x -6..6, y 6..12).
Top is a raised concrete sidewalk slab at z = 0.150 (matching the 0.15 m sidewalk / apron tops) with a
curb face along the intersection edge (y = 6); collision hull top = 0.150 so the bike steps up like a curb.

Run:
  /Applications/Blender.app/Contents/MacOS/Blender --background --factory-startup \
      --python scripts/build_dead_end_plaza.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy
import roadlib
import build_road_kit as kit

NAME = "SM_Sidewalk_DeadEnd_Plaza_12x6"
OUT = os.path.join(kit.EXPORT_DIR, NAME + ".glb")
CONCRETE = "MAT_Concrete_Sidewalk"
CURB = "MAT_Curb"


def main():
    kit.reset_scene()
    mats = roadlib.make_materials()
    mb = roadlib.MeshBuilder(NAME)
    x0, x1 = -6.0, 6.0
    y0, y1 = 6.0, 12.0
    zt = 0.150
    zb = -0.05
    # concrete top (flush with the dead-end apron top at y = 12)
    mb.add_poly([(x0, y0, zt), (x1, y0, zt), (x1, y1, zt), (x0, y1, zt)], CONCRETE, hint=(0, 0, 1))
    # curb faces: intersection edge (y0, faces -Y), sides x0/x1, back edge (y1, hidden by apron)
    mb.add_poly([(x0, y0, zb), (x1, y0, zb), (x1, y0, zt), (x0, y0, zt)], CURB, hint=(0, -1, 0))
    mb.add_poly([(x0, y1, 0.0), (x1, y1, 0.0), (x1, y1, zt), (x0, y1, zt)], CURB, hint=(0, 1, 0))
    mb.add_poly([(x0, y0, 0.0), (x0, y1, 0.0), (x0, y1, zt), (x0, y0, zt)], CURB, hint=(-1, 0, 0))
    mb.add_poly([(x1, y0, 0.0), (x1, y1, 0.0), (x1, y1, zt), (x1, y0, zt)], CURB, hint=(1, 0, 0))
    mb.add_poly([(x0, y0, zb), (x1, y0, zb), (x1, y1, zb), (x0, y1, zb)], CURB, hint=(0, 0, -1))
    # corner wings: the intersection tile's corner patch has a 2.5 m curb return centred at (6.5+2.0, 6.5+2.0)
    # from the tile corner; at closed arms the small curved triangles beside the plaza corners were bare
    # ground. Fill both with concrete at sidewalk height (arc approximated with 9 segments).
    import math
    cx, cy, R = 8.5, 8.5, 2.5
    arc = []
    for i in range(10):
        th = math.radians(180.0 + 90.0 * i / 9.0)
        arc.append((cx + R * math.cos(th), cy + R * math.sin(th)))
    wing_r = [(6.0, 6.0), (6.0, 8.5)] + arc + [(8.5, 6.0)]
    wing_l = [(-x, y) for (x, y) in reversed(wing_r)]
    mb.add_poly([(x, y, zt) for (x, y) in wing_r], CONCRETE, hint=(0, 0, 1))
    mb.add_poly([(x, y, zt) for (x, y) in wing_l], CONCRETE, hint=(0, 0, 1))

    coll = bpy.data.collections.new(NAME)
    bpy.context.scene.collection.children.link(coll)
    roadlib.build_mesh_object(NAME, mb, coll, mats, [CONCRETE, CURB])
    cs = roadlib.CollisionSet("h")
    cs.add_box(x0, x1, y0, y1, -0.10, zt)
    cs.add_box(6.0, 8.5, 6.0, 8.5, -0.10, zt)
    cs.add_box(-8.5, -6.0, 6.0, 8.5, -0.10, zt)
    roadlib.build_collision_object("UCX_%s_01" % NAME, cs, coll)
    os.makedirs(kit.EXPORT_DIR, exist_ok=True)
    kit.export_tile(NAME, coll, OUT)
    print("EXPORTED %s: %d bytes" % (NAME, os.path.getsize(OUT)))


if __name__ == "__main__":
    main()
