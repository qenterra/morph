# Performance and WAV export

These controls belong to **Morph Instrument 1.1.0**. Play the lower keyboard for a quick check, or send MIDI notes and sustain pedal from an instrument track.

## Shape the note

Choose **Envelope** on the result display and drag the points. **Attack** is the rise, **Hold** keeps the peak, **Decay** brings it down to **Sustain** and **Release** fades from the current level. Sustain is a level, not a length of time. Select **Wave** to see the result waveform again.

| Playback | Behavior |
| --- | --- |
| **Gate** | Releasing the key starts the release. A source may finish before you lift the key. |
| **One-shot** | Plays the source out even if you lift the key early. |
| **Sustain loop** | Repeats the sustain region while the note is held. |

Use **Mono** for a single line with optional glide; **Poly** plays up to 16 notes. **Performance** includes bend range and velocity sensitivity. **Poly Headroom** reserves level for overlapping notes; it is not a limiter. If the peak meter reads **OVER**, turn down **Output**.

## Move the blend while playing

Under **Morph Mod**, **Manual** puts the main dial in your hands. **Time** sweeps the blend over a played note, **Velocity** chooses a position from the strike, and **Note** maps the played MIDI note to a blend position. Adjust the range and curve to taste. Unlinked traits keep their own positions.

For a patch that gets brighter as you hit it harder, put the brighter source in B, leave Timbre linked and try **Velocity** with a limited morph range. Velocity-to-level is a separate control: turn it down while comparing to avoid mistaking a louder note for a brighter one.

## Render a note or a performance

Use **Export WAV** to choose a preview note, velocity and gate length. Audition it, then use **Save WAV**. The resulting stereo 48 kHz file includes the note's tail and reflects the instrument's **Output** setting. In-range exports use 24-bit PCM; over-range peaks are preserved in floating-point WAV.

Choose a destination other than either input recording. A confirmed export keeps the patch and note settings it was given: switching to another preset while it writes does not substitute the new sound.

The exported note is not a recording of your DAW performance. To capture a melody, chords, sustain-pedal changes or automation, bounce the instrument track in your DAW. To share the *playable* sound instead, [export a preset](instrument-presets.md).
