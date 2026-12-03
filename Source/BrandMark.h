#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>

namespace skellytune::brand {
// Dominant opaque RGB of the owner's original 220x220 emblem PNG.
constexpr std::uint32_t green=0xff39ff1a;
constexpr int size=220;
using Alpha=std::array<std::uint8_t,size*size>;

// User-approved filled treatment: fill the open cranial crown within its
// original scanline silhouette, then preserve the eyes, nose and bones.
// Never edit the canonical source PNG or grow its outline.
inline Alpha filledCrown(const Alpha& original) noexcept {
    Alpha result=original;
    for (int y=25;y<86;++y) {
        int left=size,right=-1;
        for(int x=0;x<size;++x) if(original[y*size+x]>=128) {
            left=std::min(left,x);right=x;
        }
        if(right-left<8)continue;
        for(int x=left+1;x<right;++x) {
            const float dx=static_cast<float>(x)-116.f;
            const float brow=79.f+4.f*std::max(0.f,1.f-std::abs(dx)/13.f)-.0014f*dx*dx;
            const float edge=std::clamp(std::min(x-left,right-x)/3.f,0.f,1.f);
            const float fill=std::clamp((brow-static_cast<float>(y)+1.5f)/3.f,0.f,1.f)*edge;
            result[y*size+x]=std::max(original[y*size+x],static_cast<std::uint8_t>(std::lround(fill*255.f)));
        }
    }
    return result;
}
} // namespace skellytune::brand
