#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::dial {
struct Pixel {std::uint8_t r,g,b,a;};
inline float smooth(float lo,float hi,float v) noexcept {
    const float t=std::clamp((v-lo)/(hi-lo),0.f,1.f);return t*t*(3.f-2.f*t);
}
// Clean satin-brushed dark silver cap. Broad anisotropic lobes model a
// radial machining finish; no crosshair, artwork or raised centre mark.
inline Pixel surface(float x,float y,float pixelWidth) noexcept {
    const float r=std::hypot(x,y);
    const float coverage=std::clamp((1.f-r)/pixelWidth+.5f,0.f,1.f);
    if(coverage<=0)return {0,0,0,0};
    const float nx=x*.56f,ny=y*.56f,nz=std::sqrt(std::max(0.f,1.f-nx*nx-ny*ny));
    const float diffuse=std::max(0.f,-.42f*nx-.52f*ny+.75f*nz);
    const float az=std::atan2(y,x);
    const float direction=std::cos(2.f*(az+1.95f));
    // Fade anisotropic direction smoothly into the centre; no hard spoke.
    const float brushed=smooth(.015f,.23f,r)*(1.f-smooth(.75f,.84f,r));
    const float reflection=std::pow(std::max(0.f,direction),2.2f);
    float v=20.f+43.f*diffuse+brushed*(16.f*direction+23.f*reflection);
    const float grain=1.f-smooth(.014f,.045f,pixelWidth);
    v+=grain*1.3f*std::sin(240.f*r)*(1.f-smooth(.70f,.83f,r));
    const float light=std::clamp(.50f-.42f*x-.56f*y,0.f,1.f);
    const float shoulder=smooth(.76f,.83f,r);
    v=v*(1.f-shoulder)+(13.f+47.f*light)*shoulder;
    v+=smooth(.79f,.816f,r)*(1.f-smooth(.834f,.861f,r))*(10.f+23.f*light);
    v-=smooth(.745f,.767f,r)*(1.f-smooth(.78f,.80f,r))*3.f;
    const float well=smooth(.865f,.925f,r);
    v=v*(1.f-well)+(5.f+10.f*light)*well;
    v+=smooth(.958f,.993f,r)*(4.f+12.f*light);
    const auto u=[](float q){return static_cast<std::uint8_t>(std::lround(std::clamp(q,0.f,255.f)));};
    return {u(v*.99f),u(v),u(v*1.015f),u(255.f*coverage)};
}
} // namespace skellytune::dial
