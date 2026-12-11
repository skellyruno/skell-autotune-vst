# OG Humanize maximum-setting stability

Baseline b14bfe83ac9db960a44ba38b32521f6b0ea75872 passed Windows workflow 47976560819. Recovered the corresponding source archive from artifact 16130923049 (merge checkout 7621a2e94350992012c0f52a7fde7049ec7d821e). All six manifest SHA256 values and nested Windows zip checksum matched. Latest Quick4 kit SHA256 e06e571c43853925a516e2b6220db59e0a99ebe4e343d4bb24c49bf26750a533, ten internal checksums verified. Reuse pinned dependencies. All four modified code blob hashes matched the locally compiled source.

## Reproduced issue and fix

The old wrapper updated sustained note age at arbitrary host/subblock boundaries and reset it immediately when target or confidence changed. At Humanize 100 this could remove up to 18 cents of deadband in one control update and change the audio depending on block partitioning. The underlying humanize law (0–18 cents, 100–500 ms sustain ramp, max 1.65x base retune time) had not changed. Fastest retune = engine 0 ms, host normalized retune 1. Do not confuse the two.

Move envelope to fixed detector hop, using actual confidence/target. Hold established sustain during up to 40 ms of low confidence, then reset age. Slew deadband at at most 720 cents/sec (25 ms from 18 to zero), including true note transitions and humanize automation. Maintain original sustain ramp and maximum, and base retune multiplier with glide added separately. Use previous envelope for detector lead and current envelope for correction smoother. Manual graph targets bypass sustained Humanize as before. Raw core humanize parameter remains supported for exact legacy-core comparison. No new parameter IDs, state schema, UI, formant, graph or fixed transport delay changes. This is a pitch-control transition improvement, not a guarantee of removing all splice/voicing artifacts. At fastest retune, multiplier times zero stays zero; deadband still acts.

## Full-vocal checks

Complete private Nobody (30.06 s) and Overtime (13.19 s), left channels, 44.1k, G/A major, 127 frames, max Humanize, 0 ms retune. Max absolute deadband change between readouts and count of negative changes exceeding six cents:
Nobody G 13.103 -> 2.108 c, 4 -> 0
Nobody A 18.000 -> 3.918 c, 9 -> 0
Overtime G 16.827 -> 3.126 c, 5 -> 0
Overtime A 15.202 -> 1.959 c, 5 -> 0.
Also tested 20 ms retune: respectively 5/8/5/5 drops -> zero. 32 vs 127 frame audio RMS difference on fastest retune before .0167343/.00243869/.00828366/.00286000, after exactly zero (byte-identical float samples). G major 100 ms also sample-identical at 32/127/512 with new code. Synthetic 70 ms dropout and note transition at 100 ms: max deadband drop 18 -> <=3.919 c at 127-frame readout. All eight humanize-zero full-vocal A/G 0/100 ms comparisons old vs new sample-identical. Sample peaks safe in these tests; no subjective listening, independent true-peak audit or true-stereo real vocal A/B claimed. Private audio and telemetry not committed.

## Regression

CMake active Classic release build, CTest 4/4 passed (14.35 sec, no build warnings). Exact existing reference parity retained; expanded synthetic 3-second pitch modulation/dropout/step at 44.1/48/96/192k, 0/20/100 ms retune, all 32/127/512-frame outputs sample-identical, bounded per-hop envelope, unchanged 9/10/19/38 sample latency. Confidence dropout and automation release unit assertions passed. Generated core SHA256 2001ce1fb6ab38fa49d7911869515ffccf076d3065bba206cece659a55748659. New Windows compilation, pluginval, multi-instance CPU measurements and physical FL Studio listening still needed. Graph roadmap (multi-selection, waveform telemetry, curve editing) unchanged. No merge.
