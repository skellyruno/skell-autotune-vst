#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::dial {
struct Pixel {std::uint8_t r,g,b,a;};
inline Pixel surface(float x,float y,float pixelWidth) noexcept {
    const float r=std::hypot(x,y),theta=std::atan2(y,x);
    const float coverage=std::clamp((1.f-r)/pixelWidth+.5f,0.f,1.f);
    if(coverage<=0)return {0,0,0,0};
    // Recessed black mounting well, narrow bright shoulder and a satin
    // nickel face. Analytical lathe shading avoids atlas resampling.
    const float light=.5f+.5f*std::cos(theta+2.25f);
    const float streak=std::cos(theta*2.f+.8f);
    float v=12.f;
    if(r>.965f)v=18.f+40.f*light;
    else if(r>.87f)v=9.f+8.f*light;
    else if(r>.805f)v=38.f+97.f*light;
    else if(r>.755f)v=67.f+134.f*light;
    else if(r>.715f)v=112.f+86.f*light;
    else {
        // Broad anisotropic reflection, gently crowned face, tiny radial
        // machining variation. No bulky grip teeth or double chrome rings.
        const float edge=std::clamp(r/.715f,0.f,1.f);
        v=111.f+40.f*streak+21.f*(-y)+12.f*(1.f-edge*edge);
        v+=2.1f*std::sin(260.f*r+2.f*std::sin(theta*17.f));
    }
    const auto u=[](float q){return static_cast<std::uint8_t>(std::lround(std::clamp(q,0.f,255.f)));};
    return {u(v*.96f),u(v),u(v*.98f),u(255.f*coverage)};
}
} // namespace skellytune::dial
