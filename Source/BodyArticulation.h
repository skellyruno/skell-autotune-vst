#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

// UI-only planar skinning of registered Blender body renders. Coordinates
// use the existing 280px orb. Hierarchical joints share the same pivots;
// continuous spatial weights soften bends without gaps or sprite crossfades.
namespace skellytune::articulation {
struct Point { float x=0,y=0; };
inline Point mix(Point a, Point b, float t) noexcept { return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t}; }
inline float ramp(float a,float b,float x) noexcept { const float t=std::clamp((x-a)/(b-a),0.f,1.f); return t*t*(3-2*t); }
struct Rotation {
    Point pivot{}; float c=1,s=0;
    Rotation()=default;
    Rotation(Point p,float angle):pivot(p),c(std::cos(angle)),s(std::sin(angle)) {}
    Point apply(Point p) const noexcept { const float x=p.x-pivot.x,y=p.y-pivot.y; return {pivot.x+c*x-s*y,pivot.y+s*x+c*y}; }
};
struct Chain { Rotation root, middle, tip; };
struct Pose { std::array<Chain,2> arms,legs; bool still=true; };
inline Pose pose(float activity,float motion,float h,double phase,bool reduced) noexcept {
    Pose result;
    const float drive=reduced?0.f:std::clamp(std::max(activity,motion),0.f,1.f);
    if (drive<.003f || !std::isfinite(phase)) return result;
    result.still=false;
    const float p=static_cast<float>(phase), flesh=std::clamp(h,0.f,1.f);
    const float gain=drive*(1.f-.24f*flesh);
    for(int i=0;i<2;++i) {
        const float s=i==0?-1.f:1.f;
        const float offset=i==0?.35f:2.17f;
        result.arms[i]={Rotation({140+s*26,97},-s*gain*(.025f+.065f*std::sin(.94f*p+offset))),
            Rotation({140+s*38,137},-s*gain*(.035f+.10f*std::sin(1.31f*p+offset))),
            Rotation({140+s*43,176},gain*.075f*std::sin(1.83f*p+offset))};
        result.legs[i]={Rotation({140+s*10,164},-s*gain*(.034f+.034f*std::sin(.71f*p+offset))),
            Rotation({140+s*14,197},s*gain*.075f*std::sin(1.09f*p+offset)),
            Rotation({140+s*18,231},gain*.075f*std::sin(1.42f*p+offset))};
    }
    return result;
}
inline Point deform(Point q,const Pose& p) noexcept {
    if(p.still) return q;
    const float dx=q.x-140, ax=std::abs(dx), y=q.y;
    const auto& arm=p.arms[dx<0?0:1];
    const auto& leg=p.legs[dx<0?0:1];
    // The roots blend into the chest/pelvis. Distal rotations are applied
    // before parent rotations, so the elbow/knee and wrist/ankle follow.
    Point a=mix(q,arm.tip.apply(q),ramp(168,184,y));
    a=mix(a,arm.middle.apply(a),ramp(128,146,y));
    a=arm.root.apply(a);
    const float armInner=21.f+std::clamp((y-101.f)*.11f,0.f,10.f);
    const float armWeight=ramp(armInner,armInner+20,ax)*ramp(87,106,y)*(1-ramp(193,246,y));
    Point b=mix(q,leg.tip.apply(q),ramp(224,238,y));
    b=mix(b,leg.middle.apply(b),ramp(187,207,y));
    b=leg.root.apply(b);
    const float legWeight=ramp(152,175,y)*ramp(0,14,ax)*(1-ramp(26,47+14*ramp(190,220,y),ax));
    return {q.x+armWeight*(a.x-q.x)+legWeight*(b.x-q.x),q.y+armWeight*(a.y-q.y)+legWeight*(b.y-q.y)};
}
inline float cross(Point a,Point b,Point c) noexcept {return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);}
constexpr int nx=37,ny=45;
inline Point rest(int x,int y) noexcept {return {68.f+4*x,70.f+4*y};}
using Mesh=std::array<Point,nx*ny>;
inline Mesh mesh(const Pose& p) noexcept {
    Mesh result{};
    for(int y=0;y<ny;++y) for(int x=0;x<nx;++x) result[y*nx+x]=deform(rest(x,y),p);
    return result;
}
// Rasterize a fixed triangulated texture mesh. Raw pixels are four-byte
// premultiplied RGBA/ARGB (channel order is preserved); no heap, no GPU.
// Only the body sprite is deformed. The skull/glass are rendered separately.
inline bool warp(const std::uint8_t* src,int ss,std::uint8_t* dst,int ds,int n,const Pose& p) noexcept {
    if(!src||!dst||src==dst||n<2||ss<n*4||ds<n*4) return false;
    if(p.still) {for(int y=0;y<n;++y) std::memcpy(dst+y*ds,src+y*ss,n*4);return true;}
    for(int y=0;y<n;++y) std::memset(dst+y*ds,0,n*4);
    const auto m=mesh(p); const float scale=n/280.f;
    const auto pixel=[scale](Point q){return Point{q.x*scale-.5f,q.y*scale-.5f};};
    auto triangle=[&](int ia,int ib,int ic,Point ra,Point rb,Point rc) {
        const Point a=pixel(m[ia]),b=pixel(m[ib]),c=pixel(m[ic]);
        const float area=cross(a,b,c); if(area<.001f) return false;
        ra=pixel(ra);rb=pixel(rb);rc=pixel(rc);
        // Visit only sample centres within the triangle, including a
        // conservative extension for the barycentric edge tolerance.
        const float minX=std::min({a.x,b.x,c.x}),maxX=std::max({a.x,b.x,c.x});
        const float minY=std::min({a.y,b.y,c.y}),maxY=std::max({a.y,b.y,c.y});
        const float padX=.0002f*(maxX-minX)+.0001f,padY=.0002f*(maxY-minY)+.0001f;
        const int x0=std::max(0,static_cast<int>(std::ceil(minX-padX)));
        const int x1=std::min(n-1,static_cast<int>(std::floor(maxX+padX)));
        const int y0=std::max(0,static_cast<int>(std::ceil(minY-padY)));
        const int y1=std::min(n-1,static_cast<int>(std::floor(maxY+padY)));
        const float inv=1.f/area;
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            const Point q{static_cast<float>(x),static_cast<float>(y)};
            const float u=cross(b,c,q)*inv,v=cross(c,a,q)*inv,w=1-u-v;
            if(u<-.0001f||v<-.0001f||w<-.0001f) continue;
            const float sx=std::clamp(u*ra.x+v*rb.x+w*rc.x,0.f,static_cast<float>(n-1));
            const float sy=std::clamp(u*ra.y+v*rb.y+w*rc.y,0.f,static_cast<float>(n-1));
            const int ix=static_cast<int>(sx),iy=static_cast<int>(sy),jx=std::min(ix+1,n-1),jy=std::min(iy+1,n-1);
            const float fx=sx-ix,fy=sy-iy;
            auto* d=dst+y*ds+x*4;
            for(int k=0;k<4;++k) {
                const float top=src[iy*ss+ix*4+k]*(1-fx)+src[iy*ss+jx*4+k]*fx;
                const float bottom=src[jy*ss+ix*4+k]*(1-fx)+src[jy*ss+jx*4+k]*fx;
                d[k]=static_cast<std::uint8_t>(top*(1-fy)+bottom*fy+.5f);
            }
        }
        return true;
    };
    for(int y=0;y<ny-1;++y) for(int x=0;x<nx-1;++x) {
        const int a=y*nx+x,b=a+1,c=a+nx,d=c+1;
        if(!triangle(a,b,c,rest(x,y),rest(x+1,y),rest(x,y+1))||
           !triangle(b,d,c,rest(x+1,y),rest(x+1,y+1),rest(x,y+1))) return false;
    }
    return true;
}
} // namespace skellytune::articulation
