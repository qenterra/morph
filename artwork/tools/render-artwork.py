"""Render Morph's editable Blender artwork. See artwork/readme.md."""
import argparse
import json
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import bpy

ART = Path(__file__).resolve().parents[1]
RIGS = ART / "rigs"
CAPS = json.loads((RIGS / "keycap-layout.json").read_text())
CABINET = {
    "chassis-900": ("cab900", 900, 600),
    "chassis-720": ("cab720", 720, 520),
    "control-rail": ("rail", 854, 88),
    "about-plate": ("about", 548, 418),
    "badge": ("logo", 272, 96),
}
PILOTS = {"led-off": "StatusLightOff", "led-ready": "StatusLight", "led-error": "StatusLightError"}
VIEWS = {"morph-front": ("Product | front", 1000), "morph-detail": ("Product | rail and glass", 640)}
DIALS = {"dial-morph-poses": "MorphDial", "dial-output-poses": "OutputDial"}
TUBES = {stem + suffix for stem in ("crt-glass", "crt-body", "crt-body-empty") for suffix in ("", "-right")}
ASSETS = sorted(set(VIEWS) | set(CAPS) | set(CABINET) | set(PILOTS) | set(DIALS) | TUBES | {"crt-phosphor-motion"})


def open_rig(stem):
    src = ART / "morph-interface.blend" if stem == "product" else RIGS / (stem + ".blend")
    bpy.ops.wm.open_mainfile(filepath=str(src), load_ui=False, use_scripts=False)
    if bpy.data.libraries or any(bpy.utils.blend_paths(packed=False)):
        raise RuntimeError(f"{src.name} has an unpacked or linked dependency")
    return bpy.context.scene


def isolate(stem):
    for layer in bpy.context.view_layer.layer_collection.children:
        layer.exclude = layer.name != stem


def size(scene, width, height):
    scene.render.resolution_x, scene.render.resolution_y = width, height
    scene.render.resolution_percentage = 100


def still(scene, path):
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)


def decode(path):
    return subprocess.check_output(["ffmpeg", "-nostdin", "-v", "error", "-i", str(path),
        "-f", "rawvideo", "-pix_fmt", "rgba", "-frames:v", "1", "pipe:1"])


def encode(path, width, height, rgba):
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-f", "rawvideo",
        "-pix_fmt", "rgba", "-s", f"{width}x{height}", "-i", "pipe:0",
        "-frames:v", "1", "-threads", "1", str(path)], input=rgba, check=True)


