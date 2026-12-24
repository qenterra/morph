"""Validate the editable artwork and its correspondence to the release inventory."""
import hashlib
import runpy
from pathlib import Path

import bpy

art = Path(__file__).resolve().parents[1]
root = art.parent
renderer = runpy.run_path(str(art / "tools/render-artwork.py"))
native = {p.stem for p in (root / "src/ui/assets/blender").glob("*.png")}
views = set(renderer["VIEWS"])
assert set(renderer["ASSETS"]) == native | views
assert all((root / "docs/assets" / (name + ".png")).is_file() for name in views)

files = sorted(art.rglob("*.blend"))
expected = {"morph-interface", "cabinet", "keycaps", "encoders-and-indicators", "crt-left", "crt-right"}
assert {p.stem for p in files} == expected
marks = set()
for file in files:
    bpy.ops.wm.open_mainfile(filepath=str(file), load_ui=False, use_scripts=False)
    data = bpy.data
    assert not data.libraries and not data.texts and not data.sounds and not data.movieclips, file
    assert not any(bpy.utils.blend_paths(packed=False)), file
    assert all(f.filepath == "<builtin>" for f in data.fonts), file
    assert bpy.context.scene.camera and data.meshes and data.materials, file
    assert all("strong morph" not in o.name.lower() for o in data.objects), file
    for image in data.images:
        if image.source != "FILE":
            continue
        assert image.filepath == "//original-badge.png" and image.packed_file, file
        marks.add(hashlib.sha256(image.packed_file.data).hexdigest())
    print(f"{file.name}: {len(data.objects)} objects, {len(data.materials)} materials")
assert len(marks) == 1, "The packed project marque must be the same in both scenes."
print(f"Verified {len(files)} portable scenes, {len(native)} UI assets and {len(views)} product views.")
