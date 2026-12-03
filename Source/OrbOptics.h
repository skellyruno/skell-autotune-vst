#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Orthographic ray trace through the front half of a concentric hollow glass
// shell. The character and electrical effects are on a registered interior
// plane. This is a UI-only thin-shell approximation, not a full ray tracer.
namespace skellytune::optics {
struct Ray { double x,z; };
inline double dot(Ray a,Ray b) noexcept { return a.x*b.x+a.z*b.z; }
inline Ray operator+(Ray a,Ray b) noexcept { return {a.x+b.x,a.z+b.z}; }
inline Ray operator*(Ray a,double b) noexcept { return {a.x*b,a.z*b}; }
inline bool refract(Ray incident,Ray normal,double eta,Ray& out) noexcept {
    const double c=-dot(incident,normal), k=1-eta*eta*(1-c*c);
    if(k<0) return false;
    out=incident*eta+normal*(eta*c-std::sqrt(k)); return true;
}
struct Sample { float radius=0, transmission=0; };
inline Sample trace(double r) noexcept {
    constexpr double outer=122, inner=117.5, ior=1.46;
    if(!std::isfinite(r)||r<0||r>=inner) return {};
    const Ray p{r,std::sqrt(outer*outer-r*r)};
    Ray glass{},air{};
    if(!refract({0,-1},p*(1/outer),1/ior,glass))return {};
    const double b=dot(p,glass),d=b*b-(outer*outer-inner*inner);
    if(d<=0)return {};
    const Ray hit=p+glass*(-b-std::sqrt(d));
    if(!refract(glass,hit*(1/inner),ior,air)||air.z>=-1e-8)return {};
    // Registered figure plane lies 24 design units behind the sphere centre.
    const double projected=hit.x-(hit.z+24.0)*air.x/air.z;
    // Bound the transition at the rim, where the planar interior model is
    // invalid. A physical Schlick reflection term darkens grazing rays.
    const double c=std::sqrt(1-(r/outer)*(r/outer));
    const double f0=std::pow((ior-1)/(ior+1),2), one=1-c;
    const double fresnel=f0+(1-f0)*one*one*one*one*one;
    const double edge=std::clamp((inner-r)/7.0,0.0,1.0);
    return {static_cast<float>(std::clamp(projected,0.,140.)),static_cast<float>((1-fresnel)*edge*edge*(3-2*edge))};
}
struct Tap { std::uint16_t x=0,y=0; std::uint8_t fx=0,fy=0,gain=0; };
class Lens {
public:
    explicit Lens(int n):size_(n) {
        if(n<2||n>2048){size_=0;return;}
        taps_.resize(static_cast<size_t>(n)*n);
        for(int y=0;y<n;++y)for(int x=0;x<n;++x){
            const double dx=(x+.5)*280/n-140,dy=(y+.5)*280/n-140,r=std::hypot(dx,dy);
            const auto s=trace(r); if(s.transmission<=0)continue;
            const double scale=r>1e-8?s.radius/r:1;
            const double sx=std::clamp((140+dx*scale)*n/280-.5,0.,double(n-1));
            const double sy=std::clamp((140+dy*scale)*n/280-.5,0.,double(n-1));
            const int ix=std::min(n-2,int(sx)),iy=std::min(n-2,int(sy));
            taps_[static_cast<size_t>(y)*n+x]={static_cast<std::uint16_t>(ix),static_cast<std::uint16_t>(iy),
                static_cast<std::uint8_t>(std::lround((sx-ix)*255)),static_cast<std::uint8_t>(std::lround((sy-iy)*255)),
                static_cast<std::uint8_t>(std::lround(s.transmission*255))};
        }
    }
    int size()const noexcept{return size_;}
    bool apply(const std::uint8_t*src,int ss,std::uint8_t*dst,int ds)const noexcept {
        if(!src||!dst||src==dst||size_<2||ss<size_*4||ds<size_*4)return false;
        for(int y=0;y<size_;++y)for(int x=0;x<size_;++x){
            const auto& t=taps_[static_cast<size_t>(y)*size_+x]; auto* out=dst+y*ds+4*x;
            if(!t.gain){out[0]=out[1]=out[2]=out[3]=0;continue;}
            const auto* a=src+t.y*ss+t.x*4; const auto* b=a+ss;
            const unsigned fx=t.fx,fy=t.fy,g=t.gain;
            for(int c=0;c<4;++c){
                const unsigned top=(a[c]*(255-fx)+a[c+4]*fx+127)/255;
                const unsigned bot=(b[c]*(255-fx)+b[c+4]*fx+127)/255;
                const unsigned value=(top*(255-fy)+bot*fy+127)/255;
                out[c]=static_cast<std::uint8_t>((value*g+127)/255);
            }
        }
        return true;
    }
private:
    int size_;std::vector<Tap> taps_;
};
} // namespace skellytune::optics
