# Repository consolidation — 2026-12-07

Baseline: `8532f44ebcf4d37f66b2b047ea12056609e45ad2`, verified Windows engineering preview. Current draft PR #10 remains the sole active development path. No default-branch update or branch deletion is performed by this cleanup.

## Branch review (13 refs at audit)

| Branch | Unique commits relative to baseline | Decision |
|---|---:|---|
| fix/skellytune-og-trusted-motion-20261122 | 0 | Active draft PR |
| devin/1778052783-initial-plugin | 0 | Existing default; retain until verified promotion |
| codex/compact-live-editor | 0 | Ancestor; retirement candidate |
| codex/skellytune-current-beta | 0 | Ancestor; retirement candidate |
| fix/skellytune-dsp-regressions-combined-20261120 | 0 | Ancestor; retirement candidate |
| fix/skellytune-release-ci-guard-20261119 | 0 | Ancestor; retirement candidate |
| codex/skellytune-low-latency | 4 | Historical DSP/host validation; preserve |
| feat/hubless-skellkey-tuning-20261111 | 6 | Historical IPC integration; preserve |
| feature/quick4-rollout-20261202 | 1 | QA configuration; preserve |
| fix/canonical-skellcore-reference | 1 | Historical dependency URL; preserve |
| fix/public-vst3-artifacts-20261120 | 3 | Historical artifact policies/DSP; preserve |
| fix/skellytune-dsp-regressions-20261120 | 1 | Historical DSP regression; preserve |
| release/skellytune-vst3-package-integrity-20261119 | 2 | Historical release policy; preserve |

Compared divergent commit subjects and changed paths; no blind merges or assumptions of equivalent behavior. Retired-engine tests, authoring assets, licenses and source recovery remain available. Public release gate stays intact.

## Working tree cleanup

39 superseded development journals replaced by the current README, development guide and linked history index. Three unreferenced artwork headers removed; unused rack artwork dependency removed from native build, cache preparation and corresponding-source packaging. Old source caches containing the rack entry remain readable. Verify exact package source, plugin IDs, graph state, neutral audio and native latency before promotion.
