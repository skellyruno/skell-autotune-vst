# SkellyTune

**Skelly Audios · Real-time vocal pitch correction · Windows x64 VST3**

SkellyTune is a dedicated, low-latency vocal tuner powered by the Classic engine from SkellyTune Playground. It pairs a hardware-inspired automatic tuner with a DAW-synchronized pitch graph.

## Features

- Classic pitch correction at its native minimum delay (10 samples at 48 kHz, approximately 0.208 ms).
- Retune, Humanize, selectable voice range, key, scale and an editable piano note mask.
- Independent formant-envelope shifting from −12 to +12 semitones, with neutral at zero.
- A4 reference: drag vertically, double-click to reset, or right-click for exact entry.
- Four hardware material themes; click the Skelly emblem to cycle. Steel is the default. Reduced motion is available in Settings.
- Settings → Graph: captured pitch, target, estimated correction and host-time note edits, with split/join, undo/redo, zoom and navigation.
- Windows SkellKey same-session key/scale/A4 integration, without requiring a separate Hub.

## Engineering previews

See [the active development PR](https://github.com/skellyruno/skell-autotune-vst/pull/10) and its verified Windows workflow artifacts. Extract the engineering ZIP and install the `SkellyTune.vst3` bundle in your VST3 directory, then rescan your DAW. Preserve a known-good build before replacing it.

**Status:** Engineering preview. Commercial distribution approval and physical DAW validation are separate from CI. The graph stores pitch telemetry and note edits, not recorded audio; it is not an ARA editor. See [development and release notes](docs/DEVELOPMENT.md).

## Development

Requires C++20, CMake, Python 3, and pinned JUCE 8.0.4. See [build, test and Quick4 instructions](docs/DEVELOPMENT.md), [artwork authoring](docs/BLENDER_ARTWORK.md) and [historical engineering archive](docs/HISTORY.md). The exact Classic source recovery and notices are documented in [third_party/classic/PROVENANCE.md](third_party/classic/PROVENANCE.md).
