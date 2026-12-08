#!/usr/bin/env python3
"""Recover exactly the pinned Snap DSP header from its verified source overlay.
No UI assets, ZIP-installed plugins, or alternative/placeholder DSP are imported."""
import base64
import hashlib
import io
from pathlib import Path
import sys
import tarfile
import subprocess
import tempfile

def digest(data):
    return hashlib.sha256(data).hexdigest()

# Standalone-only, arithmetic-preserving SIMD refinement. The upstream
# audition and manual-target reference copies stay untouched.
def optimize_refinement(source: str) -> str:
    include = "#include <vector>"
    anchor = "                for (int L = lo; L <= hi; ++L) {"
    if source.count(include) != 1 or source.count(anchor) != 1:
        raise ValueError("Unexpected Classic SIMD refinement anchors")
    source = source.replace(include, include + "\n#if defined(__SSE2__) || defined(_M_X64)\n#include <emmintrin.h>\n#endif", 1)
    return source.replace(anchor, """                // Keep four independent lag accumulators in SIMD lanes; no
                // horizontal reduction across time, preserving each lag's sum.
                int L = lo;
#if defined(__SSE2__) || defined(_M_X64)
                for (; L + 3 <= hi; L += 4) {
                    __m128d ac0=_mm_setzero_pd(),ac1=ac0,m0=ac0,m1=ac0;
                    for (int i=0;i<Wf;++i) {
                        const auto ix=uint64_t(n-i), first=(ix-uint64_t(L+3))&mmask;
                        const __m128 samples=first+3<=mmask?_mm_loadu_ps(mono+first):_mm_set_ps(mono[(first+3)&mmask],mono[(first+2)&mmask],mono[(first+1)&mmask],mono[first]);
                        const __m128d b0=_mm_cvtps_pd(samples),b1=_mm_cvtps_pd(_mm_movehl_ps(samples,samples));
                        const double av=mono[ix&mmask];const __m128d a=_mm_set1_pd(av),aa=_mm_set1_pd(av*av);
                        ac0=_mm_add_pd(ac0,_mm_mul_pd(a,b0));ac1=_mm_add_pd(ac1,_mm_mul_pd(a,b1));
                        m0=_mm_add_pd(m0,_mm_add_pd(aa,_mm_mul_pd(b0,b0)));m1=_mm_add_pd(m1,_mm_add_pd(aa,_mm_mul_pd(b1,b1)));
                    }
                    alignas(16) double ac[4],m[4];_mm_store_pd(ac,ac0);_mm_store_pd(ac+2,ac1);_mm_store_pd(m,m0);_mm_store_pd(m+2,m1);
                    for(int k=0;k<4;++k){const int j=3-k;fnsdf_[size_t(L+k-lo)]=yin_?-(m[j]-2.0*ac[j]):(m[j]>1e-12?2.0*ac[j]/m[j]:0.0);}
                }
#endif
                for (; L <= hi; ++L) {""", 1)

# Optional wide-lane kernel, linked separately from the baseline CPU target.
def optimize_wide_refinement(source: str) -> str:
    patches = [
        ('#include <vector>', '#include <vector>\n#include "ClassicRefinementDispatch.h"'),
        ('        int L = lo;\n#if defined(__SSE2__)', '        int L = lo;\n                if(wideRefine_&&D_>=8)L=wideRefine_(mono,mmask,n,lo,hi,Wf,yin_,fnsdf_.data());\n#if defined(__SSE2__)'),
        ('    void allocateRefine() { fnsdf_.assign(size_t(2 * D_ + 8), 0.0); }', '    void allocateRefine() { fnsdf_.assign(size_t(2 * D_ + 8), 0.0); wideRefine_=skellytune::classic::selectRefinementKernel(); }'),
        ('    std::vector<float> dec_;', '    std::vector<float> dec_;\n    skellytune::classic::RefineKernel wideRefine_=nullptr;'),
    ]
    for before, after in patches:
        if source.count(before) != 1:
            raise ValueError("Unexpected optional wide-refinement anchor")
        source = source.replace(before, after, 1)
    return source