def assemble(frames, width, height, columns):
    rows = (len(frames) + columns - 1) // columns
    pitch = width * 4
    image = bytearray(rows * height * columns * pitch)
    for i, frame in enumerate(frames):
        if len(frame) != height * pitch:
            raise ValueError("Sprite frame dimensions do not match the layout")
        for y in range(height):
            start = ((i // columns * height + y) * columns + i % columns) * pitch
            image[start:start + pitch] = frame[y * pitch:(y + 1) * pitch]
    return image


def control(name, dest, tmp):
    dial = name in DIALS
    scene = open_rig("encoders-and-indicators" if dial else "keycaps")
    coll = DIALS[name] if dial else name
    isolate(coll)
    if dial:
        width, height, count, cols = 120, 120, 81, 9
        shaft = next(o for o in bpy.data.collections[coll].objects if o.name.startswith("Shaft |"))
        scene.camera.data.ortho_scale = .48
    else:
        w, h, count = CAPS[name]
        width, height, cols = w * 3, h * 3, count
        scene.camera.data.ortho_scale = w / 100
    size(scene, width, height)
    scene.cycles.samples = 64 if dial else 50
    frames = []
    for i in range(count):
        if dial:
            shaft["position"] = i / 80
            shaft.update_tag(refresh={"OBJECT"})
            bpy.context.view_layer.update()
        else:
            scene.frame_set(i + 1)
        path = tmp / f"pose-{i:02}.png"
        still(scene, path)
        frames.append(decode(path))
    encode(dest, cols * width, ((count + cols - 1) // cols) * height, assemble(frames, width, height, cols))


def glass(body, beauty, width, height):
    """Keep the rendered reflection above the graticule without drawing the rear plate twice."""
    layer = bytearray(len(body))
    for y in range(height):
        for x in range(width):
            p = 4 * (y * width + x)
            u, v = (x + .5) / width - .5, (y + .5) / height - .5
            if abs(2*u/.934)**5.8 + abs(2*v/.833)**5.8 > 1 or body[p+3] < 252:
                continue
            gate = max(0, min(1, max((abs(u)-.151)/.085, (abs(v)-.103)/.12)))
            gate *= gate * (3 - 2*gate)
            diff = [round(max(0, beauty[p+c] - body[p+c]) * gate) for c in range(3)]
            if max(diff) < 3:
                continue
            alpha = round(255 * min(.48, max(diff[c]/max(1, 255-body[p+c]) for c in range(3))))
            rgb = [max(0, min(255, round(body[p+c] + diff[c] * 255 / max(1, alpha)))) for c in range(3)]
            layer[p:p+4] = bytes([*rgb, alpha])
    return layer


def optics(name, dest, tmp):
    side = "right" if name.endswith("-right") else "left"
    scene = open_rig("crt-" + side)
    objects = bpy.data.objects
    phosphor = bpy.data.materials["P31 unexcited phosphor"].node_tree
    strength = phosphor.nodes["Principled BSDF"].inputs["Emission Strength"]
    if name == "crt-phosphor-motion":
        electrode = objects["05 • Inner phosphor electrode"]
        for obj in bpy.data.collections["MORPH_CRT_Module"].objects:
            obj.hide_render = obj != electrode
        for obj in bpy.data.collections["CRT_Reflected_Cards"].objects:
            obj.hide_render = True
        field = strength.links[0].from_node.inputs[1].links[0].from_node.inputs[0].links[0].from_socket
        emission = phosphor.nodes.new("ShaderNodeEmission")
        phosphor.links.new(field, emission.inputs[0])
        phosphor.links.new(emission.outputs[0], phosphor.nodes["Material Output"].inputs["Surface"])
        scene.view_settings.view_transform = "Raw"
        scene.view_settings.look = "None"
        scene.render.dither_intensity = 0
        scene.cycles.use_denoising = False
        scene.cycles.samples = 6
        size(scene, 396, 99)
        frames = []
        for i in range(16):
            path = tmp / f"field-{i}.png"
            scene.frame_set(i + 1)
            still(scene, path)
            frames.append(phosphor_alpha(decode(path), 396, 99))
        encode(dest, 1584, 396, assemble(frames, 396, 99, 4))
        return
    for link in list(strength.links):
        phosphor.links.remove(link)
    strength.default_value = .155
    wants_glass = name.startswith("crt-glass")
    if wants_glass:
        still(scene, tmp / "beauty.png")
    for obj in bpy.data.collections["CRT_Reflected_Cards"].objects:
        obj.hide_render = True
    if "empty" in name:
        objects["07 • Photodeposited face grid"].hide_render = True
        objects["08 • Centreline subdivision marks"].hide_render = True
        objects["09 • Prompt aperture, empty state only"].hide_render = False
    if wants_glass:
        still(scene, tmp / "body.png")
        w, h = scene.render.resolution_x, scene.render.resolution_y
        encode(dest, w, h, glass(decode(tmp / "body.png"), decode(tmp / "beauty.png"), w, h))
    else:
        still(scene, dest)


def phosphor_alpha(field, width, height):
    out = bytearray(len(field))
    for y in range(height):
        for x in range(width):
            p = 4 * (y*width + x)
            nx, ny = ((x+.5)/width-.5)/.453, ((y+.5)/height-.5)/.360
            dist = (abs(nx)**5.6 + abs(ny)**5.6)**(1/5.6)
            fade = max(0, min(1, (1-dist)/.082))
            fade *= fade * (3-2*fade)
            val = (field[p] - 141)/27
            rgb, alpha = ((113,169,121), min(28,255*.030*val)) if val >= 0 else ((11,21,17),min(61,255*(-.077*val)))
            alpha = round(alpha * fade * field[p+3]/255)
            if alpha:
                out[p:p+4] = bytes([*rgb, alpha])
    return out


def remove_render_metadata(path):
    """Retain color information and image data, not saved-project names or host details."""
    src = path.read_bytes()
    chunks, offset = [src[:8]], 8
    while offset < len(src):
        length, tag = struct.unpack_from(">I4s", src, offset)
        end = offset + length + 12
        if tag not in (b"tEXt", b"zTXt", b"iTXt", b"eXIf", b"tIME"):
            chunks.append(src[offset:end])
        offset = end
    path.write_bytes(b"".join(chunks))


def render(name, dest, tmp):
    if name in CAPS or name in DIALS:
        return control(name, dest, tmp)
    if name in TUBES or name == "crt-phosphor-motion":
        return optics(name, dest, tmp)
    if name in VIEWS:
        scene = open_rig("product")
        cam, h = VIEWS[name]
        scene.camera = bpy.data.objects[cam]
        size(scene, 1440, h)
    elif name in PILOTS:
        scene = open_rig("encoders-and-indicators")
        isolate(PILOTS[name])
        size(scene, 27, 27)
        scene.camera.data.ortho_scale = .09
        scene.cycles.samples = 128
    else:
        scene = open_rig("cabinet")
        key, w, h = CABINET[name]
        if name == "badge":
            scene.cycles.samples = 48
        for c in scene.collection.children:
            c.hide_render = c.name != "Editable | " + key and not c.name.startswith("00 |")
        scene.camera.data.ortho_scale = max(w, h) / 100
        size(scene, w*2, h*2)
    still(scene, dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--all", action="store_true", help="Render every release image")
    parser.add_argument("--list", action="store_true", help="List every renderable asset")
    parser.add_argument("--output", type=Path, help="Output directory (existing names are never overwritten)")
    parser.add_argument("assets", nargs="*", help="Asset names without extensions")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    if args.list:
        print("\n".join(ASSETS))
    else:
        if args.all:
            if args.assets:
                parser.error("Choose either --all or specific assets")
            args.assets = ASSETS
        if not args.output or not args.assets:
            parser.error("Pass --output and one or more asset names (or --list)")
        if not set(args.assets) <= set(ASSETS):
            parser.error("Unknown asset (see --list)")
        output = args.output.resolve()
        output.mkdir(parents=True, exist_ok=True)
        for name in args.assets:
            if (output / (name + ".png")).exists():
                parser.error(f"{name}.png exists; choose an empty output directory")
        if any(n in CAPS or n in DIALS or n.startswith("crt-glass") or n == "crt-phosphor-motion" for n in args.assets) and not shutil.which("ffmpeg"):
            parser.error("FFmpeg is required to pack sprites and composite optical layers")
        for name in args.assets:
            with tempfile.TemporaryDirectory() as work:
                dest = output / (name + ".png")
                render(name, dest, Path(work))
                remove_render_metadata(dest)
