#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace skellytune::orbmotion {
constexpr double cycle=628.31853071795864769; // 100 * 2pi: editor phase wrap
constexpr int frames=940;
inline float smooth(float a,float b,float x) noexcept {
    const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);
}
inline float boltGain(int bolt,float activity) noexcept {
    if(!std::isfinite(activity))return 0;
    if(bolt==0)return smooth(.10f,.20f,activity);
    if(bolt==1)return smooth(.32f,.46f,activity);
    if(bolt==2)return smooth(.67f,.82f,activity);
    return 0;
}
inline float jitter(double phase,int bolt,int node,int salt) noexcept {
    if(!std::isfinite(phase))return 0;
    double time=std::fmod(phase,cycle);if(time<0)time+=cycle;
    time*=frames/cycle;
    const int frame=std::min(frames-1,static_cast<int>(time));
    const float f=static_cast<float>(time-frame),blend=f*f*(3.f-2.f*f);
    const auto seed=static_cast<std::uint32_t>(node)*173u+static_cast<std::uint32_t>(bolt)*7919u+static_cast<std::uint32_t>(salt)*104729u;
    const auto hash=[](std::uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return static_cast<float>(x&65535u)/32767.5f-1.f;};
    const float a=hash(seed+static_cast<std::uint32_t>(frame)*65537u),b=hash(seed+static_cast<std::uint32_t>((frame+1)%frames)*65537u);
    return a+(b-a)*blend;
}
} // namespace skellytune::orbmotion
