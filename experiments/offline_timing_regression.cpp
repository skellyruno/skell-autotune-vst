#include "OfflineTimingPrototype.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>
static void need(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main(){using namespace humtune::research;for(int rate:{44100,48000,96000,192000}){
    std::vector<StereoFrame> input(size_t(rate),StereoFrame{}),output;
    for(int i=0;i<rate;++i){const double t=6.283185307179586*220.*i/rate;const float x=float(.2*std::sin(t)+.06*std::sin(2*t)+.025*std::sin(3*t));input[size_t(i)]={x,-.5f*x};}
    need(stretch(input,rate,1.,output)&&output.size()==input.size(),"unity duration");
    for(size_t i=0;i<input.size();++i)need(output[i].left==input[i].left&&output[i].right==input[i].right,"unity exact");
    for(double ratio:{.75,1.25,1.5}){need(stretch(input,rate,ratio,output)&&output.size()==size_t(std::lround(rate*ratio)),"stretched duration");
        std::vector<double> crossing;for(size_t i=size_t(rate/10);i+size_t(rate/10)<output.size();++i){const auto a=output[i-1],b=output[i];need(std::isfinite(b.left)&&std::abs(b.left+2*b.right)<1.e-7f,"stereo linkage / finite");if(a.left<=0&&b.left>0)crossing.push_back(i-1-double(a.left)/(b.left-a.left));}
        need(crossing.size()>20,"pitch observations");std::vector<double> periods;for(size_t j=1;j<crossing.size();++j)periods.push_back(crossing[j]-crossing[j-1]);std::sort(periods.begin(),periods.end());const double hz=rate/periods[periods.size()/2];
        const double cents=1200.*std::log2(hz/220.);need(std::abs(cents)<5.,"pitch preserved");
        std::cout<<rate<<" ratio "<<ratio<<" frames "<<output.size()<<" median pitch error "<<cents<<" cents\n";
    }
    need(!stretch(input,rate,3.,output),"unsupported ratio rejected");input[0].left=std::numeric_limits<float>::quiet_NaN();need(!stretch(input,rate,1.25,output),"nonfinite input rejected");
}}
