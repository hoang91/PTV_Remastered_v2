import os
import sys
import bpy

argv = sys.argv
if "--" in argv:
    args = argv[argv.index("--") + 1:]
else:
    args = []

poc_root = args[0] if len(args) >= 1 else r"C:\PTV_Remastered_v2\qa_reports\converter_scratch"

checks = [
    {
        "name": "Hopy",
        "path": os.path.join(poc_root, "monsters", "hopy", "hopy.glb"),
        "min_bones": 5,
        "min_actions": 5,
        "min_faces": 100,
        "min_images": 1,
        "min_height": 0.70,
        "max_height": 1.30,
    },
    {
        "name": "Fighter_Complete",
        "path": os.path.join(poc_root, "characters", "fighter", "fighter_complete.glb"),
        "min_bones": 64,
        "min_actions": 8,
        "min_faces": 1200,
        "min_images": 2,
        "min_height": 1.65,
        "max_height": 2.15,
    },
    {
        "name": "Fighter_Body",
        "path": os.path.join(poc_root, "characters", "fighter", "fighter_body.glb"),
        "min_bones": 64,
        "min_actions": 8,
        "min_faces": 400,
        "min_images": 1,
        "min_height": 1.30,
        "max_height": 2.10,
    },
    {
        "name": "Fighter_Head",
        "path": os.path.join(poc_root, "characters", "fighter", "fighter_head.glb"),
        "min_bones": 64,
        "min_actions": 0,
        "min_faces": 600,
        "min_images": 1,
        "min_height": 0.15,
        "max_height": 0.60,
    },
    {
        "name": "Ricarten_Stage",
        "path": os.path.join(poc_root, "stages", "ricarten", "village-2.glb"),
        "min_bones": 0,
        "min_actions": 0,
        "min_faces": 40000,
        "min_images": 100,
        "min_height": 20.0,
        "max_height": 100.0,
    },
]

failures = []

for cfg in checks:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    path = cfg["path"]
    if not os.path.isfile(path):
        failures.append(f"{cfg['name']}: File not found: {path}")
        continue

    try:
        bpy.ops.import_scene.gltf(filepath=path)
    except Exception as exc:
        failures.append(f"{cfg['name']}: Blender glTF import raised exception: {exc}")
        continue

    # Filter visible scene objects (excludes Blender 5.3's hidden glTF bone-shape Icosphere)
    scene_objs = list(bpy.context.scene.objects)
    armatures = [obj for obj in scene_objs if obj.type == "ARMATURE"]
    meshes = [
        obj for obj in scene_objs
        if obj.type == "MESH" and not obj.name.startswith("Icosphere")
    ]
    total_bones = sum(len(a.data.bones) for a in armatures)
    total_faces = sum(len(m.data.polygons) for m in meshes)
    total_actions = len(bpy.data.actions)
    total_images = len(bpy.data.images)

    if len(meshes) == 1 and meshes[0].name == "Cube" and total_faces == 6:
        failures.append(f"{cfg['name']}: File appears overwritten by Blender default Cube!")
        continue

    min_z, max_z = 1e9, -1e9
    for m in meshes:
        mw = m.matrix_world
        for v in m.data.vertices:
            wz = (mw @ v.co).z
            if wz < min_z:
                min_z = wz
            if wz > max_z:
                max_z = wz
    height = (max_z - min_z) if max_z >= min_z else 0.0

    has_armature_mod = any(
        any(mod.type == "ARMATURE" and mod.object is not None for mod in m.modifiers)
        for m in meshes
    )

    # Verify skinned animation playback stays bounded (no bone explosion)
    anim_checked = False
    anim_height = height
    if cfg["min_bones"] > 0 and armatures and meshes:
        bpy.context.scene.frame_set(10)
        deps = bpy.context.evaluated_depsgraph_get()
        eval_obj = meshes[0].evaluated_get(deps)
        eval_mesh = eval_obj.to_mesh()
        if len(eval_mesh.vertices) > 0:
            ezs = [(eval_obj.matrix_world @ v.co).z for v in eval_mesh.vertices]
            anim_height = max(ezs) - min(ezs)
            anim_checked = True
        eval_obj.to_mesh_clear()

    errs = []
    if total_bones < cfg["min_bones"]:
        errs.append(f"bones={total_bones} < {cfg['min_bones']}")
    if cfg["min_bones"] > 0 and not has_armature_mod:
        errs.append("missing ARMATURE modifier on mesh")
    if total_actions < cfg["min_actions"]:
        errs.append(f"actions={total_actions} < {cfg['min_actions']}")
    if total_faces < cfg["min_faces"]:
        errs.append(f"faces={total_faces} < {cfg['min_faces']}")
    if total_images < cfg["min_images"]:
        errs.append(f"images={total_images} < {cfg['min_images']}")
    if not (cfg["min_height"] <= height <= cfg["max_height"]):
        errs.append(f"height={height:.3f}m not in [{cfg['min_height']}..{cfg['max_height']}]")
    if anim_checked and not (0.2 <= anim_height <= cfg["max_height"] * 2.0):
        errs.append(f"animated frame10 height={anim_height:.3f}m looks exploded/collapsed")

    if errs:
        msg = f"[FAIL] TC-019 Blender Import {cfg['name']}: " + "; ".join(errs)
        print(msg)
        failures.append(msg)
    else:
        anim_note = f", animF10_h={anim_height:.3f}m" if anim_checked else ""
        print(
            f"[PASS] TC-019 Blender Import {cfg['name']}: "
            f"meshes={len(meshes)}, faces={total_faces}, armatures={len(armatures)}, "
            f"bones={total_bones}, actions={total_actions}, images={total_images}, "
            f"height={height:.3f}m{anim_note}, skinned={has_armature_mod}"
        )

if failures:
    print(f"BLENDER_VERIFY_FAILED ({len(failures)} failures)")
    sys.exit(1)

print("BLENDER_VERIFY_PASSED (4/4 PoC assets verified inside Blender)")
sys.exit(0)

