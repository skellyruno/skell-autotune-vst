#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace skellytune::brand {
constexpr std::uint32_t green=0xff39ff1a;
constexpr int size=220;
using Alpha=std::array<std::uint8_t,size*size>;
// Fill every closed source contour, including the bones. Preserve all exterior gaps.
inline Alpha silhouette(const Alpha& original) {
    Alpha outside{};std::vector<int> pending;pending.reserve(size*size);
    const auto visit=[&](int x,int y){
        if(x<0||x>=size||y<0||y>=size)return;
        const int i=y*size+x;
        if(!outside[i]&&original[i]<128){outside[i]=1;pending.push_back(i);}
    };
    for(int k=0;k<size;++k){visit(k,0);visit(k,size-1);visit(0,k);visit(size-1,k);}
    for(std::size_t k=0;k<pending.size();++k){const int i=pending[k];visit(i%size-1,i/size);visit(i%size+1,i/size);visit(i%size,i/size-1);visit(i%size,i/size+1);}
    for(auto& v:outside)v=static_cast<std::uint8_t>(!v);
    return outside;
}
inline Alpha filledEmblem(const Alpha& original) {
    const auto inside=silhouette(original);Alpha result=original;
    for(std::size_t i=0;i<result.size();++i)if(inside[i])result[i]=255;
    return result;
}
// Black facial features are opaque ink over solid green, never translucent holes.
// The three rounded features are registered to the canonical skull at 220px.
inline float faceInk(float x,float y) noexcept {
    const auto oval=[&](float cx,float cy,float rx,float ry){
        const float dx=(x-cx)/rx,dy=(y-cy)/ry;
        return std::clamp((1.f-std::sqrt(dx*dx+dy*dy))*std::min(rx,ry)+.5f,0.f,1.f);
    };
    // Reduce the cartoon grin and exaggerated sockets at 20-35px.
    const float eyes=std::max(oval(94,80,16,15),oval(136,80,16,15));
    const float nose=oval(115,106,7,10);
    const float mouth=oval(115,144,19,6);
    return std::max({eyes,nose,mouth});
}
} // namespace skellytune::brand
