#include "BodyArticulation.h"
#include <cassert>
#include <iostream>
#include <vector>
#include <fstream>
#include <chrono>
using namespace skellytune::articulation;
int main(int argc,char**argv) {
    float minArea=1e6f,maxDisplacement=0;
    int cases=0;
    for(float h: {0.f,.5f,1.f}) for(float active:{0.f,.2f,.6f,1.f}) for(int i=0;i<180;++i) {
        const auto p=pose(active,active,h,i*.15,false); const auto m=mesh(p);
        for(int y=0;y<ny-1;++y) for(int x=0;x<nx-1;++x) {
            const int a=y*nx+x,b=a+1,c=a+nx,d=c+1;
            minArea=std::min({minArea,cross(m[a],m[b],m[c]),cross(m[b],m[d],m[c])});
            assert(cross(m[a],m[b],m[c])>1.f && cross(m[b],m[d],m[c])>1.f);
            auto r=rest(x,y); maxDisplacement=std::max(maxDisplacement,std::hypot(m[a].x-r.x,m[a].y-r.y));
        }
        ++cases;
    }
    const auto idle=pose(1,1,0,1.0,true);
    const auto q=deform({183,184},idle);assert(q.x==183 && q.y==184);
    const auto moving=pose(1,1,0,1.3,false);
    auto l=deform({97,183},moving),r=deform({183,183},moving);
    assert(std::abs((l.x-97)+(r.x-183))>.2f);
    assert(std::hypot(l.x-97,l.y-183)>1.f);
    auto core=deform({140,118},moving);assert(core.x==140 && core.y==118);
    std::cout<<"PASS "<<cases<<" pose cases, minimum triangle area "<<minArea<<", max displacement "<<maxDisplacement<<"\n";
    if(argc==4) {
        constexpr int n=384;std::vector<std::uint8_t> src(n*n*4),dst(n*n*4);
        std::ifstream in(argv[1],std::ios::binary);in.read(reinterpret_cast<char*>(src.data()),src.size());assert(in.gcount()==static_cast<std::streamsize>(src.size()));
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<120;++i) assert(warp(src.data(),n*4,dst.data(),n*4,n,pose(.95f,.9f,std::stof(argv[3]),i*.1,false)));
        std::cout<<"120 texture poses mean ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/120<<"\n";
        for(int i=0;i<12;++i) {
            assert(warp(src.data(),n*4,dst.data(),n*4,n,pose(.95f,.9f,std::stof(argv[3]),i*.7,false)));
            std::ofstream out(std::string(argv[2])+std::to_string(i)+".raw",std::ios::binary);out.write(reinterpret_cast<const char*>(dst.data()),dst.size());
        }
    }
}
