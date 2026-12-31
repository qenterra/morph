# Morph 1.1 artwork

Open [morph-precision-deck.blend](morph-precision-deck.blend) in Blender 5.3.1 to edit the instrument. The model contains the two source CRTs, the centered result CRT, seven blend controls and the 37-key piano. The fixed panel legends are geometry. Waveforms, preset names, the envelope and the other interactive elements come from the plug-in, so the editable cabinet is not a screenshot of a running patch.

## Working in the scene

- Press `Numpad 0` for the front camera. It is registered to the editor’s 900 × 908 layout and renders at 1800 × 1816 pixels. Switch to the `Player view | cabinet and levers` camera to inspect the depth.
- The glass, trays, metalwork, bezels and piano action are editable meshes and collections. Scrub frames 1–12 to see the keys move. Each encoder shaft has a **position** custom property from 0 to 1.
- The QenTerra badge is packed, the static lettering uses Blender’s built-in font, and the materials are procedural. The scene does not require an external texture library, audio files, or a running copy of Morph.

To render the front view from the repository root without enabling embedded scripts:

```sh
blender -b artwork/instrument/morph-precision-deck.blend --disable-autoexec \
  -o //../../out/artwork/morph-front- -F PNG -f 1
```

For the older two-output design, see the [Morph 1.0 artwork](../readme.md).
