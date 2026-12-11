#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace skellytune::classic {
// Fixed-time target curve: splits keep the original clock, not a stretched copy.
struct TargetCurve {
    static constexpr int count=9,capacity=33; // legacy grid and maximum editable grid
    int64_t start=-1,end=-1;
    std::array<int,capacity> cents{};
    int points=count;
    bool operator==(const TargetCurve&) const noexcept=default;
    bool valid() const noexcept {
        return start>=0&&start<=2147483647&&end>=start+30&&end<=2147483647&&
            (points==count||points==capacity)&&
            std::all_of(cents.begin(),cents.begin()+points,[](int x){return x>=-200&&x<=200;})&&
            std::all_of(cents.begin()+points,cents.end(),[](int x){return x==0;});
    }
    bool acceptable() const noexcept{return *this==TargetCurve{}||valid();}
    double at(double ms) const noexcept {
        if(!valid()||!std::isfinite(ms))return 0.;
        const double x=std::clamp((ms-start)/double(end-start),0.,1.)*(points-1);
        const int i=std::min(points-2,int(x));const double f=x-i;
        return cents[size_t(i)]*(1.-f)+cents[size_t(i+1)]*f;
    }
};
// Optional generated vibrato, anchored to the original note clock. Splits
// retain phase and edge envelope; a zero-depth legacy note is transparent.
struct NoteVibrato {
    int64_t start=-1,end=-1;
    int rateTenths=55,depth=0;
    bool operator==(const NoteVibrato&) const noexcept=default;
    bool valid() const noexcept{return start>=0&&start<=2147483647&&end>=start+30&&end<=2147483647&&rateTenths>=30&&rateTenths<=90&&depth>=0&&depth<=100;}
    bool acceptable() const noexcept{return *this==NoteVibrato{}||valid();}
    bool active() const noexcept{return depth>0&&valid();}
    double at(double ms) const noexcept{
        if(!active()||!std::isfinite(ms)||ms<=start||ms>=end)return 0.;
        const double elapsed=ms-start;
        const double edge=std::clamp(std::min(elapsed,double(end)-ms)/40.,0.,1.);
        return depth*edge*edge*(3.-2.*edge)*std::sin(6.283185307179586*elapsed*rateTenths*.0001);
    }
};
// Captured linear trend and live residual retention. All fields are integers
// for deterministic saved-state recall and lock-free snapshot publication.
struct NoteContour {
    int64_t anchorMs=-1;
    int centerCents=0,slopeCentsPerSec=0,drift=0,variation=0;
    TargetCurve curve{};
    NoteVibrato vibrato{};
    bool valid() const noexcept {
        return anchorMs>=0&&anchorMs<=2147483647&&centerCents>=0&&centerCents<=12700&&
            slopeCentsPerSec>=-2400&&slopeCentsPerSec<=2400&&drift>=0&&drift<=100&&variation>=0&&variation<=100;
    }
    bool active() const noexcept {return vibrato.active()||curve.valid()||(valid()&&(drift!=0||variation!=0));}
    bool acceptable() const noexcept {return vibrato.acceptable()&&curve.acceptable()&&(valid()||(anchorMs==-1&&centerCents==0&&slopeCentsPerSec==0&&drift==0&&variation==0));}
    bool operator==(const NoteContour&) const noexcept=default;
    double offset(double timeMs,double measuredCents) const noexcept {
        if(!active()||!std::isfinite(timeMs)||timeMs<0.||!std::isfinite(measuredCents))return 0.;
        const double drawn=curve.at(timeMs)+vibrato.at(timeMs);
        if(!valid())return drawn;
        const double trend=std::clamp((timeMs-double(anchorMs))*.001*slopeCentsPerSec,-200.,200.);
        const double residual=std::clamp(measuredCents-centerCents-trend,-200.,200.);
        return drawn+(drift*trend+variation*residual)*.01;
    }
};
} // namespace skellytune::classic
