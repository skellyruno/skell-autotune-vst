// Offline paired diagnostic. Synthetic vowels/noise, not a listening test.
#include "Formant.reference.h"
#include "Formant.candidate.h"
#include <array>
#include <cmath>
#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
using F=std::array<float,2>;
static constexpr double tau=6.283185307179586;
static float vowel(double t,double f0,int profile){
    const double centers[3][2]={{400.,1450.},{750.,2300.},{350.,3000.}};
    double y=0.;for(int k=1;k<=std::min(60,int(9000./f0));++k){const double hz=k*f0;
        double a=.045*std::exp(-.5*std::pow((hz-centers[profile][0])/170.,2))+.027*std::exp(-.5*std::pow((hz-centers[profile][1])/260.,2))+.003/k;
        y+=a*std::sin(tau*hz*t+.17*k);
    }return float(y);
}
struct Acc {double dry=0,old=0,now=0,delta=0,oldErr=0,newErr=0;void add(float x,float a,float b){dry+=double(x)*x;old+=double(a)*a;now+=double(b)*b;delta+=double(a-b)*(a-b);oldErr+=double(a-x)*(a-x);newErr+=double(b-x)*(b-x);}};
int main(){std::cout<<"rate,f0,profile,shift,band,old_breath_residual,new_breath_residual,old_breath_gain,new_breath_gain,steady_vowel_delta,return_30ms_delta,return_settled_delta\n";
    for(int rate:{44100,48000,96000,192000})for(int f0:{95,185,330,550})for(int profile:{0,1,2})for(float shift:{-12.f,12.f})for(int band:{1400,2400}){
        humtune::ResonanceFormantReference a;humtune::ResonanceFormantShift b;a.prepare(rate);b.prepare(rate);a.setSemitones(shift);b.setSemitones(shift);
        uint32_t rng=0x314159u;double low=0,hi=0,alpha=1-std::exp(-tau*band/rate),beta=1-std::exp(-tau*(band/3.)/rate);Acc breath,steady,returnEarly,returnLate;
        for(int i=0;i<int(rate*.48);++i){const double t=double(i)/rate;rng=1664525u*rng+1013904223u;double w=double(rng)/4294967296.*2-1.;low+=alpha*(w-low);hi+=beta*(low-hi);
            const bool noise=t>=.20&&t<.34;const float x=noise?float(.045*(low-hi)):vowel(t,f0,profile);
            const auto u=a.process(x,-.5f*x),v=b.process(x,-.5f*x);
            if(!std::isfinite(v[0])||std::abs(v[0])>.970002f||std::abs(v[0]+2*v[1])>2.e-5f)return 1;
            if(t>=.13&&t<.20)steady.add(x,u[0],v[0]);
            if(t>=.25&&t<.34)breath.add(x,u[0],v[0]);
            if(t>=.34&&t<.37)returnEarly.add(x,u[0],v[0]);
            if(t>=.44)returnLate.add(x,u[0],v[0]);
        }
        const auto rel=[](double a,double b){return std::sqrt(a/std::max(1.e-20,b));};
        std::cout<<rate<<','<<f0<<','<<profile<<','<<shift<<','<<band<<','<<rel(breath.oldErr,breath.dry)<<','<<rel(breath.newErr,breath.dry)<<','<<rel(breath.old,breath.dry)<<','<<rel(breath.now,breath.dry)<<','<<rel(steady.delta,steady.old)<<','<<rel(returnEarly.delta,returnEarly.old)<<','<<rel(returnLate.delta,returnLate.old)<<'\n';
    }
}
