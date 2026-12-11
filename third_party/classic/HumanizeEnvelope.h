#pragma once
#include <algorithm>
#include <cmath>

namespace skellytune::classic {
// Audio-thread-only, detector-hop clock. Brief confidence loss must not
// restart an otherwise sustained note or abruptly remove its deadband.
struct HumanizeEnvelope {
    int note=-1;
    double age=0.,gap=0.,cents=0.;
    static double sustained(double amount,double seconds) noexcept {
        const double x=std::clamp((seconds-.10)/.40,0.,1.);
        return 18.*std::clamp(amount,0.,1.)*x*x*(3.-2.*x);
    }
    void reset() noexcept {*this={};}
    void tick(int target,double confidence,double dt,double amount) noexcept {
        if(target>=0&&confidence>=.55){
            if(target!=note){note=target;age=0.;}
            else age=std::min(.6,age+dt);
            gap=0.;
        }else{
            gap+=dt;
            if(gap>.040){note=-1;age=0.;}
        }
        const double wanted=sustained(amount,age);
        // 25 ms full-range release, also bounded during knob automation.
        // The original 100-500 ms sustained-note ramp is slower than this.
        const double limit=720.*dt;
        cents+=std::clamp(wanted-cents,-limit,limit);
    }
};
} // namespace skellytune::classic
