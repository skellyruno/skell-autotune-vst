# OG Humanize expression regression and 192 kHz stereo formant optimization

Baseline ef6eaac5348d8a1b1ed5d92aecdb290790ddcaa1. Both previous GitHub workflows 48682128880 and 48682128864 completed successfully. Shared Quick4/QA Library kits not found by title search; reused the existing local disconnected Classic build and dependency cache. Verified baseline Git blob identities of ClassicEngine.h, ResonanceFormantShift.h, HumanizeEnvelope.h and CMakeLists.txt against GitHub. No low-note detection or UI changes.

## Formant CPU

During a crossfade between two nonidentity FIR banks, load the same stereo input history once and calculate both dot products in the same SSE2 loop. Preserve independent accumulation order, the original reduction tree, scalar tail, bank design, crossfade schedule, protection and neutral paths. Non-SSE2 falls back to two original dotStereo calls. Enable only at 192 kHz: at 48/96 kHz the preliminary unrestricted candidate had mixed p99/deadline results, so those rates retain the original convolution. No new latency, allocations or locks.

Paired local GCC -O3 isolated stage benchmark, four instances, one second synthetic variable-pitch true stereo, 32-frame blocks, five alternating-order trials per shift. At 192 kHz, all sample arrays compared equal across ten paired trials. Median summed processing time (ms): -12 semitones 116.154 to 105.773; +12 semitones 115.449 to 104.588. Median callback p99 (microseconds): -12 38.228 to 34.502; +12 38.327 to 35.043. Aggregate wall-clock deadline misses over five trials: -12 14 to 13; +12 12 to 7. These are isolated formant-stage timings, not complete plugin CPU or DAW evidence; scheduler variation remains. The original 96 kHz trial used the broader gate before narrowing to 192 kHz; its timing is not a final-candidate measurement. Reproduce with the checked-in harness:
```sh
mkdir -p /tmp/og-formant-ab
git show ef6eaac5348d8a1b1ed5d92aecdb290790ddcaa1:Source/ResonanceFormantShift.h | sed 's/class ResonanceFormantShift {/class ResonanceFormantReference {/' > /tmp/og-formant-ab/Formant.reference.h
cp Source/ResonanceFormantShift.h /tmp/og-formant-ab/Formant.candidate.h
g++ -std=c++20 -O3 -I /tmp/og-formant-ab experiments/formant_crossfade_compare.cpp -o /tmp/og-formant-ab/compare
/tmp/og-formant-ab/compare
```

## Humanize

New actual-output regression uses a two-second synthetic 220Hz harmonic signal with 15-cent offset and 35-cent 5Hz vibrato. Independent positive zero-crossing periods estimate output center and 5Hz movement. At 48k/0ms retune, Humanize 0/50/100 percent measured vibrato amplitude 3.83/6.93/16.40 cents and mean offset .055/2.356/4.911 cents. At 20ms retune: 13.81/18.72/24.86 cents. All four rates and two retune settings pass monotonic vibrato preservation, decreasing RMS correction, bounded center, finite measurements and unchanged native PDC. Existing HumanizeEnvelope.h is unchanged. Synthetic measurements are not a listening verdict and do not demonstrate improved naturalness.

Local CMake Release build and CTest final candidate 8/8 passed (13.72s, two parallel tests), including existing formant, Classic parity, graph, timing, low-register and new Humanize expression tests. Exact modified source Git hashes verified. No new native Windows build or physical FL Studio verification. Independent real vocals, formant breath/naturalness improvements and sustained high-rate deadline stability remain outstanding. No production merge.
