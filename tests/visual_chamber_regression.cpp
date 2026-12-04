#include "BrandMark.h"
#include "RuneBowl.h"
#include "DialSurface.h"
#include <cassert>
#include <iostream>
#include <fstream>
int main(int argc,char** argv){
    using namespace skellytune;
    const auto school=runes::school();float minD=100,maxD=0;unsigned checked=0;
    for(int i=1;i<runes::count;++i)
        if(i!=runes::leftCount)assert(school[i-1].depth<=school[i].depth);
    const auto face=dial::surface(0,0,.01f);assert(face.g<100&&face.a==255);
    // The machined bevel should catch light; the dark mounting well must
    // separate the grip from the scale ring. Flutes vanish at tiny scale.
    assert(dial::surface(-.48f,-.48f,.01f).g>face.g);
    assert(dial::surface(.89f,0,.01f).g<face.g);
    const auto flute=[](float a,float width){return dial::surface(.76f*std::cos(a),.76f*std::sin(a),width).g;};
    assert(std::abs(int(flute(0,.01f))-int(flute(3.14159265f/30.f,.01f)))>7);
    assert(std::abs(int(flute(0,.10f))-int(flute(3.14159265f/30.f,.10f)))<5);
    const auto upper=brand::enamel(65,35,false),lower=brand::enamel(65,180,false);
    assert(upper.g>lower.g&&upper.r>lower.r&&upper.g>200&&lower.g>200);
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
    for(int n:{19,37,82,137,205})for(int y=0;y<n;++y)for(int x=0;x<n;++x){auto p=dial::surface((2*x+1.f)/n-1,(2*y+1.f)/n-1,2.f/n);if(x==0&&y==0)assert(p.a==0);}
    assert(brand::faceInk(95,80)==1&&brand::faceInk(135,80)==1&&brand::faceInk(115,106)==1&&brand::faceInk(115,144)==1&&brand::faceInk(115,45)==0);
    brand::Alpha a{};assert(brand::filledEmblem(a)==a);a.fill(255);assert(brand::filledEmblem(a)==a);
    if(argc==2){std::ifstream in(argv[1],std::ios::binary);in.read(reinterpret_cast<char*>(a.data()),a.size());assert(in.gcount()==static_cast<long>(a.size()));const auto s=brand::silhouette(a),f=brand::filledEmblem(a);unsigned filled=0;for(std::size_t i=0;i<a.size();++i){assert(f[i]>=a[i]);assert(s[i]?f[i]==255:f[i]==a[i]);if(f[i]>a[i])++filled;}assert(filled>5000);std::cout<<"canonical emblem strengthened pixels: "<<filled<<'\n';}
    std::cout<<"PASS "<<checked<<" rune states, phase wrap, reduced motion, five dial sizes and solid emblem\n";
}
