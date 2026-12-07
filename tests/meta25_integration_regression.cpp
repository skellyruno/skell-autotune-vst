#include "../Source/MetaTune25Engine.h"
#include <cstdlib>
#include <iostream>
#include <vector>
#include <cmath>
#include <algorithm>
static void need(bool ok,const char* m){if(!ok){std::cerr<<m<<'\n';std::exit(1);}}
int main(){
 for(int fs:{44100,48000,96000,192000}){
  std::array<bool,12> mask{};mask[9]=true;
  humtune::MetaTune25Engine e;e.setCustomScale(mask);e.prepare(fs,127);
  autotune::SkellyFusionEngine native;native.prepare(fs,70.f,1000.f);
  autotune::Settings p;p.key=0;p.scale=autotune::Scale::Custom;p.customScale=mask;p.retuneMs=0;
  p.lowLatency=true;p.ultraLowLatency=true;p.strictRealtime=true;p.snapLive=false;p.noteConfirmMs=10.;
  p.noteStabilizerMs=0.;p.follow=.85f;p.voicingThreshold=.68f;native.setSettings(p);native.reset();
  const int d=e.getLatencySamples();need(d==native.latencySamples(),"native delay mismatch");
  // Pinned Lyra centre: Hermite margin + fade drift + half period at 230 Hz.
  const int expected=int(std::ceil(2.0+std::lround(.004*fs)*(.0594630943592953)+.5*fs/230.0));
  need(d==expected,"fixed live PDC changed unexpectedly");
  const int n=fs*2;std::vector<float> l(n),r(n);for(int i=0;i<n;++i){double ph=6.283185307179586*225*i/fs;l[i]=float(.18*std::sin(ph)+.04*std::sin(2*ph));r[i]=.7f*l[i];}
  auto x=l,y=r;
  for(int i=0;i<n;i+=128){float* a[]={l.data()+i,r.data()+i};float* b[]={x.data()+i,y.data()+i};int k=std::min(128,n-i);e.process(a,2,k);native.processChannels(b,2,k);}
  for(int i=fs/2;i<n;++i)need(l[i]==x[i]&&r[i]==y[i],"neutral integration differs from native MetaTune 2.5");
  need(e.getTargetMidiNote()==57,"native target missing");
  // Compare the new range on a voiced harmonic fixture; measure spectral
  // centroid, not a claimed measured vocal-tract resonance.
  auto measureWide=[&](float shift){
    humtune::WideFormantShift f;f.prepare(fs);f.setSemitones(shift);
    std::array<double,12> re{},im{};
    for(int i=0;i<fs*2;++i){
      double x=0;
      for(int k=1;k<=12;++k){const double hz=200.*k;const double a=.065*std::exp(-.5*std::pow((hz-1100.)/350.,2))+.012/k;
        x+=a*std::sin(6.283185307179586*hz*i/fs);}
      auto z=f.process(float(x),float(-.5*x));
      need(std::isfinite(z[0])&&std::abs(z[0])<1.f&&std::abs(z[0]+2*z[1])<2.e-6,"wide formant finite/stereo failed");
      if(shift==0)need(z[0]==float(x),"wide neutral not exact");
      if(i>=fs)for(int k=1;k<=12;++k){const double ph=6.283185307179586*200.*k*i/fs;re[k-1]+=z[0]*std::cos(ph);im[k-1]+=z[0]*std::sin(ph);}
    }
    double mass=0,weighted=0;for(int k=1;k<=12;++k){double e=std::hypot(re[k-1],im[k-1]);mass+=e;weighted+=e*k*200.;}
    return weighted/mass;
  };
  const auto down=measureWide(-12),neutral=measureWide(0),up=measureWide(12);
  std::cout<<fs<<" wide formant spectral centroid "<<down<<" / "<<neutral<<" / "<<up<<'\n';
  need(down<neutral-25&&up>neutral+25,"wide formant direction/effect too weak");
  for(float st:{-12.f,12.f,0.f}){e.setWideFormantSemitones(st);float b[128]{};float* io[]={b};e.process(io,1,128);need(e.getLatencySamples()==d,"wide formant changed PDC");}
  for(float st:{-4.f,4.f,0.f}){e.setFormantShiftSemitones(st);float b[128]{};float* io[]={b};e.process(io,1,128);need(e.getLatencySamples()==d,"formant altered native PDC");}
  humtune::MetaTune25Engine dry;dry.setEnabled(false);dry.setFormantShiftSemitones(4.f);dry.prepare(fs,127);
  std::vector<float> impulse(fs/4);impulse[0]=.5f;
  for(int i=0;i<int(impulse.size());i+=127){float* io[]={impulse.data()+i};dry.process(io,1,std::min(127,int(impulse.size())-i));}
  for(int i=0;i<int(impulse.size());++i)need(impulse[i]==(i==dry.getLatencySamples()?.5f:0.f),"bypass PDC mismatch");
  std::cout<<fs<<" fixed live MetaTune native parity, target, no added formant delay, bypass PASS\n";
 }
}
