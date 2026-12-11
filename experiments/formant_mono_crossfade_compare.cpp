#include "Formant.reference.h"
#include "Formant.candidate.h"
#include <chrono>
#include <vector>
#include <iostream>
#include <algorithm>
#include <memory>
#include <bit>
#include <cstdint>
#include <cstdlib>
using F=std::array<float,2>;
struct Result{std::vector<F> y;double total=0,p99=0;int misses=0;};
template<class Stage>Result run(const std::vector<F>& x,int sr,float shift){std::array<Stage,4> stages;for(auto& s:stages){s.prepare(sr);s.setSemitones(shift);}Result r;r.y.resize(x.size()*4);std::vector<double> t;t.reserve(x.size()/32+1);for(size_t i=0;i<x.size();i+=32){auto st=std::chrono::steady_clock::now();for(int k=0;k<4;++k)for(size_t j=i;j<std::min(i+32,x.size());++j)r.y[j*4+k]=stages[k].process(x[j][0],x[j][1]);double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-st).count();t.push_back(us);r.total+=us;r.misses+=us>32000000./sr;}std::sort(t.begin(),t.end());r.p99=t[size_t(.99*(t.size()-1))];return r;}
static bool exact(const std::vector<F>& a,const std::vector<F>& b){
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i)for(int c=0;c<2;++c)
        if(std::bit_cast<uint32_t>(a[i][c])!=std::bit_cast<uint32_t>(b[i][c]))return false;
    return true;
}
static bool automated(int rate,int mode){
    humtune::ResonanceFormantReference old;humtune::ResonanceFormantShift candidate;
    old.prepare(rate);candidate.prepare(rate);double p=0.;
    for(int i=0;i<rate*2;++i){
        const double time=double(i)/rate;
        if(i%127==0){const float st=time<.7?12.f:time<1.1?-12.f:time<1.25?0.f:float(9.*std::sin(time*14.));old.setSemitones(st);candidate.setSemitones(st);}
        p+=6.283185307179586*(110+15*std::sin(time*20.))/rate;
        float l=.12f*std::sin(p)+.06f*std::sin(5*p)+.03f*std::sin(9*p);
        if(time>.4&&time<.45)l=0.f;
        float r=mode==0?l:mode==1?.67f*l+.015f*float(std::sin(7*p)):i%(rate/5)<rate/6?l:-.5f*l;
        const auto a=old.process(l,r),b=candidate.process(l,r);
        for(int c=0;c<2;++c)if(std::bit_cast<uint32_t>(a[c])!=std::bit_cast<uint32_t>(b[c]))return false;
    }
    return true;
}
int main(){for(int rate:{44100,48000,96000,192000})for(int mode:{0,1,2})if(!automated(rate,mode)){std::cerr<<"automation parity failure "<<rate<<","<<mode<<"\n";return 2;}std::cerr<<"PASS 12 rate/channel automation cases bit-identical\n";std::cout<<"rate,shift,rep,old_us,new_us,old_p99,new_p99,old_miss,new_miss\n";for(int sr:{192000})for(float shift:{-12.f,12.f}){std::vector<F>x(sr);double p=0;for(int i=0;i<sr;++i){p+=6.283185307179586*(110+15*std::sin(i*20./sr))/sr;float a=.12f*std::sin(p)+.06f*std::sin(5*p)+.03f*std::sin(9*p);x[i]={a,a};}for(int rep=0;rep<7;++rep){Result a,b;if(rep%2){b=run<humtune::ResonanceFormantShift>(x,sr,shift);a=run<humtune::ResonanceFormantReference>(x,sr,shift);}else{a=run<humtune::ResonanceFormantReference>(x,sr,shift);b=run<humtune::ResonanceFormantShift>(x,sr,shift);}if(!exact(a.y,b.y)){std::cerr<<"parity failure\n";return 1;}std::cout<<sr<<','<<shift<<','<<rep<<','<<a.total<<','<<b.total<<','<<a.p99<<','<<b.p99<<','<<a.misses<<','<<b.misses<<'\n';}}}
