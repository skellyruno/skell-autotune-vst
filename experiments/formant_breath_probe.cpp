#include "ResonanceFormantShift.h"
#include <iostream>
#include <cstdint>
#include <cmath>
#include <vector>
#include <algorithm>
using namespace humtune;
static constexpr double tau=6.283185307179586;
static float vocal(double t,double f0){double sum=0.;for(int k=1;k<=28;++k){const double hz=k*f0;const double a=.045*std::exp(-.5*std::pow((hz-850.)/160.,2))+.027*std::exp(-.5*std::pow((hz-1850.)/240.,2))+.003/k;sum+=a*std::sin(tau*hz*t+.17*k);}return float(sum);}
int main(){std::cout<<"rate,f0,shift,band,first5ms_residual,settled_residual,settled_rms_ratio\n";for(int rate:{44100,48000,96000,192000})for(int f0:{75,110})for(float shift:{-12.f,12.f})for(int band:{1800,6500}){ResonanceFormantShift e;e.prepare(rate);e.setSemitones(shift);uint32_t rng=0xc0ffee;double low=0,hi=0;double a=1-std::exp(-tau*band/rate),b=1-std::exp(-tau*(band/3.)/rate);double d1=0,p1=0,d2=0,p2=0,q2=0;for(int i=0;i<rate/2;++i){const double t=double(i)/rate;rng=1664525u*rng+1013904223u;double w=double(rng)/4294967296.*2-1;low+=a*(w-low);hi+=b*(low-hi);float x=i<rate/3?vocal(t,f0):float(.06*(low-hi));auto y=e.process(x,-.5f*x);const int off=i-rate/3;double d=double(y[0])-x;if(off>=0&&off<rate/200){d1+=d*d;p1+=x*x;}if(off>=rate/40){d2+=d*d;p2+=x*x;q2+=double(y[0])*y[0];}}std::cout<<rate<<','<<f0<<','<<shift<<','<<band<<','<<sqrt(d1/p1)<<','<<sqrt(d2/p2)<<','<<sqrt(q2/p2)<<'\n';}}
