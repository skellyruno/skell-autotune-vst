# Graph editing reliability milestone — 2026-12-07

Baseline: `ae8e1c061fb71a0fbe941d234d6df0f6994ab26c` (Classic minimum latency). Preserve the exact recovered Classic DSP, Humanize law, formant stage, orb artwork, plugin identity and all parameters. No private recordings added.

## Changes

- Transactional 48-record edit store: new edits replace only the overlapping time interval and preserve unaffected tails. Reject capacity overflow rather than silently evicting the oldest edit. Legacy overlapping projects restore original precedence.
- Fixed-size 32-step undo/redo history; erase, split (minimum 30 ms per part), and join adjacent saved edits at identical pitch. No audio capture or resynthesis. Joining across overlapping legacy records is rejected to preserve their priority.
- Audio callback reads one complete generation-checked snapshot per host block, using lock-free atomics. It keeps the last complete snapshot if a write is in progress. No allocation or lock in this read path. Fractional host timestamps avoid rounding the playhead before calculating edit boundaries. Persisted note edits still use millisecond boundaries and existing GRAPH_EDITS state schema.
- Graph note segmentation uses confirmed pitch transitions, hysteresis and short confidence-dropout bridging, with real gaps preserved. Ctrl-wheel zooms time from 1–30 seconds, Shift-wheel pans time, wheel pans pitch. Redo button, right-click saved-edit tools and explicit operation feedback. Only saved graph edits are split/joined; this is not an audio clip editor.

## Verification

- Local exact-source Classic and graph regression targets pass. Graph regression covers overlap/tails, fractional sample boundary, no eviction, undo/redo, split/join, legacy restore, 10,000 concurrent state publications, and synthetic note segmentation with a pitch outlier and dropout.
- Previous exact baseline Windows workflow 47736071895 succeeded (DSP, Windows build, pluginval); it is not evidence of the new revision.
- Native editor and physical FL Studio validation are separate gates. Existing 48 edit capacity, bounded Classic manual note range, editor-open-only capture history, transport dependence, and absence of per-note drift/modulation/formant and timing tools remain limitations. No changes to Classic or Humanize sound were made in this pass.
