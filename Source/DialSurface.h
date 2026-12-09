#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::dial {
struct Pixel {std::uint8_t r,g,b,a;};
inline float smooth(float lo,float hi,float v) noexcept {
    const float t=std::clamp((v-lo)/(hi-lo),0.f,1.f);return t*t*(3.f-2.f*t);
}
// Dark radial-turned metal cap: directional reflection, narrow polished
// lip, recessed LED channel and a deep contact shadow. No centre artwork.
inline Pixel surface(float x,float y,float pixelWidth) noexcept {
    const float r=std::hypot(x,y);
    const float coverage=std::clamp((1.f-r)/pixelWidth+.5f,0.f,1.f);
    if(coverage<=0)return {0,0,0,0};
    const float nx=x*.49f,ny=y*.49f,nz=std::sqrt(std::max(0.f,1.f-nx*nx-ny*ny));
    const float diffuse=std::max(0.f,-.38f*nx-.55f*ny+.74f*nz);
    const float az=std::atan2(y,x);
    const float direction=std::cos(2.f*(az+1.78f+.09f*(r-.4f)));
    const float brushed=smooth(.005f,.13f,r)*(1.f-smooth(.70f,.79f,r));
    const float reflection=std::pow(std::max(0.f,direction),2.05f);
    float v=14.f+37.f*diffuse+brushed*(19.f*direction+30.f*reflection);
    const float grain=1.f-smooth(.014f,.045f,pixelWidth);
    v+=grain*(1.05f*std::sin(310.f*r)+.55f*std::sin(487.f*r+.18f*direction))*(1.f-smooth(.68f,.78f,r));
    const float light=std::clamp(.47f-.39f*x-.56f*y,0.f,1.f);
    // A small chamfer catches light, then rolls into a dark physical sidewall.
    const float shoulder=smooth(.735f,.785f,r);
    v=v*(1.f-shoulder)+(8.f+36.f*light)*shoulder;
    v+=smooth(.785f,.800f,r)*(1.f-smooth(.811f,.828f,r))*(17.f+49.f*light);
    v+=smooth(.749f,.765f,r)*(1.f-smooth(.775f,.790f,r))*(3.f+14.f*light);
    const float underside=smooth(0.f,.85f,y);
    v-=smooth(.825f,.843f,r)*(1.f-smooth(.854f,.875f,r))*(8.f+5.f*underside);
    v+=smooth(.837f,.851f,r)*(1.f-smooth(.861f,.878f,r))*6.f*underside;
    const float well=smooth(.85f,.905f,r);
    v=v*(1.f-well)+(5.f+11.f*light)*well;
    // Raised lip outside the LED channel; dark at the bottom, lighter above.
    v+=smooth(.955f,.978f,r)*(1.f-smooth(.984f,1.f,r))*(8.f+24.f*light);
    const auto u=[](float q){return static_cast<std::uint8_t>(std::lround(std::clamp(q,0.f,255.f)));};
    return {u(v*.99f),u(v),u(v*1.015f),u(255.f*coverage)};
}
} // namespace skellytune::dial
