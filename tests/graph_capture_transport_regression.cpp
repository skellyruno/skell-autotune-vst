#include "../Source/GraphCapture.h"
#include <cstdlib>
#include <iostream>
#include <limits>
static void need(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main(){using humtune::graph::Capture;
    for(int rate:{44100,48000,96000,192000}){
        Capture c;std::vector<Capture::Frame> f;uint64_t seen=~uint64_t{0};
        const auto push=[&](int ms,float hz,float peak){c.push(ms,hz,hz,0.f,1.f,440.f,peak);};
        const auto expect=[&](int note,float peak){need(c.read(f,seen),"new snapshot");need(f.size()==2&&f[0].pitch==60.f&&f[1].pitch==float(note)&&f[1].level==peak,"retain unrelated bucket and replace current pass");};
        const auto block=[&](double ms,int n,bool active=true){c.beginBlock(ms,n,rate,active);};
        // One unrelated earlier bucket; a 1 ms block lies in bucket 7.
        const int n=int(std::lround(rate*.001));const double dt=n*1000./rate;
        block(30,n);push(31,261.625565f,.2f);
        block(105,n);push(106,440.f,.8f);
        expect(69,.8f);
        block(105+dt,n);push(107,220.f,.9f);expect(69,.9f); // contiguous: first voiced + max peak
        block(107,n,false); // pause
        block(108,n);push(109,220.f,.4f);expect(57,.4f);
        block(113,n);push(114,440.f,.3f);expect(69,.3f); // forward seek in same bucket
        block(105,n);push(106,220.f,.2f);expect(57,.2f); // backward seek
        block(107,n,false); // plugin disabled / host stopped
        block(108,n);push(109,0.f,.01f);expect(-1,.01f); // unvoiced new pass clears stale pitch
        block(108+dt,n);push(110,440.f,.1f);expect(69,.1f); // first voiced after silence
        block(std::numeric_limits<double>::quiet_NaN(),n);block(111,n);push(112,220.f,.2f);expect(57,.2f);
        c.beginBlock(112,n,rate/2.,true);push(113,440.f,.3f);expect(69,.3f); // rate change
        c.clear();need(c.read(f,seen)&&f.empty(),"clear still removes all history");
        block(108,n);push(109,220.f,.15f);need(c.read(f,seen)&&f.size()==1&&f[0].pitch==57.f,"clear and resume");
        std::cout<<rate<<" Hz: transport replay, seek, first voiced, peak, invalid clock, rate change and clear passed\n";
    }
}
