// Exact Skelliere release-candidate metal shading, 11270be7.
#pragma once
#include <algorithm>
#include <cmath>
namespace skl::ui::metal {
inline float sat(float x){return std::clamp(x,0.f,1.f);}
inline float smooth(float a,float b,float x){const float t=sat((x-a)/(b-a));return t*t*(3.f-2.f*t);}
struct CapSample { float brightness,edge; };
// A turned-metal face with anisotropic reflections, a wide curved chamfer,
// and narrow occlusion at the physical edge. No separate decorative ring.
inline CapSample cap(float r,float angle,float original){
    const float dir=std::cos(2.f*(angle+1.85f+.24f*(r-.55f)));
    const float spec=std::pow(std::max(0.f,dir),1.15f); // broad softbox reflection
    const float az=std::cos(angle+2.20f);
    const float fade=smooth(0.f,.34f,r);
    const float grain=fade*(.014f*std::sin(r*810.f)+.008f*std::sin(r*1337.f));
    float v=.38f+.25f*original+.075f*(1.f-r*r)+fade*(.155f*dir+.19f*spec+.11f*az)+grain;
    const float bevel=smooth(.84f,.94f,r);
    v=v*(1.f-bevel)+bevel*(.46f+.34f*az+.13f*spec);
    const float edge=smooth(.958f,.995f,r);
    v=v*(1.f-edge)+edge*(.14f+.12f*std::max(0.f,az));
    return {sat(v),edge};
}
// Black PVD-coated gunmetal: compress the bronze reflectance without crushing
// the midtones. Preserve directional machining and a restrained polished chamfer.
inline float gunmetal(float v) {
    v=sat(v);
    return .048f+.22f*v+.18f*v*v;
}
// Raised, satin top with a continuous turned bevel. The outer edge is darker
// than the machined shoulder; fixed directional lighting makes the geometry read.
inline float sculptedCap(float r,float angle,float original) {
    const float top=gunmetal(cap(r,angle,original).brightness);
    const float light=.5f+.5f*std::cos(angle+2.05f);
    const float bevel=smooth(.825f,.885f,r)*(1.f-smooth(.91f,.975f,r));
    const float edge=smooth(.955f,.995f,r);
    const float lathe=(1.f-smooth(.78f,.84f,r))*.004f*std::sin(r*360.f);
    return sat((top+lathe+bevel*(.025f+.17f*light))*(1.f-edge)+edge*(.055f+.045f*light));
}
inline float engravingScale(float r){return .72f+.28f*smooth(.29f,.52f,r);}
inline float engravingWeight(float r,float alpha){return (1.f-smooth(.36f,.46f,r))*(1.f-smooth(.25f,.93f,alpha));}
}
