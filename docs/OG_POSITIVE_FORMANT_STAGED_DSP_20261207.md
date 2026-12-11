# OG positive formant recovery and staged high-rate design

Baseline 1b77f43fbaea5971a68867ec9ec6d4c902e02e16. No Classic core, GUI, APVTS identity or host PDC changes.

## Audio quality
Only shifts above +6 semitones gradually engage the low-harmonic gain floor and bounded spectral compensation. FIR norm cap and complete-filter crossfade remain; no limiter. 21 tested spectral curves, including rejected above-full-scale and insufficient-brightness candidates. Selected production blob 1e9936fad42b5fefdd39cecc9975141906ca0f4b. At 44.1 kHz two private 12-second dual-mono excerpts, stage-only A/B, independent YIN-style 46 ms analysis:
- Nobody +12: RMS relative to dry -7.50 -> -5.65 dB; source-voiced output coverage 93.5 -> 94.8%; median absolute cents 1.46 -> 1.35, P90 7.22 -> 6.62; peak .381 -> .489.
- Overtime +12: RMS -4.70 -> -2.98 dB; coverage 88.4 -> 91.9%; median 3.25 -> 3.47 cents, P90 15.00 -> 14.92; peak .733 -> .954.
- -12/-6/0/+6 exact output parity on both excerpts. At +9 results are mixed: Overtime RMS -4.85 -> -4.03, P90 13.64 -> 13.11; Nobody RMS -7.13 -> -6.25, P90 6.86 -> 7.03. Positive formant spectral centroid is lower than old stage; not a perceptual naturalness claim. No private audio committed.

## CPU
At rates above 48 kHz, coefficient design snapshots the analysis window and runs bounded autocorrelation, bin, FFT and exponentiation phases on the decimated clock. Target changes during an update are picked up at the next analysis; neutral cancels pending work. Added fixed scratch memory and coefficient-update control delay, no audio transport latency. At <=48 kHz the same algorithm executes synchronously.

Four in-phase instances of the formant stage alone, 3 s synthetic vowel, +6..+12 automated, optimized C++20, 3 repetitions. Median p99 and p99.9 in ms, median deadline misses:
- 96 kHz / 32: p99 .259010 -> .054563, p99.9 .379846 -> .136016, misses 17 -> 2.
- 192 kHz / 32: p99 .104671 -> .069797, p99.9 .589443 -> .238308, misses 142 -> 26.
- 192 kHz / 128: p99 .575742 -> .215980, p99.9 .870638 -> .556505, misses 15 -> 3.
- 96 kHz / 512: p99 .575953 -> .586845, slower; mean time also slightly higher. Worst-case outliers remain, especially high-rate 32 sample buffers. These are offline wall-clock timings, not physical host measurements.

## Tests
Exact candidate and extended regression blob 7e08baa2b53f9ac6e1f53846c94f8b41ae5e043c compiled with GCC C++20 -O3 -Wall -Wextra -Werror. Existing formant direction, previous WideFormant strength, finite/stereo, pitch periodicity, automation/silence and neutral gates pass at 44.1/48/96/192 kHz. New positive RMS floor >=45% of neutral passes; baseline fails. Three cancellation/restart phases per rate pass exact neutral and fresh activation. Full Classic integration, Windows/FL Studio, native UI, independent listening and long-duration whole-plugin CPU remain unverified. Keep draft.
