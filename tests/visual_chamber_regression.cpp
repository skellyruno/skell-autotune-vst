#include "BrandMark.h"
#include "RuneBowl.h"
#include "SkelliereMetalMath.h"
#include <cassert>
#include <iostream>
#include <fstream>
int main(int argc,char** argv){
    using namespace skellytune;
    const auto school=runes::school();float minD=100,maxD=0;unsigned checked=0;
    for(int i=1;i<runes::count;++i)
        if(i!=runes::leftCount)assert(school[i-1].depth<=school[i].depth);
    using namespace skl::ui::metal;
    // Same metal computation as Skelliere's verified rack knob.
    for(int n:{19,37,82,137,205})for(int y=0;y<n;++y)for(int x=0;x<n;++x){
        const float dx=(2*x+1.f)/n-1.f,dy=(2*y+1.f)/n-1.f;
        const float r=std::hypot(dx,dy);
        if(r<=1.f){const auto p=cap(r,std::atan2(dy,dx),.57f);
          assert(std::isfinite(p.brightness)&&p.brightness>=0.f&&p.brightness<=1.f);
          assert(p.edge>=0.f&&p.edge<=1.f);}
    }
    assert(cap(.60f,-1.85f,.57f).brightness>cap(.60f,-.28f,.57f).brightness);
    assert(cap(.99f,0,.57f).brightness<cap(.50f,0,.57f).brightness);
    assert(engravingWeight(0.f,0.f)>.95f&&engravingWeight(.50f,0.f)==0.f);
    // The coating must darken all visible metal midtones while preserving
    // a monotonic light response, non-crushed shadows and highlight contrast.
    for(int k=1;k<=100;++k){
        const float v=k*.01f;
        assert(gunmetal(v)>gunmetal(v-.01f));
        assert(gunmetal(v)>=.048f&&gunmetal(v)<=.45f);
        if(v>=.15f)assert(gunmetal(v)<v);
    }
    assert(gunmetal(.85f)-gunmetal(.30f)>.20f);
    assert(sculptedCap(.88f,-2.05f,.57f)>sculptedCap(.68f,-2.05f,.57f));
    assert(sculptedCap(.995f,-2.05f,.57f)<sculptedCap(.88f,-2.05f,.57f));
    for(const auto& p:school){
        minD=std::min(minD,p.diameter);maxD=std::max(maxD,p.diameter);
        const auto a=p.bank?runes::right:runes::left;
        const auto still=runes::sample(p,0,.8f,true);
        for(int k=0;k<=250;++k){
            auto s=runes::sample(p,k*2.5132741228718345,.8f,false);
            assert(s.x>=a.x+p.diameter*.65f&&s.x<=a.x+a.w-p.diameter*.65f);
            assert(s.y>=a.y+p.diameter*.65f&&s.y<=a.y+a.h-p.diameter*.65f);
            assert(s.opacity>=.2f&&s.opacity<=1.f);
            auto frozen=runes::sample(p,k*.5f,1.f,true);assert(frozen.x==still.x&&frozen.y==still.y&&frozen.opacity==still.opacity);
            ++checked;
        }
        auto p0=runes::sample(p,0,.8f,false),p1=runes::sample(p,628.3185307179586,.8f,false);
        assert(std::abs(p0.x-p1.x)<.001f&&std::abs(p0.y-p1.y)<.001f);
    }
    assert(maxD-minD>7.f);
    assert(brand::faceInk(95,80)==1&&brand::faceInk(135,80)==1&&brand::faceInk(115,106)==1&&brand::faceInk(115,144)==1&&brand::faceInk(115,45)==0);
    brand::Alpha a{};assert(brand::filledEmblem(a)==a);a.fill(255);assert(brand::filledEmblem(a)==a);
    if(argc==2){std::ifstream in(argv[1],std::ios::binary);in.read(reinterpret_cast<char*>(a.data()),a.size());assert(in.gcount()==static_cast<long>(a.size()));const auto s=brand::silhouette(a),f=brand::filledEmblem(a);unsigned filled=0;for(std::size_t i=0;i<a.size();++i){assert(f[i]>=a[i]);assert(s[i]?f[i]==255:f[i]==a[i]);if(f[i]>a[i])++filled;}assert(filled>5000);std::cout<<"canonical emblem strengthened pixels: "<<filled<<'\n';}
    std::cout<<"PASS "<<checked<<" rune states, phase wrap, reduced motion, five dial sizes and solid emblem\n";
}
