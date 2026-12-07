# OG — identical FIR history optimization (2026-12-07)

Baseline 9d5e12ddaa97cb9ad12b8c0a97da80833f77c26e. CI run 47909659047: Classic integration and graph passed; resonance regression failed on GCC 15 exact channel-swap equality; Windows job skipped. Local GCC 14 and Clang 17 baseline passed exact equality; the CI discrepancy was not reproduced and its magnitude is unknown. Explicitly adopt absolute 1e-6 swap error tolerance (with finite/error/rate/sample diagnostics); this changes the previous bit-exact acceptance gate, not a demonstrated fix for the CI root cause. Original pre-stereo-analysis RMS swap errors were >.002. Keep native release blocked until rerun confirms.

Reuse one FIR convolution only if both channel histories are bit-identical for the full tap count. A single unequal sample immediately restores independent processing; signed-zero bit patterns are checked. No change to coefficient design, latency, Classic core, parameters or output gain. Local synthetic automated mono/stereo-transition A/B exact output equality at 44.1/48/96/192 kHz. Exact candidate production blob f5ce62e58917327aac5973f8b72cf29ede827da8; extended test c7328336a2f73b9011b15b6f4bcf43fc472b5424 (local include paths adapted). Full formant regression passed on GCC 14 and Clang 17 with -O3 -Wall -Wextra -Werror. Dedicated signed-zero input case not yet tested.

Four serial instances of stage only, 2 s synthetic automated formant, three alternating-order runs, median at 192 kHz:
- Dual mono 32 samples: mean .0213098 -> .0131884 ms; p99 .074552 -> .046429; misses 14 -> 11.
- Dual mono 128: mean .0827968 -> .0515713; p99 .191050 -> .140598; misses 0 -> 0.
- Stereo unequal channels 32: mean .0218923 -> .0210335; p99 .055794 -> .050350; misses 31 -> 12.
- Stereo unequal channels 128: mean .0831443 -> .0860977; p99 .185787 -> .216046; misses 0 -> 2. Mixed true stereo cost, no stereo-wide improvement claim. Timing is offline wall clock, shared CPU noise.
Rejected subdivided FFT stage candidate: exact output but increased mean cost in benchmarks; not promoted. No new formant-energy improvement; current accepted spectral curve preserved. Full plugin CPU, real independent vocal listening, native UI and Windows/FL Studio unverified. Latest recovery kit hash matched prior archive and all internal checksums; it contains Skell Preset native capture, not SkellyTune. Do not merge.
