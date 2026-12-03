#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

// Experimental UI-only software renderer of actual Blender geometry.
// It is independent of audio processing, JUCE, GPU drivers and host contexts.
namespace skellytune::rig3d {
struct Vec { float x{},y{},z{}; Vec operator+(Vec b)const{return{x+b.x,y+b.y,z+b.z};} Vec operator-(Vec b)const{return{x-b.x,y-b.y,z-b.z};} Vec operator*(float f)const{return{x*f,y*f,z*f};} };
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec norm(Vec a){return a*(1/std::sqrt(std::max(1e-12f,dot(a,a))));}
inline bool finite(Vec a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
struct Matrix {
    std::array<float,9> m{1,0,0,0,1,0,0,0,1}; Vec t{};
    Vec dir(Vec p)const{return{m[0]*p.x+m[1]*p.y+m[2]*p.z,m[3]*p.x+m[4]*p.y+m[5]*p.z,m[6]*p.x+m[7]*p.y+m[8]*p.z};}
    Vec point(Vec p)const{return dir(p)+t;}
    Matrix operator*(const Matrix& b)const{Matrix r;for(int y=0;y<3;++y)for(int x=0;x<3;++x){r.m[y*3+x]=0;for(int k=0;k<3;++k)r.m[y*3+x]+=m[y*3+k]*b.m[k*3+x];}r.t=point(b.t);return r;}
};
inline Matrix rotation(Vec pivot,Vec angles){
    float a=std::cos(angles.x),b=std::sin(angles.x),c=std::cos(angles.y),d=std::sin(angles.y),e=std::cos(angles.z),f=std::sin(angles.z);
    Matrix rx{{1,0,0,0,a,-b,0,b,a}},ry{{c,0,d,0,1,0,-d,0,c}},rz{{e,-f,0,f,e,0,0,0,1}};
    auto r=rz*ry*rx;r.t=pivot-r.dir(pivot);return r;
}
struct Bone {std::int32_t parent;Vec pivot;};
struct Vertex {Vec p,n,base;std::array<std::uint8_t,4> ids;std::array<float,4> w;};
struct Tri {std::uint32_t a,b,c;};
static_assert(sizeof(Bone)==16&&sizeof(Vertex)==56&&sizeof(Tri)==12);
struct Model {
    std::vector<Bone> bones;std::vector<Vertex> vertices;std::vector<Tri> tris;
    bool load(const void* ptr,std::size_t size){
        if(!ptr||size<16)return false;
        const auto* p=static_cast<const std::uint8_t*>(ptr);if(std::memcmp(p,"SK3D",4))return false;
        std::uint32_t counts[3];std::memcpy(counts,p+4,12);auto [nb,nv,nt]=counts;
        if(nb!=14||nv==0||nv>100000||nt==0||nt>200000||size!=16+nb*sizeof(Bone)+nv*sizeof(Vertex)+nt*sizeof(Tri))return false;
        Model tmp;tmp.bones.resize(nb);tmp.vertices.resize(nv);tmp.tris.resize(nt);p+=16;
        std::memcpy(tmp.bones.data(),p,nb*sizeof(Bone));p+=nb*sizeof(Bone);std::memcpy(tmp.vertices.data(),p,nv*sizeof(Vertex));p+=nv*sizeof(Vertex);std::memcpy(tmp.tris.data(),p,nt*sizeof(Tri));
        for(unsigned i=0;i<nb;++i){auto b=tmp.bones[i];if(b.parent>=int(i)||b.parent< -1||!finite(b.pivot)||(i==0?b.parent!=-1:b.parent<0))return false;}
        for(auto v:tmp.vertices){if(!finite(v.p)||!finite(v.n)||!finite(v.base)||std::abs(v.p.x)>500||std::abs(v.p.y)>500||std::abs(v.p.z)>500)return false;float sum=0;for(int j=0;j<4;++j){if(v.ids[j]>=nb||!std::isfinite(v.w[j])||v.w[j]<0||v.w[j]>1)return false;sum+=v.w[j];}if(std::abs(sum-1)>.002f)return false;}
        for(auto t:tmp.tris)if(t.a>=nv||t.b>=nv||t.c>=nv)return false;
        *this=std::move(tmp);return true;
    }
};
inline std::array<Matrix,14> pose(const Model& model,float activity,float h,double phase,bool reduced){
    std::array<Matrix,14> result{};if(reduced||!std::isfinite(phase)||model.bones.size()!=14)return result;
    if(!std::isfinite(activity)||!std::isfinite(h))return result;
    float q=std::clamp(activity,0.f,1.f)*(1-.28f*std::clamp(h,0.f,1.f)),p=static_cast<float>(phase);
    std::array<Vec,14> angle{};
    angle[0]={q*.035f*std::sin(p*.7f),q*.065f*std::sin(p*.59f),q*.035f*std::sin(p*.9f)};
    angle[1]={q*.10f*std::sin(p*1.41f),q*.17f*std::sin(p*.93f),q*.10f*std::sin(p*1.12f)};
    for(int side=0;side<2;++side){int i=2+6*side;float s=side?1.f:-1.f,o=side?2.17f:.35f;
        angle[i]={q*.23f*std::sin(p*.94f+o),q*.10f*std::sin(p*1.1f+o),-s*q*(.025f+.065f*std::sin(p*.94f+o))};
        angle[i+1]={q*(.10f+.38f*std::sin(p*1.31f+o)),q*.14f*std::sin(p*1.07f+o),-s*q*(.035f+.10f*std::sin(p*1.31f+o))};
        angle[i+2]={q*.14f*std::sin(p*1.83f+o),q*.16f*std::sin(p*1.5f+o),q*.075f*std::sin(p*1.83f+o)};
        angle[i+3]={q*.19f*std::sin(p*.71f+o),q*.04f*std::sin(p*.55f+o),-s*q*(.034f+.034f*std::sin(p*.71f+o))};
        angle[i+4]={q*(.08f+.22f*std::sin(p*1.09f+o)),0,s*q*.075f*std::sin(p*1.09f+o)};
        angle[i+5]={q*.15f*std::sin(p*1.42f+o),q*.06f*std::sin(p*.98f+o),q*.075f*std::sin(p*1.42f+o)};
    }
    for(int i=0;i<14;++i){auto b=model.bones[i];auto local=rotation(b.pivot,angle[i]);if(i==1){local.t.y-=q*5.5f*std::abs(std::sin(p*1.54f));local.t.x+=q*1.8f*std::sin(p*.94f);}result[i]=b.parent<0?local:result[b.parent]*local;}
    return result;
}
struct Shaded {Vec p,color;};
inline Shaded skin(const Vertex& v,const std::array<Matrix,14>& transforms,float spill){
    Vec p{},n{};for(int i=0;i<4;++i)if(v.w[i]>0){p=p+transforms[v.ids[i]].point(v.p)*v.w[i];n=n+transforms[v.ids[i]].dir(v.n)*v.w[i];}n=norm(n);
    const float key=std::max(0.f,dot(n,norm({-.48f,-.68f,-.55f}))),fill=std::max(0.f,dot(n,norm({.68f,.13f,-.66f}))),rim=std::max(0.f,dot(n,norm({.52f,-.28f,.78f})));
    const float a=.25f+.68f*key+.16f*fill;float rimGain=.16f+spill*.24f;
    Vec color{v.base.x*a+.04f*rim,v.base.y*a+rimGain*rim,v.base.z*a+.035f*rim};
    return {p,color};
}
inline float edge(Vec a,Vec b,Vec c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);}
class Renderer {
public:
    explicit Renderer(int n=256):n_(std::clamp(n,64,512)),depth_(n_*n_),rgba(n_*n_*4){}
    bool render(const Model& model,float activity,float h,double phase,bool reduced){
        if(model.bones.size()!=14||model.vertices.empty())return false;
        const auto t=pose(model,activity,h,phase,reduced);const float scale=n_/280.f;
        vertices_.resize(model.vertices.size());
        for(size_t i=0;i<vertices_.size();++i){vertices_[i]=skin(model.vertices[i],t,activity);vertices_[i].p.x*=scale;vertices_[i].p.y*=scale;}
        std::fill(depth_.begin(),depth_.end(),std::numeric_limits<float>::infinity());std::fill(rgba.begin(),rgba.end(),0);
        for(auto tri:model.tris){auto a=vertices_[tri.a],b=vertices_[tri.b],c=vertices_[tri.c];float area=edge(a.p,b.p,c.p);if(std::abs(area)<.001f)continue;
            const int x0=std::max(0,int(std::floor(std::min({a.p.x,b.p.x,c.p.x})))),x1=std::min(n_-1,int(std::ceil(std::max({a.p.x,b.p.x,c.p.x}))));
            const int y0=std::max(0,int(std::floor(std::min({a.p.y,b.p.y,c.p.y})))),y1=std::min(n_-1,int(std::ceil(std::max({a.p.y,b.p.y,c.p.y}))));
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){Vec p{x+.5f,y+.5f,0};float u=edge(b.p,c.p,p)/area,v=edge(c.p,a.p,p)/area,w=1-u-v;if(u<0||v<0||w<0)continue;
                float z=u*a.p.z+v*b.p.z+w*c.p.z;int i=y*n_+x;if(z>=depth_[i])continue;depth_[i]=z;auto col=a.color*u+b.color*v+c.color*w;
                auto byte=[](float linear){return std::uint8_t(std::clamp(std::sqrt(std::max(0.f,linear))*255.f,0.f,255.f)+.0f);};
                rgba[i*4]=byte(col.x);rgba[i*4+1]=byte(col.y);rgba[i*4+2]=byte(col.z);rgba[i*4+3]=255;
            }
        }
        return true;
    }
    int size()const{return n_;}
private:
    int n_;std::vector<float> depth_;std::vector<Shaded> vertices_;
public:
    std::vector<std::uint8_t> rgba;
};
} // namespace skellytune::rig3d
