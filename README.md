# Bron Tune

Vocal pitch correction plugin (VST3, plus AU on macOS). JUCE 9 / C++17.

## Build it on GitHub

1. Make a new repository and upload **everything in this folder**, including the hidden
   `.github` folder (that is what starts the build).
2. Open the **Actions** tab and wait for "Build Bron Tune" to finish.
3. Open the finished run and download **BronTune-Windows** (or macOS).

If there is no workflow in the Actions tab, `.github` did not upload. Use "Add file > Create new
file", name it `.github/workflows/build.yml`, and paste that file's contents in.

## Install in FL Studio (Windows)

1. Copy the `Bron Tune.vst3` folder into `C:\Program Files\Common Files\VST3\`.
2. FL Studio: Options > Manage plugins > Find installed plugins.
3. Add **Bron Tune** to your vocal mixer track.

macOS: copy to `~/Library/Audio/Plug-Ins/VST3/`. The build is not signed, so you may need
`xattr -dr com.apple.quarantine "$HOME/Library/Audio/Plug-Ins/VST3/Bron Tune.vst3"`.

## Quick start: the hard-tune sound

Preset **Underground Hard Tune**, set Key and Scale to your beat, Retune Speed 0.

**Recording live?** Set Mode to **Low Latency** and pick your Voice Range. At 48 kHz:

| Voice Range lowest note | High Quality | Low Latency |
|---|---|---|
| Auto (65 Hz) | 38.5 ms | 19.2 ms |
| Tenor (110 Hz) | 22.7 ms | 11.4 ms |
| Soprano (220 Hz) | 11.4 ms | 5.7 ms |

Add your audio buffer on top of that. It is not zero latency.

**MIDI:** set Target to a MIDI mode and send notes to the plugin (in FL Studio, give the plugin
wrapper a MIDI input port and set a MIDI Out channel to the same port).

## What has and has not been verified

Verified: engine and plugin tests pass, and the VST3 compiles, on Linux with synthetic vowels
and tones. **Not verified:** real vocal recordings, listening by ear, the Windows/macOS builds
(your first GitHub run is the first one), and FL Studio itself.

Judge the sound on your own takes. The command line tool `bron_render` runs the same engine:

    bron_render in.wav out.wav --key F# --scale minor --retune 0

Known limits:
- One voice at a time. Feed it a dry, solo vocal (put reverb and delay after it).
- The shifter is pitch-synchronous overlap-add. Large shifts, very high notes, vocal fry and
  rasp are where artifacts are most likely.
- A slow slide between close notes can reach the new target about 50 ms late.
- "Vibrato Amount" and "Vibrato Preservation" from the spec are one control (Own Vibrato),
  because two would have done the same thing. There is no neural network in here.
- Changing Mode or Voice Range changes latency and restarts the buffers; do not automate them.

## Layout

    Source/dsp/      engine, no JUCE needed
    Source/plugin/   parameters, presets, interface
    tests/           engine and plugin tests
    tools/           bron_render

JUCE has its own licence (AGPLv3 or a JUCE licence). Check it before you sell or share builds.
