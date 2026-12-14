# BassFix XL

The bigger BassFix: a pitch-aware bass fixer that evens out every note of a bass line. Low notes stop booming, high notes get their body back, and the bass stays audible on small speakers.

Put it right after your bass synth. It reads the MIDI notes the track plays (exact pitch), or listens to the audio if there is no MIDI.

## Sections

Each section has its own ON/OFF switch so you can hear it alone.

| Section | What it does |
|---|---|
| **Quick** | The two static bands from BassFix: *Boom Below / Boom Cut* cuts the fundamental on low notes, *Body Above / Body Boost* adds it on high notes. Off by default. |
| **Level** | The dynamic engine. For each note it measures the fundamental against the rest of the bass and cuts or boosts it toward a target. **Follow** works live. **Learned** uses what LEARN measured, which is steadier. *Max Boost / Max Cut* limit it, *Gate* stops it boosting tails and silence, *Speed* sets how fast it moves (boosts move half as fast as cuts, so nothing pumps), *Focus* sets the bell width. |
| **Draw** | Draw your own target on the keyboard display (for example "+3 dB from G1 up"). Left-drag draws, right-drag erases, double-click clears. It adds to Follow and Learned. |
| **Sub Layer** | Adds a clean sine or triangle 1 or 2 octaves below, only on higher notes. It fades in above *Above* over *Fade* semitones, never plays below *Lowest*, follows the bass dynamics and is always mono. |
| **Harmonics** | Adds exact 2nd to 5th harmonics of each note, locked to the real fundamental, so phones and laptops hear the bass. *Warm/Bright* chooses which harmonics, *Low Focus* puts more on low notes. |
| **Grit** | Real saturation on the whole bass (*Drive*, *Warmth* for even harmonics, *Mix*). Oversampling Off/2x/4x/8x, with separate settings for live playback and rendering. Off by default. |
| **Output** | Mix, Output, *Mono Below*, *Auto Gain* (matches output loudness to input), *Lookahead* (50 ms, compensated by REAPER), *Delta* (hear only what changes). |

**LEARN:** press LEARN, play the song or loop the bass part, then press STOP LEARN. Level switches to Learned on its own. CLEAR forgets the learned notes or the drawn curve.

**Pitch source:** *Auto* uses MIDI when notes arrive and listens to the audio otherwise. *Bend* should match your synth's pitch-bend range.

**Theme:** Midnight, Silver and Cobalt skins, plus brightness, accent, tint and tint strength. A theme picked here changes all Ireground plugins that have the new theme file.

**Presets:** SAVE and LOAD open the usual Save As and Open windows (.bfxl files).

The latency is constant: 50 ms of lookahead plus the 8x oversampling filter, whatever is switched on, so live playback and renders line up.

## Build
GitHub Actions builds it on every push (Actions tab → latest run → *BassFixXL-VST3-Windows*). Copy `BassFix XL.vst3` to `C:\Program Files\Common Files\VST3`. PluginUpdater also finds it through the "latest" release.
