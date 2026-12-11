#include "../Source/ClassicEngine.h"
#include <iostream>
#include <vector>
#include <memory>
#include <cmath>
#include <algorithm>
constexpr double tau=6.283185307179586;
int main(){std::cout<<"rate,retune_ms,humanize,mean_cents,vibrato_amplitude_cents,correction_rms_cents,latency\n";for(int rate:{44100,48000,96000,192000})for(float speed:{0.f,.2f}){double lastVibrato=-1.,lastCorrection=1e9;for(float human:{0.f,.5f,1.f}){
 auto e=std::make_unique<humtune::ClassicEngine>();std::array<bool,12> mask{};mask[9]=true;e->setCustomScale(mask);e->setHumanize(human);e->setRetuneSpeed(speed);e->prepare(rate,127);
 std::vector<float> x(size_t(rate)*2);double phase=0;for(size_t i=0;i<x.size();++i){double t=double(i)/rate;phase+=tau*220*std::exp2((35*std::sin(tau*5*t)+15)/1200)/rate;x[i]=float(.2*std::sin(phase)+.03*std::sin(2*phase));}
 double corr=0;int nc=0;for(size_t i=0;i<x.size();i+=127){float* a[]={x.data()+i};e->process(a,1,int(std::min<size_t>(127,x.size()-i)));if(i>=size_t(rate)){double c=e->getCorrectionCents();corr+=c*c;nc++;}}
 double prev=-1,mean=0,s=0,c=0;int n=0;for(size_t i=rate;i<x.size();++i){if(x[i-1]<=0&&x[i]>0){double t=(i-1.-x[i-1]/(x[i]-x[i-1]))/rate;if(prev>0){double cents=1200*std::log2(1./((t-prev)*220));if(std::abs(cents)<250){mean+=cents;s+=cents*std::sin(tau*5*(t+prev)/2);c+=cents*std::cos(tau*5*(t+prev)/2);n++;}}prev=t;}}
 if(n<180||!nc)return 1;
 const double vibrato=2*std::hypot(s,c)/n,correction=std::sqrt(corr/nc);
 if(!std::isfinite(vibrato)||!std::isfinite(correction)||std::abs(mean/n)>10.||vibrato<=lastVibrato||correction>=lastCorrection||vibrato>40.||e->getLatencySamples()!=std::max(8,int(std::lround(.0002*rate))))return 2;
 lastVibrato=vibrato;lastCorrection=correction;std::cout<<rate<<','<<speed*100<<','<<human<<','<<mean/n<<','<<2*std::hypot(s,c)/n<<','<<std::sqrt(corr/nc)<<','<<e->getLatencySamples()<<'\n';}}}
