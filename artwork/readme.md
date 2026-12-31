# Morph artwork

For **Morph 1.1**, open the [Precision Deck Blender source](instrument/readme.md). It contains two source screens, one playable result and the piano action.

## Morph 1.0

Open [morph-interface.blend](morph-interface.blend) in Blender 5.3.1 to edit the original two-input, two-output layout. The green displays are deliberately empty: the native editor draws the waveforms and playheads from the loaded files.

The [front](../docs/assets/morph-front.png) and [detail](../docs/assets/morph-detail.png) views come from the **Product | front** and **Product | rail and glass** cameras. Their resolutions are 1440 × 1000 and 1440 × 640. Both use Cycles at 36 samples with denoising.

## Production rigs

The UI doesn't use a flattened product screenshot. The [45 native PNG layers](../src/ui/assets/blender/) come from these independently editable studios:

| Scene | What to edit |
| --- | --- |
| [Cabinet](rigs/cabinet.blend) | Both chassis sizes, control rail, enamel mark and About plate. The compact chassis is modeled separately, not downscaled from the large one. |
| [Keycaps](rigs/keycaps.blend) | Molded legends, key travel and disabled/selected states. Each collection is named for its sprite. The [layout](rigs/keycap-layout.json) stores logical width, height and pose count. |
| [Encoders and indicators](rigs/encoders-and-indicators.blend) | Tilted Morph and Output shafts, fixed lighting and the three status lenses. An encoder sheet contains 81 poses in a 9 × 9 grid. |
| [Left CRT](rigs/crt-left.blend), [Right CRT](rigs/crt-right.blend) | Distinct modeled tubes, reflections and graticules. The left electrode also drives the 16-frame phosphor sheet. |

All six scenes open independently. Materials and lighting are procedural, the QenTerra mark is packed where used, and text uses Blender's built-in font. No external texture, font, HDRI, audio, library, or plug-in is required. The source graphics are project-owned; see [third-party notices](../THIRD_PARTY_NOTICES.md).

## Render

With Blender 5.3.1 on your path, run these commands from the repository root. On macOS, the Blender executable is also available at `/Applications/Blender.app/Contents/MacOS/Blender`.

```sh
blender -b --factory-startup --disable-autoexec --python-exit-code 1 \
  -P artwork/tools/render-artwork.py -- --output ./out/artwork morph-front morph-detail

blender -b --factory-startup --disable-autoexec --python-exit-code 1 \
  -P artwork/tools/render-artwork.py -- --output ./out/artwork cap-load-normal led-ready
```

Use `--list` after the final `--` to see every image name, or `--output ./out/full-artwork --all` for the whole set. FFmpeg must be on your path for the sprite sheets and glass composites; it only processes image pixels. Existing output images are never overwritten. For a new render, choose a fresh directory. Different Blender versions or render devices can produce small pixel differences.

To check the scene dependencies and confirm that the renderer covers every shipped sprite:

```sh
blender -b --factory-startup --disable-autoexec --python-exit-code 1 \
  -P artwork/tools/check-project.py
```
