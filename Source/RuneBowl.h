#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::runes {
constexpr int count=108;
constexpr int leftCount=64;
constexpr float pi=3.14159265358979323846f;
struct Region {float x,y,w,h;};
constexpr Region left{31,387,218,46},right{444,411,185,21};
struct Particle {float x,y,diameter,phase,tilt,depth;int glyph,bank,speed;};
struct Sample {float x,y,opacity;};
inline float random(std::uint32_t& s) noexcept {s^=s<<13;s^=s>>17;s^=s<<5;return float(s&0xffffffu)/16777216.f;}
inline std::array<Particle,count> school() noexcept {
    std::array<Particle,count> result{};std::uint32_t seed=0x7a513d29u;
    for(int i=0;i<count;++i){
        const int bank=i>=leftCount;const auto area=bank?right:left;
        const float depth=random(seed),d=4.8f+depth*depth*(bank?5.2f:11.2f);
        float best=-1,bx=0,by=0;
        for(int k=0;k<24;++k){
            const float x=d*.66f+random(seed)*(area.w-d*1.32f);
            const float y=d*.66f+random(seed)*(area.h-d*1.32f);
            float score=10000.f;
            for(int j=bank?leftCount:0;j<i;++j){
                const auto& p=result[static_cast<size_t>(j)];const float dx=x-p.x,dy=y-p.y;
                score=std::min(score,(dx*dx+dy*dy)/(d+p.diameter));
            }
            if(score>best){best=score;bx=x;by=y;}
        }
        result[static_cast<size_t>(i)]={bx,by,d,random(seed)*2*pi,(random(seed)-.5f)*1.30f,depth,
            int(random(seed)*40),bank,1+int(random(seed)*4)};
    }
    // Back-to-front compositing: near runes occlude distant ones, not vice versa.
    const auto byDepth=[](const Particle& a,const Particle& b){return a.depth<b.depth;};
    std::sort(result.begin(),result.begin()+leftCount,byDepth);
    std::sort(result.begin()+leftCount,result.end(),byDepth);
    return result;
}
inline Sample sample(const Particle& p,double phase,float energy,bool still) noexcept {
    const auto area=p.bank?right:left;
    const float t=still||!std::isfinite(phase)?0.f:static_cast<float>(std::remainder(phase,200.0*3.14159265358979323846));
    const float e=still||!std::isfinite(energy)?0.f:std::clamp(energy,0.f,1.f);
    const float pad=p.diameter*.66f;
    // A bounded sinusoidal flow has no hard-clamp sticking at the glass wall.
    const auto swim=[&](float base,float span,float drift){
        const float u=std::clamp(2.f*(base-pad)/(span-2.f*pad)-1.f,-1.f,1.f);
        return pad+(span-2.f*pad)*(.5f+.5f*std::sin(std::asin(u)+drift));
    };
    const float sx=std::sin(t*(.10f+.04f*p.speed)+p.phase)-std::sin(p.phase);
    const float sy=std::sin(t*(.19f+.03f*p.speed)+p.phase*2)-std::sin(p.phase*2);
    const float x=swim(p.x,area.w,sx*(.055f+.14f*p.depth));
    const float y=swim(p.y,area.h,sy*(.12f+.26f*p.depth));
    const float shimmer=.5f+.5f*std::sin(t*.19f+p.phase);
    return {area.x+x,area.y+y,std::clamp(.20f+.68f*p.depth*p.depth+.12f*e*shimmer,.2f,1.f)};
}
} // namespace skellytune::runes
