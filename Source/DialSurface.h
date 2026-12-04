#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace skellytune::dial {
struct Pixel {std::uint8_t r,g,b,a;};
inline float smooth(float lo,float hi,float v) noexcept {
    const float t=std::clamp((v-lo)/(hi-lo),0.f,1.f);return t*t*(3.f-2.f*t);
}
// Fixed studio lighting on a machined, recessed hardware knob. The face is
// broad and flat, with a narrow diamond-cut bevel and a dark fluted grip.
inline Pixel surface(float x,float y,float pixelWidth) noexcept {
    const float r=std::hypot(x,y);
    const float coverage=std::clamp((1.f-r)/pixelWidth+.5f,0.f,1.f);
    if(coverage<=0)return {0,0,0,0};
    const float a=std::atan2(y,x);
    const float light=std::clamp(.50f-.37f*std::cos(a)-.40f*std::sin(a),0.f,1.f);
    // Outer socket, black rubber isolation ring and chamfered metal shoulder.
    float v=7.f+4.f*light;
    if(r>.92f) {
        v=8.f+18.f*light*smooth(.92f,.965f,r);
        v+=16.f*light*(1.f-smooth(.985f,1.f,r))*smooth(.965f,.985f,r);
    }
    if(r<.86f) {
        // 30 tool-cut flutes on the grip. Fade details that are smaller
        // than a pixel so the miniature formant dial does not alias.
        const float fluteStrength=1.f-smooth(.025f,.085f,pixelWidth);
        const float wave=.5f+.5f*std::cos(30.f*a);
        const float grip=18.f+24.f*light+fluteStrength*(10.f*wave+18.f*std::pow(wave,5.f)*light);
        const float outer=smooth(.81f,.86f,r);
        v=grip*(1.f-outer)+(8.f+5.f*light)*outer;
        const float bevel=smooth(.60f,.665f,r)*(1.f-smooth(.69f,.735f,r));
        v+=bevel*(26.f+49.f*light);
        const float face=1.f-smooth(.60f,.645f,r);
        // Fine concentric turning marks, subtle graphite/silver contrast.
        const float finish=1.f-smooth(.025f,.07f,pixelWidth);
        const float grain=finish*(1.7f*std::sin(390.f*r)+.9f*std::sin(211.f*r+3.f*a));
        const float reflection=std::exp(-((x+.19f)*(x+.19f)*3.0f+(y+.34f)*(y+.34f)*13.f));
        const float top=23.f+17.f*(.5f-.5f*y)+19.f*reflection+grain;
        v=v*(1.f-face)+top*face;
        v-=7.f*smooth(.56f,.64f,r)*(1.f-smooth(.65f,.71f,r));
    }
    const auto u=[](float q){return static_cast<std::uint8_t>(std::lround(std::clamp(q,0.f,255.f)));};
    return {u(v*.97f),u(v),u(v*1.02f),u(255.f*coverage)};
}
} // namespace skellytune::dial
