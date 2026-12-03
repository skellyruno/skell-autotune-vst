#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <vector>

namespace skellytune::brand {
// Dominant opaque RGB of the owner's original 220x220 emblem PNG.
constexpr std::uint32_t green=0xff39ff1a;
constexpr int size=220;
using Alpha=std::array<std::uint8_t,size*size>;

// Recover the actual closed silhouette with a four-connected exterior flood.
// The canonical PNG is immutable. Never bridge a gap connected to the outside.
inline Alpha silhouette(const Alpha& original) {
    Alpha outside{};
    std::vector<int> pending;
    pending.reserve(size*size);
    const auto visit=[&](int x,int y) {
        if(x<0||x>=size||y<0||y>=size)return;
        const int i=y*size+x;
        if(!outside[i]&&original[i]<128){outside[i]=1;pending.push_back(i);}
    };
    for(int k=0;k<size;++k){visit(k,0);visit(k,size-1);visit(0,k);visit(size-1,k);}
    for(size_t k=0;k<pending.size();++k){
        const int i=pending[k],x=i%size,y=i/size;
        visit(x-1,y);visit(x+1,y);visit(x,y-1);visit(x,y+1);
    }
    for(auto& v:outside)v=static_cast<std::uint8_t>(!v);
    return outside;
}
inline float featureProtection(int x,int y) noexcept {
    // Two softly separated orbital apertures, registered to the source
    // artwork, retain its original negative-space eyes rather than the
    // previous single horizontal crown gap. Do not cut new transparent pixels.
    const auto eye=[&](float centre){
        const float dx=(x-centre)/17.5f,dy=(y-82.f)/14.f;
        return std::clamp((1.2f-dx*dx-dy*dy)/.4f,0.f,1.f);
    };
    const bool nose=std::abs(x-115)<5&&y>=84&&y<110;
    const bool cheeks=x>=78&&x<=153&&y>=110&&y<=140;
    const bool mouth=std::abs(x-114)<15&&y>=157&&y<=174;
    return nose||cheeks||mouth ? 1.f : std::max(eye(96.f),eye(135.f));
}
inline Alpha filledEmblem(const Alpha& original) {
    const auto inside=silhouette(original);
    Alpha result=original;
    for(int y=0;y<size;++y)for(int x=0;x<size;++x){
        const int i=y*size+x;
        if(!inside[i])continue;
        const float protect=featureProtection(x,y);
        if(protect>=1.f)continue;
        // Exact local Euclidean distance, saturated at three pixels.
        // Preserve the existing antialiased edge while making internal
        // skull and bone surfaces solid at the tiny header size.
        int nearest=9;
        for(int dy=-3;dy<=3;++dy)for(int dx=-3;dx<=3;++dx){
            const int dist=dx*dx+dy*dy;
            if(dist>=nearest)continue;
            const int xx=x+dx,yy=y+dy;
            if(xx<0||xx>=size||yy<0||yy>=size||!inside[yy*size+xx])nearest=dist;
        }
        const float strength=std::clamp((std::sqrt(static_cast<float>(nearest))-1.f)*.5f,0.f,1.f);
        const auto target=static_cast<std::uint8_t>(std::lround(255.f*strength*(1.f-protect)));
        result[i]=std::max(result[i],target);
    }
    return result;
}
} // namespace skellytune::brand
