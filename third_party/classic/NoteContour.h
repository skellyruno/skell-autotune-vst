#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace skellytune::classic {
// Fixed-time target curve: splits keep the original clock, not a stretched copy.
struct TargetCurve {
    static constexpr int count=9;
    int64_t start=-1,end=-1;
    std::array<int,count> cents{};
    bool operator==(const TargetCurve&) const noexcept=default;
    bool valid() const noexcept {
        return start>=0&&start<=2147483647&&end>=start+30&&end<=2147483647&&
            std::all_of(cents.begin(),cents.end(),[](int x){return x>=-200&&x<=200;});
    }
    bool acceptable() const noexcept{return *this==TargetCurve{}||valid();}
    double at(double ms) const noexcept {
        if(!valid()||!std::isfinite(ms))return 0.;
        const double x=std::clamp((ms-start)/double(end-start),0.,1.)*(count-1);
        const int i=std::min(count-2,int(x));const double f=x-i;
        return cents[size_t(i)]*(1.-f)+cents[size_t(i+1)]*f;
    }
};
// Captured linear trend and live residual retention. All fields are integers
// for deterministic saved-state recall and lock-free snapshot publication.
struct NoteContour {
    int64_t anchorMs=-1;
    int centerCents=0,slopeCentsPerSec=0,drift=0,variation=0;
    TargetCurve curve{};
    bool valid() const noexcept {
        return anchorMs>=0&&anchorMs<=2147483647&&centerCents>=0&&centerCents<=12700&&
            slopeCentsPerSec>=-2400&&slopeCentsPerSec<=2400&&drift>=0&&drift<=100&&variation>=0&&variation<=100;
    }
    bool active() const noexcept {return curve.valid()||(valid()&&(drift!=0||variation!=0));}
    bool acceptable() const noexcept {return curve.acceptable()&&(valid()||(anchorMs==-1&&centerCents==0&&slopeCentsPerSec==0&&drift==0&&variation==0));}
    bool operator==(const NoteContour&) const noexcept=default;
    double offset(double timeMs,double measuredCents) const noexcept {
        if(!active()||!std::isfinite(timeMs)||timeMs<0.||!std::isfinite(measuredCents))return 0.;
        const double drawn=curve.at(timeMs);
        if(!valid())return drawn;
        const double trend=std::clamp((timeMs-double(anchorMs))*.001*slopeCentsPerSec,-200.,200.);
        const double residual=std::clamp(measuredCents-centerCents-trend,-200.,200.);
        return drawn+(drift*trend+variation*residual)*.01;
    }
};
} // namespace skellytune::classic
