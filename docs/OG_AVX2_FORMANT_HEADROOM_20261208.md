# OG — high-rate refinement and extreme formant safety

Base 6a131c5fbfa35d66db0ebde5a998fd0144cb2431 passed Windows native editor, Pluginval level 5, packaging and offline/Classic regressions (run 47961654538). Recovered its six pinned source archives and verified all manifest SHA-256 values. Quick4 recovery kit SHA256 e06e571c43853925a516e2b6220db59e0a99ebe4e343d4bb24c49bf26750a533, ten internal checksums passed.

## CPU
Instrumented existing core locally: at 192 kHz/110 Hz, mean analysis work ~64.4 us full-rate refinement versus 7.6 us coarse correlation, four synchronized instances exceed 32-frame budget. Contiguous-only SSE2 and 8-lag SSE2 candidates rejected for mixed tails/misses. Optional AVX2 kernel evaluates 16/8 independent lags in order-preserving double lanes; splits circular reads into contiguous chunks, keeps scalar/SSE2 tail. Compile AVX2 in separate object, disable FMA contraction, select once at prepare only if CPU/OS support; disabled option and unsupported platforms retain baseline, Apple excluded from new specialization. Only D>=8 uses wide path. No allocation, new transport or detector threshold changes. Source generated SHA256 c3741abf4c3db05d73ec6a9f35da632c31887998ff20391bb4623df79e042086. Exact ring-score regression (random float ring, boundary/wrap, windows 1/63/512/4096, multiple lag spans, NSDF/YIN), exact 32-config Classic parity, both normal and disabled builds CTest 4/4. GCC 14, AMD EPYC 9V74, pinned CPU 2.

Four-core-only test, one second, 110 Hz harmonic true unequal stereo, 4 alternating A/B repetitions (median), mean/p99 ms and misses:
96k/32 .018016/.128451/1 -> .013557/.085782/0
96k/128 .072749/.186957/0 -> .054211/.119397/0
192k/32 .023058/.307327/366 -> .014703/.169551/80.5
192k/128 .092701/.364807/.5 -> .057746/.205416/0

Four exact ClassicEngine wrappers, 15 s, single A/B per config, G major retune fastest, same synthetic stereo signal, pinned CPU. At 192k:
neutral 32 p99 .323110 -> .180838 ms, misses 5671 -> 1652; 128 p99 .471370 -> .242460, misses 17 -> 1.
+12 32 p99 .365193 -> .208579, misses 5850 -> 5840; 128 p99 .535996 -> .421695, misses 55 -> 38. +12/128 p99.9 .771055 -> .955397 (worse). Same actual latency 38 samples. Earlier provisional harness used a shadowed older wrapper header; superseded by these exact-source results. Not full JUCE, not controlled native host comparison. Prior native 6a131c5 four processors 15s 192k/32 5619 misses, 192k/128 8, 48k both tested blocks zero. Remaining priority active extreme formant and low-frequency analysis tails.

## Formant
Full private Nobody (30.06 s) and Overtime (13.19 s), 44.1k, 127 block, both G/A major, +12 and neutral; four neutral outputs byte-identical. Earlier 12s-only assessment missed full Nobody +12 overshoots (stage peak 1.2099; complete ClassicEngine 1.3149 G, 1.2776 A). Larger gain recovery variants failed historical formant-strength gate or worsened overshoot. Conservative +6..+12 spectral cap 1.9 -> 1.83 lowers excessive boost and improves energy under existing FIR norm bound. Stereo-linked instantaneous peak protection only when extreme positive coefficient is active, threshold .97, 25 ms release, no lookahead. It can alter transient envelope; warranted by reproduced overshoot, not a general mastering limiter or guaranteed true-peak limiter. Nonpositive and <=+6 static stage outputs byte-identical across both complete recordings; neutral remains exact including return from hot onset. Existing gates retained. New synthetic hot onset fails old 44.1k source and passes candidate at 44.1/48/96/192k. Full wrapper RMS relative to dry / sample peak / estimated 4x true peak:
Nobody G -4.653 -> -4.408 dB, 1.3149 -> .9700, 1.3163 -> .9922
Nobody A -4.462 -> -4.272 dB, 1.2776 -> .9700, 1.2784 -> .9870
Overtime G -3.030 -> -2.756 dB, .9057 -> .9100, .9063 -> .9106
Overtime A -3.113 -> -2.831 dB, .7881 -> .7881, .7897 -> .7897
Independent FFT-normalized autocorrelation on shared reliable voiced frames, against tuned neutral reference: P90 absolute cents Nobody G 15.61 -> 14.90, A 14.86 -> 14.05; Overtime G 15.10 ->14.12, A 15.74 ->14.91. Candidate vs old P90 .42-.49 cents; measured voiced coverage improved slightly. Not subjective listening or independent new third singer. Stage full-recording +12 Nobody RMS -4.658 -> -4.404, 4x peak 1.2106 -> .9914; Overtime -3.066 -> -2.799. Neutral +6 static and negative values preserved. Private recordings/renders not committed. No changed UI, state, controls, latency or parameters. Windows AVX2 compile/dispatch, pluginval, full JUCE multi-instance, intersample headroom across arbitrary sources and FL Studio remain unverified for this commit. Do not merge.
