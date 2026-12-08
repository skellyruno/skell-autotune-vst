#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace skellytune::classic {
// Captured linear trend and live residual retention. All fields are integers
// for deterministic saved-state recall and lock-free snapshot publication.
struct NoteContour {
    int64_t anchorMs=-1;
    int centerCents=0,slopeCentsPerSec=0,drift=0,variation=0;
    bool valid() const noexcept {
        return anchorMs>=0&&anchorMs<=2147483647&&centerCents>=0&&centerCents<=12700&&
            slopeCentsPerSec>=-2400&&slopeCentsPerSec<=2400&&drift>=0&&drift<=100&&variation>=0&&variation<=100;
    }
    bool active() const noexcept {return valid()&&(drift!=0||variation!=0);}
    bool acceptable() const noexcept {return (*this==NoteContour{})||valid();}
    bool operator==(const NoteContour&) const noexcept=default;
    double offset(double timeMs,double measuredCents) const noexcept {
        if(!active()||!std::isfinite(timeMs)||timeMs<0.||!std::isfinite(measuredCents))return 0.;
        const double trend=std::clamp((timeMs-double(anchorMs))*.001*slopeCentsPerSec,-200.,200.);
        const double residual=std::clamp(measuredCents-centerCents-trend,-200.,200.);
        return (drift*trend+variation*residual)*.01;
    }
};
} // namespace skellytune::classic
