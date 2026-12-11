#include "Rig3D.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace skellytune::rig3d;
Model read(const char* path){std::ifstream f(path,std::ios::binary);std::vector<char> b((std::istreambuf_iterator<char>(f)),{});Model m;assert(m.load(b.data(),b.size()));return m;}
int main(int argc,char**argv){assert(argc==4);auto a=read(argv[1]),b=read(argv[2]);auto m=assembleMorph(a,b);assert(m.morph()&&m.bones.size()==44);assert(m.vertices.size()==a.vertices.size()+b.vertices.size());
    std::array<int,30> used{};float maxStep=0;for(size_t i=0;i<m.vertices.size();++i){auto v=m.vertices[i];float sum=0;for(int j=0;j<4;++j){sum+=v.w[j];assert(v.ids[j]<44);if(v.ids[j]>=14&&v.w[j]>.005f)used[v.ids[j]-14]++;}assert(std::abs(sum-1)<.002f);for(int j=0;j<100;++j){auto x=morphPosition(m,i,j/100.f),y=morphPosition(m,i,(j+1)/100.f);assert(finite(x)&&finite(y));maxStep=std::max(maxStep,std::sqrt(dot(y-x,y-x)));}}
    int weightedJoints=0;for(int count:used){assert(count>0);weightedJoints+=count>0;}
    int digits=0;for(int i=0;i<30;i+=3){assert(used[i]+used[i+1]+used[i+2]>0);digits++;}assert(maxStep<1);auto still=pose(m,1,.8f,3,true);auto moving=pose(m,1,.8f,3,false);
    auto left=pose(m,1,.8f,1.1,false);
    for(int i=14;i<44;i+=3){Vec q=m.bones[i].pivot+Vec{0,4,0};assert(dot(moving[i].point(q)-left[i].point(q),moving[i].point(q)-left[i].point(q))>.00001f);}
    auto face=Vec{144,71,-13};assert(dot(expression(face,1,1,0)-expression(face,1,1,2),expression(face,1,1,0)-expression(face,1,1,2))>.00001f);for(int i=14;i<44;++i){auto q=m.bones[i].pivot+Vec{0,4,0};assert(std::sqrt(dot(still[i].point(q)-q,still[i].point(q)-q))<.001f);assert(finite(moving[i].point(q)));}
    Renderer r(256);for(int j=0;j<=10;++j){float h=j*.1f;assert(r.render(m,.8f,h,0,true));auto x=r.rgba;assert(r.render(m,.8f,h,10,true)&&x==r.rgba);std::ofstream f(std::string(argv[3])+std::to_string(j)+".rgba",std::ios::binary);f.write(reinterpret_cast<const char*>(r.rgba.data()),r.rgba.size());assert(f.good());}
    for(float h:{0.f,.25f,.5f,.75f,1.f}){auto start=std::chrono::steady_clock::now();for(int i=0;i<60;++i)assert(r.render(m,.9f,h,i*.1,false));std::cout<<"h="<<h<<" mean ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/60<<"\n";}
    std::cout<<"PASS "<<m.vertices.size()<<" vertices "<<m.tris.size()<<" triangles, "<<m.bones.size()<<" joints, "<<digits<<" individually weighted digits, "<<weightedJoints<<" active digit joints, max 1% morph step "<<maxStep<<"\n";
}
