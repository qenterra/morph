# Interface scene

Open `morph-interface.blend` in Blender 5.3.1. The editable cabinet, controls, glass, studio lighting and lettering form the physical design used to render the plug-in artwork. The project logo is packed into the scene. The materials are procedural, the text uses Blender’s built-in typeface, and no linked libraries, external textures, or font files are needed.

The two documentation images show the empty instrument, not an audio host session. The audio waveforms are drawn by the running plug-in and are intentionally absent here.

| Camera | PNG output | View |
| --- | --- | --- |
| Product \| front | 1440 × 1000 | Both inputs, both outputs and the control rail |
| Product \| rail and glass | 1440 × 640 | Left optical stack, guide switches and Morph encoder |

The front camera and its resolution are selected when the file opens. To reproduce a view, select the camera under Scene Properties, set the indicated resolution at 100%, then use **Render → Render Image**. The scene uses Cycles with 36 samples and denoising. Save the render as an RGB PNG.
