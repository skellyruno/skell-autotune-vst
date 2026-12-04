#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::dial {
struct Pixel {std::uint8_t r,g,b,a;};
inline float smooth(float lo,float hi,float v) noexcept {
    const float t=std::clamp((v-lo)/(hi-lo),0.f,1.f);return t*t*(3.f-2.f*t);
}
inline Pixel surface(float x,float y,float pixelWidth) noexcept {
    const float r=std::hypot(x,y);
    const float coverage=std::clamp((1.f-r)/pixelWidth+.5f,0.f,1.f);
    if(coverage<=0)return {0,0,0,0};
    // Continuous crowned black ceramic face with broad studio illumination.
    // No concentric chrome bands, saw teeth or radial starburst texture.
    const float nx=x*.74f,ny=y*.74f,nz=std::sqrt(std::max(0.f,1.f-nx*nx-ny*ny));
    const float diffuse=std::max(0.f,-.36f*nx-.58f*ny+.73f*nz);
    const float spec=std::pow(std::max(0.f,-.22f*nx-.35f*ny+.91f*nz),28.f);
    float v=12.f+35.f*diffuse+34.f*spec;
    v+=2.f*std::sin(53.f*x+21.f*y)*std::sin(41.f*y-19.f*x);
    // Rolled edge casts a soft shadow into a single recessed mounting well.
    const float edge=smooth(.70f,.83f,r);
    const float highlight=std::clamp(.53f-.34f*x-.48f*y,0.f,1.f);
    v=v*(1.f-edge)+(14.f+32.f*highlight)*edge;
    const float shoulder=smooth(.78f,.83f,r)*(1.f-smooth(.84f,.90f,r));
    v+=shoulder*(20.f+34.f*highlight);
    const float well=smooth(.865f,.915f,r);
    v=v*(1.f-well)+(6.f+7.f*highlight)*well;
    v+=smooth(.955f,.985f,r)*(10.f+25.f*highlight);
    const auto u=[](float q){return static_cast<std::uint8_t>(std::lround(std::clamp(q,0.f,255.f)));};
    return {u(v*.95f),u(v),u(v*.97f),u(255.f*coverage)};
}
} // namespace skellytune::dial
