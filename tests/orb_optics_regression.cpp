#include "OrbOptics.h"
#include "OrbMotion.h"
#include <cassert>
#include <iostream>
#include <chrono>
using namespace skellytune::optics;
int main(){
    for(int bolt=0;bolt<3;++bolt)for(int node=0;node<33;++node)for(int salt=0;salt<15;++salt){
        using namespace skellytune::orbmotion;
        assert(std::abs(jitter(0,bolt,node,salt)-jitter(cycle,bolt,node,salt))<1e-6f);
        assert(std::abs(jitter(cycle-.0001,bolt,node,salt)-jitter(.0001,bolt,node,salt))<1e-5f);
        float lastGain=0;for(int i=0;i<=100;++i){const float g=boltGain(bolt,i*.01f);assert(g>=lastGain&&g<=1);lastGain=g;}
    }
    float last=0,maxOffset=0;
    for(int i=0;i<=1100;++i){float r=i*.1f;auto s=trace(r);assert(s.transmission>0&&s.transmission<=1);assert(s.radius>=last);last=s.radius;maxOffset=std::max(maxOffset,std::abs(r-s.radius));}
    assert(trace(122).transmission==0&&trace(-1).transmission==0);assert(trace(0).radius==0);
    constexpr int n=384; Lens lens(n);std::vector<std::uint8_t> a(n*n*4),b(a.size()),c(a.size());
    for(int y=0;y<n;++y)for(int x=0;x<n;++x){auto k=(y*n+x)*4; a[k]=a[k+1]=a[k+2]=a[k+3]=static_cast<std::uint8_t>((x+y)%256);}
    assert(lens.apply(a.data(),n*4,b.data(),n*4));assert(lens.apply(a.data(),n*4,c.data(),n*4));assert(b==c);assert(!lens.apply(a.data(),n*4,a.data(),n*4));assert(!lens.apply(a.data(),1,b.data(),n*4));
    for(size_t k=0;k<b.size();k+=4)assert(b[k]==b[k+1]&&b[k]==b[k+2]&&b[k]==b[k+3]);
    assert(b[0]==0&&b[(n*n-1)*4]==0);assert(b!=a);
    auto start=std::chrono::steady_clock::now();for(int i=0;i<120;++i)assert(lens.apply(a.data(),n*4,b.data(),n*4));
    std::cout<<"PASS 1101 monotone rays; max offset "<<maxOffset<<"px, 120 warped frames mean "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/120<<" ms\n";
}