# Accelerate the coarse Classic correlation without changing summation order.
def optimize_coarse_search(source: str) -> str:
    anchor = '        for (int t = 1; t <= tmax + 1; ++t) {\n            double acf = 0.0;'
    if source.count(anchor) != 1:
        raise ValueError("Unexpected Classic coarse correlation anchor")
    return source.replace(anchor, """        int firstLag=1;
#if defined(__SSE2__) || defined(_M_X64)
        // Classic NSDF: four independent lags, each summed in its original order.
        if(!yin_){
            for(;firstLag+3<=tmax+1;firstLag+=4){
                __m128d a0=_mm_setzero_pd(),a1=a0;
                const int common=W-firstLag-3;int i=0;
                for(;i<common;++i){const auto x=_mm_set1_pd(w[i]);
                    a0=_mm_add_pd(a0,_mm_mul_pd(x,_mm_loadu_pd(w+i+firstLag)));
                    a1=_mm_add_pd(a1,_mm_mul_pd(x,_mm_loadu_pd(w+i+firstLag+2)));}
                alignas(16) double sums[4];_mm_store_pd(sums,a0);_mm_store_pd(sums+2,a1);
                for(int k=0;k<4;++k){const int t=firstLag+k;double acf=sums[k];
                    for(int j=common;j<W-t;++j)acf+=w[j]*w[j+t];
                    const double m=pre_[size_t(W-t)]+(pre_[size_t(W)]-pre_[size_t(t)]);
                    nsdf_[size_t(t)]=m>1e-12?2.0*acf/m:0.0;}
            }
        }
#endif
        for (int t = firstLag; t <= tmax + 1; ++t) {
            double acf = 0.0;""", 1)

