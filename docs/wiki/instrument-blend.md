# Blend controls

On **Morph Instrument 1.1.0**, A and B make one playable result. Start with the seven chain icons closed: every trait follows the main **Morph** dial. Click a chain to set that trait independently. Turn an unlinked dial toward **A** or **B**; the other linked traits keep following Morph. Click the chain again to relink. Shift-drag for a fine change.

| Dial | What to listen for |
| --- | --- |
| **Pitch** | Which source supplies the tonal pitch movement, such as a steady note versus a bend. Source root assignments affect this comparison. |
| **Timbre** | How strong the harmonics are relative to one another: the same played note can be round or bright. |
| **Texture** | Noise and less periodic detail, such as bow scrape, breath or grain. |
| **Timing** | How events in the source recordings unfold through the note. This is separate from the amplitude envelope. |
| **Attack** | The character of the initial transient. Pick with this dial which source contributes the start of the sound. |
| **Dynamics** | How the reconstructed sound's level moves over the course of the recording. This is not the final Output gain. |
| **Blend** (under **Stereo Blend**) | Which source supplies the stereo image. Two centered mono inputs do not become wide just because this dial moves. |

For a pluck and a sustained chord, start with both sources at the same monitoring level. Leave **Timbre** halfway, turn **Attack** toward the pluck and compare a few identical MIDI notes. Then turn **Dynamics** toward the chord. This lets you compare the sound of the initial strike against the way the body decays without changing the note envelope as well.

## Align the two recordings

| Align | What happens when clips differ in length |
| --- | --- |
| **Stretch** | Maps each source's timeline into the blended duration. |
| **Loop** | Cycles source events where the shorter recording runs out. |
| **Free** | Lets each source run on its own clock. The shorter source can finish first. |

**Align** controls how A and B meet. **Playback** controls what one MIDI note does when you release its key. To sweep Morph over time or with velocity, see [Performance and WAV export](instrument-performance.md).
