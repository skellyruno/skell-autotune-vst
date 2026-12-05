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
constexpr int baseBones=14, boneCount=44;
struct Bone {std::int32_t parent;Vec pivot;};
struct Vertex {Vec p,n,base;std::array<std::uint8_t,4> ids;std::array<float,4> w;};
struct Tri {std::uint32_t a,b,c;};
static_assert(sizeof(Bone)==16&&sizeof(Vertex)==56&&sizeof(Tri)==12);
struct Model {
    std::vector<Bone> bones;std::vector<Vertex> vertices;std::vector<Tri> tris;
    // One indexed layered mesh: bone vertices contract inward; skin vertices
    // grow from the underlying anatomical axes. No two-frame compositing.
    std::vector<Vec> anchors;
    size_t boneVertices=0,boneTriangles=0;
    bool morph()const noexcept{return anchors.size()==vertices.size()&&!anchors.empty();}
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
inline float smooth(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
struct Digit { Vec a,b; };
inline Digit digit(int side,int d){
    const float s=side?1.f:-1.f,x=140+s*43;
    constexpr float offsets[4]={-2.7f,-.95f,.9f,2.7f}, length[4]={6.5f,8.4f,8.f,5.8f};
    if(d==4)return {{x-s*2,178,-1.75f},{x-s*5.7f,185.1f,-3.75f}};
    return {{x+s*offsets[d],184,-1.25f},{x+s*(offsets[d]*1.22f+.25f),184+length[d],-2.35f}};
}
inline Vec axisPoint(Vec p,Vec a,Vec b){const auto d=b-a;return a+d*std::clamp(dot(p-a,d)/std::max(.001f,dot(d,d)),0.f,1.f);}
inline void addDigitBones(Model& model){
    for(int side=0;side<2;++side)for(int d=0;d<5;++d){const auto f=digit(side,d);int parent=4+side*6;
        for(int j=0;j<3;++j){const int id=static_cast<int>(model.bones.size());model.bones.push_back({parent,f.a+(f.b-f.a)*(j*.34f)});parent=id;}}
    for(auto& v:model.vertices){const auto p=v.p;const int side=p.x>140?1:0;const float handX=140+(side?43.f:-43.f);
        if(p.y<176||p.y>196||std::abs(p.x-handX)>8)continue;
        int best=-1;float dist=100.f,t=0;
        for(int d=0;d<5;++d){auto f=digit(side,d);Vec axis=f.b-f.a;float u=dot(p-f.a,axis)/dot(axis,axis);auto q=p-(f.a+axis*std::clamp(u,0.f,1.f));float ds=q.x*q.x+q.y*q.y+.16f*q.z*q.z;
            if(ds<dist&&u>-.22f&&u<1.5f){dist=ds;best=d;t=u;}}
        if(best<0||dist>6.25f)continue;
        const float amount=smooth(-.12f,.20f,t)*(1-smooth(2.25f,6.25f,dist));if(amount<.001f)continue;
        const float mid=smooth(.25f,.43f,t),tip=smooth(.59f,.79f,t);const int id=14+side*15+best*3;
        v.ids={static_cast<std::uint8_t>(4+side*6),static_cast<std::uint8_t>(id),static_cast<std::uint8_t>(id+1),static_cast<std::uint8_t>(id+2)};
        v.w={1-amount,amount*(1-mid),amount*mid*(1-tip),amount*mid*tip};
    }
}
inline Vec growthAnchor(const Vertex& v){
    const auto p=v.p;const float s=p.x<140?-1.f:1.f;const int side=s>0?1:0;Vec result{};
    for(int j=0;j<4;++j){int id=v.ids[j];Vec a{140,p.y,0};
        if(id>=14){auto f=digit(side,((id-14)%15)/3);a=axisPoint(p,f.a,f.b);}
        else if(id==1)a={140,p.y,0};
        else if(id>=2){switch((id-2)%6){
            case 0:a=axisPoint(p,{140+s*26,97,0},{140+s*38,137,1.25f});break;
            case 1:a=axisPoint(p,{140+s*38,137,1.25f},{140+s*43,176,-.5f});break;
            case 2:a={140+s*43,p.y,-1};break;
            case 3:a=axisPoint(p,{140+s*10,164,0},{140+s*14,197,.75f});break;
            case 4:a=axisPoint(p,{140+s*14,197,.75f},{140+s*18,231,0});break;
            case 5:a={p.x,233,-2};break;}}
        result=result+a*v.w[j];
    }return result;
}
inline Model assembleMorph(const Model& skeleton,const Model& flesh){
    if(skeleton.bones.size()!=baseBones||flesh.bones.size()!=baseBones)return {};
    Model model=skeleton;model.boneVertices=model.vertices.size();model.boneTriangles=model.tris.size();
    model.vertices.insert(model.vertices.end(),flesh.vertices.begin(),flesh.vertices.end());
    const auto offset=static_cast<std::uint32_t>(model.boneVertices);
    for(auto t:flesh.tris)model.tris.push_back({t.a+offset,t.b+offset,t.c+offset});
    addDigitBones(model);model.anchors.reserve(model.vertices.size());
    for(auto v:model.vertices)model.anchors.push_back(growthAnchor(v));
    return model;
}
inline Vec morphPosition(const Model& model,size_t i,float h){
    const auto p=model.vertices[i].p;if(!model.morph())return p;
    auto a=model.anchors[i];
    // The skull transitions before the extremities. Regional overlapping
    // growth curves prevent a lingering skull atop an already human torso.
    const float head=1.f-smooth(76.f,94.f,p.y);
    const float chest=(1.f-smooth(140.f,162.f,p.y))*smooth(83.f,99.f,p.y)*(1.f-smooth(21.f,35.f,std::abs(p.x-140)));
    const float fleshAmount=smooth(0.f,1.f,h)+(smooth(.02f,.68f,h)-smooth(0.f,1.f,h))*head;
    if(i<model.boneVertices)a.y+=(78.f-a.y)*.35f*head;
    const float boneAmount=1.f-smooth(.48f-.18f*chest-.21f*head,1.f-.22f*head-.05f*chest,h);
    const float t=i<model.boneVertices?boneAmount:fleshAmount;
    return a+(p-a)*t;
}
inline float gaussian(float x,float y,float cx,float cy,float sx,float sy){const float a=(x-cx)/sx,b=(y-cy)/sy;return std::exp(-.5f*(a*a+b*b));}
inline Vec expression(Vec p,float h,float activity,float phase){
    if(p.y<41||p.y>77||p.z>0||std::abs(p.x-140)>16)return p;
    const float x=p.x-140,y=p.y,front=smooth(0.f,8.f,-p.z),g=h*activity*front;
    // Subtle asymmetric brow movement, cheek lift and mouth opening. Keep
    // the eye geometry registered; this is expression deformation, not lip sync.
    const float smile=.5f+.5f*std::sin(phase*.73f);
    p.y-=g*.95f*smile*gaussian(std::abs(x),y,4.5f,70.8f,2.3f,1.9f);
    p.y+=g*.60f*std::sin(phase*1.17f)*gaussian(x,y,0,73.6f,3.1f,1.4f);
    p.y-=g*.70f*std::sin(phase*.91f+(x<0?.4f:1.7f))*gaussian(std::abs(x),y,7.1f,51.4f,3.1f,1.6f);
    p.z-=g*.30f*smile*gaussian(std::abs(x),y,9.f,61.f,3.f,3.f);return p;
}
inline std::array<Matrix,boneCount> pose(const Model& model,float activity,float h,double phase,bool reduced){
    std::array<Matrix,boneCount> result{};if(reduced||!std::isfinite(phase)||(model.bones.size()!=baseBones&&model.bones.size()!=boneCount))return result;
    if(!std::isfinite(activity)||!std::isfinite(h))return result;
    float q=std::clamp(activity,0.f,1.f)*(1-.28f*std::clamp(h,0.f,1.f)),p=static_cast<float>(phase);
    std::array<Vec,boneCount> angle{};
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
    for(int i=baseBones;i<static_cast<int>(model.bones.size());++i){const int d=(i-baseBones)%15/3,j=(i-baseBones)%3,side=(i-baseBones)/15;
        const float curl=q*(.12f+.13f*std::sin(p*(1.1f+.13f*d)+d*.84f+side*1.8f));
        angle[i]={curl*(j==0?1.f:.8f),q*.04f*std::sin(p*.9f+d),q*.035f*std::sin(p*1.2f+d*.65f+side)};
    }
    for(int i=0;i<static_cast<int>(model.bones.size());++i){auto b=model.bones[i];auto local=rotation(b.pivot,angle[i]);if(i==1){local.t.y-=q*5.5f*std::abs(std::sin(p*1.54f));local.t.x+=q*1.8f*std::sin(p*.94f);}result[i]=b.parent<0?local:result[b.parent]*local;}
    return result;
}
struct Shaded {Vec p,color;};
struct Surface {Vec p,n;};
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline Surface deformSurface(const Vertex& v,const std::array<Matrix,boneCount>& transforms){
    Vec p{},n{};
    for(int i=0;i<4;++i)if(v.w[i]>0){p=p+transforms[v.ids[i]].point(v.p)*v.w[i];n=n+transforms[v.ids[i]].dir(v.n)*v.w[i];}
    return {p,norm(n)};
}
struct Material {Vec albedo;float roughness;bool skin;};
inline Material materialAt(const Vertex& v){
    const bool flesh=v.base.x>1.42f*v.base.y&&v.base.x>.11f;
    if(!flesh)return {v.base,.43f,false};
    const auto p=v.p;
    const float x=std::abs(p.x-140.f),y=p.y;
    // Stable object-space pigment: capillaries on the cheeks, nose and ears;
    // cooler eye sockets and jaw. Never recompute from animated coordinates.
    const float front=smooth(0.f,7.f,-p.z);
    const float cheeks=front*gaussian(x,y,9.5f,61.f,3.9f,3.4f);
    const float nose=front*gaussian(x,y,1.6f,64.f,2.5f,3.f);
    const float ears=gaussian(x,y,15.7f,58.f,2.5f,5.f);
    const float sockets=front*gaussian(x,y,7.4f,55.f,3.8f,2.3f);
    const float lips=front*gaussian(x,y,2.4f,71.6f,2.7f,1.5f);
    const float pigment=.018f*std::sin(p.x*.69f+p.z*.44f)*std::sin(y*.87f-p.z*.29f)
        +.010f*std::sin(p.x*1.97f+y*2.1f)*std::sin(p.z*2.27f);
    const float blush=.065f*cheeks+.048f*nose+.05f*ears+.06f*lips;
    const float cool=.045f*sockets; // exported pigments already carry orbital shading
    const Vec albedo{std::max(0.f,v.base.x*(1+pigment-cool*.64f)+blush),
        std::max(0.f,v.base.y*(1+pigment-cool)-blush*.10f),
        std::max(0.f,v.base.z*(1+pigment-cool*.38f)+blush*.08f)};
    return {albedo,std::clamp(.51f-.13f*nose-.10f*lips+.04f*cheeks,.34f,.62f),true};
}
inline Vec shadeSurface(Vec n,const Material& m,float spill){
    static const Vec keyLight=norm({-.48f,-.68f,-.55f}),fillLight=norm({.68f,.13f,-.66f}),rimLight=norm({.52f,-.28f,.78f}),halfVector=norm(keyLight+Vec{0,0,-1});
    const float ndl=dot(n,keyLight),key=std::max(0.f,ndl),fill=std::max(0.f,dot(n,fillLight)),rim=std::max(0.f,dot(n,rimLight));
    const float hemi=.12f+.07f*(1.f-std::clamp(n.y,-1.f,1.f));
    // A broad frontal fill on flesh preserves readable facial planes at
    // the tiny native size; leave the established bone lighting untouched.
    const float frontal=std::max(0.f,-n.z);
    const float diffuse=hemi+.63f*key+.19f*fill+(m.skin?.095f+.16f*frontal:0.f);
    const float nh=std::max(0.f,dot(n,halfVector)),nh2=nh*nh,nh4=nh2*nh2,nh8=nh4*nh4,nh16=nh8*nh8;
    // Two roughness lobes approximate skin's broad dielectric highlight and
    // narrower oil sheen without a costly pow() or a metallic plastic finish.
    const float spec=m.skin?(.032f*nh8+.025f*(1-m.roughness)*nh16*nh16):.075f*nh16*nh16;
    const float scatter=m.skin?.065f*smooth(-.48f,.85f,ndl)*(1.f-.35f*key):0.f;
    const float greenRim=.055f+std::clamp(spill,0.f,1.f)*.095f;
    return {m.albedo.x*diffuse+spec+scatter+.018f*rim,
        m.albedo.y*diffuse+spec*.87f+scatter*.27f+greenRim*rim,
        m.albedo.z*diffuse+spec*.79f+scatter*.12f+.018f*rim};
}
inline Shaded skin(const Vertex& v,const std::array<Matrix,boneCount>& transforms,float spill){
    const auto surface=deformSurface(v,transforms);
    return {surface.p,shadeSurface(surface.n,materialAt(v),spill)};
}
inline float edge(Vec a,Vec b,Vec c){return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);}
class Renderer {
public:
    explicit Renderer(int n=256):n_(std::clamp(n,64,512)),depth_(n_*n_),rgba(n_*n_*4){}
    bool render(const Model& model,float activity,float h,double phase,bool reduced){
        if((model.bones.size()!=baseBones&&model.bones.size()!=boneCount)||model.vertices.empty()||!std::isfinite(h)||!std::isfinite(activity))return false;
        h=std::clamp(h,0.f,1.f);activity=std::clamp(activity,0.f,1.f);
        const auto t=pose(model,activity,h,phase,reduced);const float scale=n_/280.f;
        const auto count=model.vertices.size();
        vertices_.resize(count);
        if(materialModel_!=&model||materials_.size()!=count){
            materials_.resize(count);for(size_t i=0;i<count;++i)materials_[i]=materialAt(model.vertices[i]);materialModel_=&model;cachedMorph_=-1.f;
        }
        const size_t v0=model.morph()&&h==1.f?model.boneVertices:0,v1=model.morph()&&h==0.f?model.boneVertices:count;
        const size_t t0=model.morph()&&h==1.f?model.boneTriangles:0,t1=model.morph()&&h==0.f?model.boneTriangles:model.tris.size();
        // Humanize changes the bind surface, not the animation pose. Cache
        // the corrected bind normals until Humanize actually changes. This
        // avoids rebuilding tens of thousands of normals every animated frame.
        if(cachedMorph_!=h||bind_.size()!=count){
            bind_.resize(count);normals_.resize(count);
            for(size_t i=v0;i<v1;++i){bind_[i]=model.vertices[i];bind_[i].p=morphPosition(model,i,h);normals_[i]={};}
            const bool correct=model.morph()&&h>0.f&&h<1.f;
            if(correct)for(size_t i=t0;i<t1;++i){const auto f=model.tris[i];const auto& a=bind_[f.a];const auto& b=bind_[f.b];const auto& c=bind_[f.c];auto n=cross(b.p-a.p,c.p-a.p);if(dot(n,n)<1e-9f)continue;if(dot(n,a.n+b.n+c.n)<0)n=n*(-1.f);normals_[f.a]=normals_[f.a]+n;normals_[f.b]=normals_[f.b]+n;normals_[f.c]=normals_[f.c]+n;}
            const float normalMix=correct?.72f*std::min(1.f,8.f*std::min(h,1.f-h)):0.f;
            if(correct)for(size_t i=v0;i<v1;++i)if(dot(normals_[i],normals_[i])>1e-9f)bind_[i].n=norm(bind_[i].n*(1-normalMix)+norm(normals_[i])*normalMix);
            cachedMorph_=h;
        }
        for(size_t i=v0;i<v1;++i){auto v=bind_[i];if(model.morph()&&i>=model.boneVertices&&!reduced&&std::isfinite(phase))v.p=expression(v.p,h,activity,static_cast<float>(phase));const auto q=deformSurface(v,t);vertices_[i]={q.p,shadeSurface(q.n,materials_[i],reduced?0.f:activity)};vertices_[i].p.x*=scale;vertices_[i].p.y*=scale;}
        std::fill(depth_.begin(),depth_.end(),std::numeric_limits<float>::infinity());std::fill(rgba.begin(),rgba.end(),std::uint8_t{0});
        for(size_t ti=t0;ti<t1;++ti){auto tri=model.tris[ti];auto a=vertices_[tri.a],b=vertices_[tri.b],c=vertices_[tri.c];float area=edge(a.p,b.p,c.p);if(std::abs(area)<.001f)continue;const float invArea=1.f/area;
            // Only visit pixel centers inside the projected triangle bounds.
            // The old floor/ceil bounds visited up to nine pixels for each
            // sub-pixel triangle, even when none could possibly be covered.
            const int x0=std::max(0,int(std::ceil(std::min({a.p.x,b.p.x,c.p.x})-.5f))),x1=std::min(n_-1,int(std::floor(std::max({a.p.x,b.p.x,c.p.x})-.5f)));
            const int y0=std::max(0,int(std::ceil(std::min({a.p.y,b.p.y,c.p.y})-.5f))),y1=std::min(n_-1,int(std::floor(std::max({a.p.y,b.p.y,c.p.y})-.5f)));
            if(x0>x1||y0>y1)continue;
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){Vec p{x+.5f,y+.5f,0};float u=edge(b.p,c.p,p)*invArea,v=edge(c.p,a.p,p)*invArea,w=1-u-v;if(u<0||v<0||w<0)continue;
                float z=u*a.p.z+v*b.p.z+w*c.p.z;int i=y*n_+x;if(z>=depth_[i])continue;depth_[i]=z;auto col=a.color*u+b.color*v+c.color*w;
                auto byte=[](float linear){return std::uint8_t(std::clamp(std::sqrt(std::max(0.f,linear))*255.f,0.f,255.f)+.0f);};
                rgba[i*4]=byte(col.x);rgba[i*4+1]=byte(col.y);rgba[i*4+2]=byte(col.z);rgba[i*4+3]=255;
            }
        }
        // Depth-derived cavity shading. Opposing neighbor pairs reject planar
        // slopes and transparent silhouettes; only genuine local concavities darken.
        for(int y=2;y<n_-2;++y)for(int x=2;x<n_-2;++x){const int i=y*n_+x;const float z=depth_[i];if(!std::isfinite(z))continue;
            float cavity=0;int pairs=0;for(int d:{1,n_,2,2*n_}){const float a=depth_[i-d],b=depth_[i+d];if(std::isfinite(a)&&std::isfinite(b)){cavity+=smooth(.30f,4.f,std::min(z-a,z-b));++pairs;}}
            if(pairs){const float gain=1.f-.18f*cavity/static_cast<float>(pairs);for(int c=0;c<3;++c)rgba[i*4+c]=static_cast<std::uint8_t>(rgba[i*4+c]*gain+.5f);}
        }
        return true;
    }
    int size()const{return n_;}
private:
    int n_;std::vector<float> depth_;std::vector<Shaded> vertices_;std::vector<Vertex> bind_;std::vector<Vec> normals_;std::vector<Material> materials_;const Model* materialModel_=nullptr;float cachedMorph_=-1.f;
public:
    std::vector<std::uint8_t> rgba;
};
} // namespace skellytune::rig3d
