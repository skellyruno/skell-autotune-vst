#include "Rig3D.h"
#include <fstream>
#include <iostream>
#include <chrono>
#include <cassert>
#include <iterator>
using namespace skellytune::rig3d;
int main(int argc,char**argv){
    if(argc!=4)return 2;std::ifstream f(argv[1],std::ios::binary);std::vector<char> bytes((std::istreambuf_iterator<char>(f)),{});Model model;assert(model.load(bytes.data(),bytes.size()));assert(!model.load(bytes.data(),bytes.size()-1));
    const float h=std::stof(argv[3]);auto rest=pose(model,1,h,2,true);auto p=pose(model,1,h,1.3,false);auto q=pose(model,1,h,3.4,false);float maxDepth=0,maxMovement=0;
    for(auto v:model.vertices){auto a=skin(v,rest,0).p,b=skin(v,p,0).p,c=skin(v,q,0).p;assert(finite(a)&&finite(b)&&finite(c));assert(std::abs(a.x-v.p.x)<.001f&&std::abs(a.y-v.p.y)<.001f&&std::abs(a.z-v.p.z)<.001f);maxDepth=std::max(maxDepth,std::abs(b.z-c.z));maxMovement=std::max(maxMovement,std::sqrt(dot(b-c,b-c)));}
    assert(maxDepth>1&&maxMovement>1);Renderer r(256);assert(r.render(model,1,h,0,true));auto neutral=r.rgba;assert(r.render(model,1,h,8,true)&&r.rgba==neutral);auto start=std::chrono::steady_clock::now();for(int i=0;i<60;++i)assert(r.render(model,.9f,h,i*.1,false));double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/60;
    for(int i=0;i<4;++i){assert(r.render(model,.95f,h,1.1+i*1.8,i==0));std::ofstream out(std::string(argv[2])+std::to_string(i)+".rgba",std::ios::binary);out.write(reinterpret_cast<const char*>(r.rgba.data()),r.rgba.size());assert(out.good());}
    std::cout<<"PASS "<<model.vertices.size()<<" vertices "<<model.tris.size()<<" triangles, max depth change "<<maxDepth<<", max 3D movement "<<maxMovement<<", average frame ms "<<ms<<"\n";
}
