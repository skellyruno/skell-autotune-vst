#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::dial {
struct Pixel {std::uint8_t r,g,b,a;};
inline float smooth(float lo,float hi,float v) noexcept {
    const float t=std::clamp((v-lo)/(hi-lo),0.f,1.f);return t*t*(3.f-2.f*t);
}
// Original da28a66 crowned black ceramic, with a quieter rolled lip and satin finish.
inline Pixel surface(float x,float y,float pixelWidth) noexcept {
    const float r=std::hypot(x,y);
    const float coverage=std::clamp((1.f-r)/pixelWidth+.5f,0.f,1.f);
    if(coverage<=0)return {0,0,0,0};
    const float nx=x*.70f,ny=y*.70f,nz=std::sqrt(std::max(0.f,1.f-nx*nx-ny*ny));
    const float diffuse=std::max(0.f,-.36f*nx-.58f*ny+.73f*nz);
    const float spec=std::pow(std::max(0.f,-.22f*nx-.35f*ny+.91f*nz),18.f);
    float v=11.f+31.f*diffuse+29.f*spec;
    const float grain=1.f-smooth(.018f,.055f,pixelWidth);
    v+=grain*1.2f*std::sin(53.f*x+21.f*y)*std::sin(41.f*y-19.f*x);
    const float highlight=std::clamp(.53f-.34f*x-.48f*y,0.f,1.f);
    const float edge=smooth(.76f,.855f,r);
    v=v*(1.f-edge)+(12.f+24.f*highlight)*edge;
    const float shoulder=smooth(.81f,.85f,r)*(1.f-smooth(.865f,.91f,r));
    v+=shoulder*(12.f+28.f*highlight);
    const float well=smooth(.885f,.945f,r);
    v=v*(1.f-well)+(5.f+7.f*highlight)*well;
    v+=smooth(.965f,.992f,r)*(7.f+15.f*highlight);
    const auto u=[](float q){return static_cast<std::uint8_t>(std::lround(std::clamp(q,0.f,255.f)));};
    return {u(v*.96f),u(v),u(v*.98f),u(255.f*coverage)};
}
} // namespace skellytune::dial