def recover(root: Path, target: Path):
    parts = []
    for i in range(1, 9):
        if i in (6, 8):
            raw = (root / "source-overlay/parts-b64" / f"part-{i:02d}.b64").read_bytes()
            expected = {6: "4f990f29c3c90fa4a3cf642d2b66df6bf8d124218cee92bfe73568e7a532a4c3",
                        8: "cdd519f9ef0955a06cd939e161006f3d76b2c392f5d808387c00ec80714a72dc"}[i]
            if digest(raw) != expected:
                raise ValueError("Snap base64 fragment checksum mismatch")
            part = base64.b64decode(raw)
        else:
            part = (root / "source-overlay/parts" / f"part-{i:02d}.bin").read_bytes()
        parts.append(part)
    archive = b"".join(parts)
    if len(archive) != 39943 or digest(archive) != "ce1f4c42e89d82d10241a97f0ccb002abc8cd6e88a9907fd8f6012c67a9d5a9f":
        raise ValueError("Pinned Snap overlay checksum mismatch")
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        matches = [m for m in tar.getmembers() if m.isfile() and m.name.lstrip("./") == "Source/dsp/SnapCore.h"]
        if len(matches) != 1:
            raise ValueError("Missing unique SnapCore header")
        data = tar.extractfile(matches[0]).read()
    if digest(data) != "9bef538b0df377df49720bcd0fe8ae7c98f9d0a166e952ddc0023e430c3d9736":
        raise ValueError("Pinned native SnapCore source checksum mismatch")
    # The audition PR uses the same overlay plus a separately verified
    # DSP-only patch. Recover the exact user-tested engine BEFORE our change.
    patch = (root / "audition/skell-snap-dsp-only.patch").read_bytes().replace(b"\r\n", b"\n")
    if digest(patch) != "efa900f00f5f689b6f43f93e75e598d15917fc7f390201589e86ff6b006ed768":
        raise ValueError("Pinned Snap audition patch checksum mismatch")
    with tempfile.TemporaryDirectory(prefix="snap-audition-") as directory:
        work = Path(directory)
        core = work / "Source/dsp/SnapCore.h"
        core.parent.mkdir(parents=True)
        core.write_bytes(data)
        patchfile = work / "audition.patch"
        patchfile.write_bytes(patch)
        command = ["git", "-c", "core.autocrlf=false", "-c", "core.eol=lf", "apply"]
        subprocess.run(command + ["--check", str(patchfile)], cwd=work, check=True)
        subprocess.run(command + [str(patchfile)], cwd=work, check=True)
        data = core.read_bytes()
    if digest(data) != "2be1e3ebf58a2569756de678e58470d78cd101c8a66324617388e69e306a7541":
        raise ValueError("User-tested audition header checksum mismatch")
    # Keep the original audition baseline intact next to the derived header.
    # Only the Playground copy receives the existing Mini stereo analysis
    # router, never the standalone Snap source or its program output lanes.
    target.parent.mkdir(parents=True, exist_ok=True)
    target.with_name("SnapCore.audition.h").write_bytes(data)
    source = data.decode("utf-8")
    replacements = [
        ('#include <vector>', '#include <vector>\n#include "RealtimeTuner.hpp" // Playground detector-only stereo rescue'),
        ('        det_.prepare(sr_);', '        stereoRouter_.prepare(sr_);\n        det_.prepare(sr_);'),
        ('        det_.reset(); detB_.reset();\n        std::fill(fmono_', '        stereoRouter_.reset();\n        det_.reset(); detB_.reset();\n        std::fill(fmono_'),
        ('            mono_[wi] = m * invN;', '            // Keep stereo output untouched; rescue only the shared analysis/splice reference.\n            mono_[wi] = nch == 2 ? stereoRouter_.push(ring_[0][wi], ring_[1][wi]) : m * invN;'),
        ('    std::vector<float> ring_[2], mono_;', '    skelly::StereoPitchRouter stereoRouter_;\n    std::vector<float> ring_[2], mono_;'),
    ]
    for before, after in replacements:
        if source.count(before) != 1:
            raise ValueError("Unexpected audition stereo patch anchor")
        source = source.replace(before, after, 1)
    updated = source.encode("utf-8")
    if digest(updated) != "ca46212c500efe397968a2ef9869050f26b0ea015b5f462fd8ac99ffb6b3672b":
        raise ValueError("Playground-derived Snap header checksum mismatch")
    target.with_name("SnapCore.original.h").write_bytes(updated)
    # Standalone-only hook: exact MIDI target, leaving original scale snapping
    # and its limit untouched when no graph edit is active.
    source = updated.decode("utf-8")
    patches = [
        ('    int      mode      = 0;', '    int      manualMidi = -1;\n    int      manualCents = 0;\n    int      mode      = 0;'),
        ('            const int idx = table_.nearest(lg, prevIdx_, 0.015);\n            prevIdx_ = idx;\n            double e = table_.lgPeriod[idx] - lg;',
         '            const int idx = table_.nearest(lg, prevIdx_, 0.015);\n            prevIdx_ = idx;\n            const int manual = params_.manualMidi;\n            const double manualPeriod = manual>=24 && manual<=107 ? sr_/(params_.refHz*std::exp2((manual-69)/12.0+std::clamp(params_.manualCents,-50,50)/1200.0)) : 0.;\n            const bool useManual = manualPeriod>0. && std::abs(std::log2(manualPeriod)-lg)<=0.5;\n            const double selectedPeriod = useManual ? manualPeriod : table_.period[idx];\n            const int selectedMidi = useManual ? manual : table_.note[idx];\n            double e = (useManual ? std::log2(manualPeriod) : table_.lgPeriod[idx]) - lg;'),
        ('tTgtHz_ = float(sr_ / table_.period[idx]);','tTgtHz_ = float(sr_ / selectedPeriod);'),
        ('tNote_ = table_.note[idx];','tNote_ = selectedMidi;'),
    ]
    for before, after in patches:
        if source.count(before) != 1:
            raise ValueError("Unexpected Classic manual-target patch anchor")
        source = source.replace(before, after, 1)
    target.with_name("SnapCore.manual-reference.h").write_bytes(source.encode("utf-8"))
    # Optional live contour controls; untouched legacy reference above.
    contour_patches = [
        ('#include <vector>', '#include <vector>\n#include "NoteContour.h"'),
        ('    int      manualCents = 0;', '    int      manualCents = 0;\n    skellytune::classic::NoteContour contour{};\n    double contourClockMs = -1.;'),
        ('        params_ = p;', '        params_ = p;\n        contourOrigin_ = n_;'),
        ('            const double manualPeriod = manual>=24', '            double contourOffset=0.;\n            if(manual>=24&&manual<=107&&params_.contour.active()&&params_.contourClockMs>=0.){\n                const double time=params_.contourClockMs+double(n-contourOrigin_)*1000./sr_;\n                const double measured=6900.+1200.*(std::log2(sr_/params_.refHz)-lg);\n                contourOffset=params_.contour.offset(time,measured);\n            }\n            const double manualPeriod = manual>=24'),
        ('std::clamp(params_.manualCents,-50,50)/1200.0', '(std::clamp(params_.manualCents,-50,50)+contourOffset)/1200.0'),
        ('    int64_t n_ = 0;', '    int64_t contourOrigin_ = 0;\n    int64_t n_ = 0;'),
    ]
    for before, after in contour_patches:
        if source.count(before) != 1:
            raise ValueError("Unexpected contour anchor")
        source = source.replace(before, after, 1)
    # Fixed-hop sustained Humanize, preserving the raw core parameter and the zero path.
    humanize_patches = [
        ("#include <vector>", "#include <vector>\n#include \"HumanizeEnvelope.h\""),
        ("    double   humanize  = 0.0;", "    double   sustainHumanize = 0.0, sustainRetuneBaseMs = 0.0;\n    double   humanize  = 0.0;"),
        ("        r_ = rTarget_ = 1.0; eSm_ = 0.0;", "        humanizeEnvelope_.reset();\n        r_ = rTarget_ = 1.0; eSm_ = 0.0;"),
        ("    double currentRatio() const noexcept { return r_; }", "    double currentRatio() const noexcept { return r_; }\n    double effectiveHumanizeCents() const noexcept {return humanizeEnvelope_.cents;}"),
        ("        const double dt = hop_ / sr_;\n        if (v && table_.count > 0) {", "        const double dt = hop_ / sr_;\n        if(params_.manualMidi>=0)humanizeEnvelope_.reset();\n        const double priorRetune=params_.retuneMs+params_.sustainRetuneBaseMs*.65*humanizeEnvelope_.cents/18.;\n        if (v && table_.count > 0) {"),
        ("std::min(params_.retuneMs, 10.0)", "std::min(priorRetune, 10.0)"),
        ("            const double tol = params_.humanize / 1200.0, a = std::fabs(e);", "            if(params_.manualMidi<0)humanizeEnvelope_.tick(selectedMidi,conf,dt,params_.sustainHumanize);\n            const double tol = std::max(params_.humanize,humanizeEnvelope_.cents) / 1200.0, a = std::fabs(e);"),
        ("            } else\n            eSm_ += alpha_ * (e - eSm_);", "            } else {\n                const double extra=params_.sustainRetuneBaseMs*.65*humanizeEnvelope_.cents/18.;\n                const double ms=params_.retuneMs+extra;\n                const double a=extra>0.&&ms>=.5?1.-std::exp(-dt/(ms*1e-3)):alpha_;\n                eSm_ += a * (e - eSm_);\n            }"),
        ("        } else {\n            voiced_ = false;\n            ++heldHops_;", "        } else {\n            if(params_.manualMidi<0)humanizeEnvelope_.tick(-1,0.,dt,params_.sustainHumanize);\n            voiced_ = false;\n            ++heldHops_;"),
        ("    double r_ = 1.0, rTarget_", "    skellytune::classic::HumanizeEnvelope humanizeEnvelope_{};\n    double r_ = 1.0, rTarget_"),
    ]
    for before, after in humanize_patches:
        if source.count(before) != 1:
            raise ValueError("Unexpected Humanize envelope anchor")
        source = source.replace(before, after, 1)
    source = optimize_refinement(source)
    source = optimize_coarse_search(source)
    source = optimize_wide_refinement(source)
    target.write_bytes(source.encode("utf-8"))
    print("Recovered exact audition baseline and verified Playground stereo rescue:", target)

if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: recover_snap_core.py SNAP_CHECKOUT OUTPUT_HEADER")
    recover(Path(sys.argv[1]), Path(sys.argv[2]))
