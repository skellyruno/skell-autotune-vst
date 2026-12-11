# SkellyTune development and release gates

## Source of truth

- Standalone SkellyTune, not Playground or Mini. Active draft PR #10, branch `fix/skellytune-og-trusted-motion-20261122`. Default branch remains protected until verified consolidation.
- Active DSP: `Source/ClassicEngine.h`, exact recovered Snap source via `cmake/SkellyClassic.cmake` and `scripts/recover_classic.py`. Native-minimum sample delay is reported, not an artificial zero. `AutoTuneEngine.h` and `MetaTune25Engine.h` are retained for historical regression/reference, not active tuning engines.
- UI: `PluginEditor`, `HumHouseLookAndFeel`, `DialSurface`, `SkeletonOrb`, `PitchGraphView`; unchanged geometry and plugin identity. Steel remains the default; alternate skins change panel, dial, key, trim, orb and graph materials. Canonical green note/parameter feedback and owner emblem remain common.
- New wide formant path: LPC-based envelope relocation, regularized minimum-phase FIR, no added fixed transport delay. The old ±4 parameter and wide parameter IDs/ranges remain intact. A saved nonzero wide-formant value intentionally produces a different sound. Neutral stays exact. Real-vocal listening and automation/CPU tests remain mandatory.
- Graph: processor-owned bounded pitch telemetry (15 ms buckets, 16384 slots, approximately 246 seconds of noncolliding capture), including while the UI is closed. Replaying a bucket replaces its data. Hold freezes the view, not capture. Note edits are separate and saved; captured pitch history is in-memory only, cleared on state restore, and may be overwritten when bucket addresses wrap. Per-note formant, drift/variation retention, drawn curves and vibrato are saved separately. No recorded vocal audio, ARA or timing resynthesis. Live correction has the native ±6-semitone safety guard and 192 saved edit slots. Older builds can read only their original 48 or 96 slots; do not downgrade a project beyond the destination build’s capacity.

## Build and verify

Windows, Visual Studio C++ tools and CMake:

```sh
cmake -S . -B build -A x64
cmake --build build --config Release --target HumHouseVocalTune_VST3 --parallel 2
```

The CI workflow bakes and verifies artwork, builds the active VST3, captures the actual editor, runs pluginval strictness 5 and validates package identity. Commercial release and corresponding-source checks remain separate. Do not publish private vocal recordings or credentials.

Portable active-engine regressions (no JUCE):

```sh
cmake -S . -B build-classic -DSKELLYTUNE_CLASSIC_TESTS_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-classic --parallel 2
ctest --test-dir build-classic --output-on-failure
```

Legacy offline regressions remain available with `SKELLYTUNE_DSP_TESTS_ONLY=ON`; the optional historical MetaTune tests use `SKELLYTUNE_META25_TESTS_ONLY=ON` and require their original pinned dependencies. Do not silently change a test to hide a regression. Private vocal fixtures must be supplied locally.

Use `python -m unittest discover -s tests -p "test_*.py" -v` for packaging/workflow contracts.

## Actual UI capture

Use the exact pinned cache from the Quick4 workflow and the existing local cache. See [Quick4 offline instructions](QUICK4_LOCAL_OFFLINE_20261204.md) and [native QA](QUICK4_UI_RELEASE_QA.md). Build actual editor, capture four sizes/themes, inspect each, correct defects and recapture. Local source-linked editor QA is not a Windows hosted VST3 test.

## Release criteria

1. Exact source identity, no automation/parameter ID regressions, neutral DSP parity, fixed latency.
2. Real dry-vocal A/B and objective pitch/formant/peak measurements, including rapid automation and sustained multi-instance performance.
3. Windows VST3/package/pluginval passes, real FL Studio editor interaction and save/reopen, long playback, close/reopen and PDC.
4. Maintain corresponding source and third-party notices; resolve commercial licensing, EULA and publisher identity before release. No unverified merge or release.

Previous milestones: [Classic and graph foundation](CLASSIC_GRAPH_MILESTONE_20261206.md), [graph transactions](GRAPH_EDIT_MILESTONE_20261207.md), [historical archive](HISTORY.md).
