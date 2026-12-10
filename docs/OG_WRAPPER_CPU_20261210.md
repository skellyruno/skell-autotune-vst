# OG Classic wrapper CPU audit — 2026-12-10

Baseline dbc0bd63a925e1743446c996df204623a8f7a3aa. The local-project workflow 48617058057 completed successfully; Windows workflow 48617058079 was still in progress at the last check. Reused the existing local source and pinned dependency cache from the previous development pass. Shared Library offline kit not found. Baseline ClassicEngine.h blob 0ed768426a7e095331f1975ae7ed7909fa931340 verified against GitHub. Active ResonanceFormantShift.h remains c693d556a25f7d975b45b313dea3e05193d0389d, byte-identical.

Remove a redundant full core parameter application at the start of every wrapper call (the same parameters were applied again before processing the first chunk). Refresh the scale mask and reference readback before block policy, then apply core parameters once per chunk, maintaining the absolute contour clock. Hoist dry ring capacity, latency and blend targets; replace the variable integer modulo with a bounded subtraction and wrap. No changes to the pitch detector, pitch shifter, formant algorithm, fixed latency, parameter IDs, graph state or approved UI.

Verification: GCC C++20 -O3, disconnected local CMake Classic Release CTest 5/5 passed in 22.21s. The exact-source comparison harness checked four sample rates (44100/48000/96000/192000), four block sizes (1/32/127/512), mono and stereo, eight automation stages including key, reference, humanize, flex, empty mask, bypass, manual correction, drawn curve and formant. All 32 configurations matched the baseline sample-for-sample, with identical pitch telemetry, capture frames and reported latency. Also verified equality for all 40 paired timing trials.

Timing: 0.5s synthetic input, block 32, five alternating-order repetitions, median summed wrapper processing time (microseconds):
|Rate|Channels|Baseline|Candidate|
|---|---|---:|---:|
|44100|1|6805.52|6994.77|
|44100|2|7279.96|7369.31|
|48000|1|6675.28|6798.23|
|48000|2|7378.02|7187.97|
|96000|1|12547.60|12391.00|
|96000|2|14166.50|14221.20|
|192000|1|29199.80|28973.50|
|192000|2|33085.30|32304.60|

An earlier five-repetition benchmark without alternating order gave gains in six of eight configurations, maximum 4.27%. The more rigorous run above is mixed; retain the exact redundant-work removal, not a claim of reliable total CPU improvement or deadline-miss elimination. Physical host performance remains unverified.

Two further formant candidates rejected: (1) subdivide high-rate FFT stages into 512-butterfly slices. Formant regression passed, but 192k audio differed due to coefficient publication timing; timings mixed. (2) precompute bit-reversal permutations during prepare. Exact synthetic output, but mixed callback timing including a 192k dual-mono negative-shift regression (median deadline misses 21 to 42). Neither candidate promoted. Preserve the existing engine. Extreme-rate performance remains a blocker.

Reproduce comparison from repository root after building Classic tests on Linux with the pinned sources:
```sh
mkdir -p /tmp/og-wrapper-ab
git show dbc0bd63a925e1743446c996df204623a8f7a3aa:Source/ClassicEngine.h | sed 's/class ClassicEngine {/class ClassicEngineReference {/' > /tmp/og-wrapper-ab/ClassicEngine.reference.h
g++ -std=c++20 -O3 -DNDEBUG -I /tmp/og-wrapper-ab -I Source -I build-classic/classic-generated -I third_party/classic experiments/classic_wrapper_compare.cpp build-classic/libskellytune_refinement.a -o /tmp/og-wrapper-ab/compare
/tmp/og-wrapper-ab/compare > /tmp/og-wrapper-ab/benchmark.csv
```

Synthetic only. Independent vocal listening, reference recordings, physical FL Studio and refreshed Windows build/visual verification remain outstanding. No merge or release.
