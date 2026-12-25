"""Build the dead-end arm asphalt cover (12 x 6.2 m) used to hide phantom crosswalk paint.

Run from the repo root or game/kit/roads:
  /Applications/Blender.app/Contents/MacOS/Blender --background --factory-startup \
      --python scripts/build_dead_end_cover.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy
import roadlib
import build_road_kit as kit

NAME = "SM_Road_DeadEndCover_12x6"
OUT = os.path.join(kit.EXPORT_DIR, NAME + ".glb")


def main():
    kit.reset_scene()
    mats = roadlib.make_materials()
    mb = roadlib.MeshBuilder(NAME)
    # Local closed arm points +Y: covers x[-6,6], y[6,12.2]. Sits 6 mm over the paint, below a tyre's notice.
    z = 0.006
    mb.add_poly([(-6.0, 6.0, z), (6.0, 6.0, z), (6.0, 12.2, z), (-6.0, 12.2, z)],
                "MAT_Asphalt", hint=(0, 0, 1))
    coll = bpy.data.collections.new(NAME)
    bpy.context.scene.collection.children.link(coll)
    roadlib.build_mesh_object(NAME, mb, coll, mats, ["MAT_Asphalt"])
    os.makedirs(kit.EXPORT_DIR, exist_ok=True)
    kit.export_tile(NAME, coll, OUT)
    print("EXPORTED %s: %d bytes" % (NAME, os.path.getsize(OUT)))


if __name__ == "__main__":
    main()
