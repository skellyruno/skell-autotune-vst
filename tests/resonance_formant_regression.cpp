#include "../Source/ResonanceFormantShift.h"
#include "../Source/WideFormantShift.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>
static void need(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
static constexpr double tau=6.283185307179586;
// Deterministic harmonic source filtered by two known broad vocal resonances.
static float vocal(double t,double f0){double sum=0.;for(int k=1;k<=28;++k){const double hz=k*f0;
    const double a=.045*std::exp(-.5*std::pow((hz-850.)/160.,2))+.027*std::exp(-.5*std::pow((hz-1850.)/240.,2))+.003/k;
    sum+=a*std::sin(tau*hz*t+.17*k); }return float(sum);}
struct Result{double centroid=0,rms=0,peak=0,fundamental=0,p99=0,maxMs=0;};
template<class Shift> static Result measure(int fs,float shift){Shift f;f.prepare(fs);f.setSemitones(shift);
    const int n=fs*2;std::vector<float> a(n);std::vector<double> timings;timings.reserve(n/128+1);
    for(int i=0;i<n;i+=128){auto start=std::chrono::steady_clock::now();for(int j=i;j<std::min(i+128,n);++j){const float x=vocal(double(j)/fs,110.);auto y=f.process(x,-.5f*x);a[j]=y[0];need(std::isfinite(y[0])&&std::abs(y[0]+2*y[1])<2.e-5,"stereo coherence / finite");if(shift==0)need(y[0]==x,"neutral must be exact");}
    timings.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
    // Exclude signal-generator CPU from the interpretation of timing numbers.
    Result r;double mass=0;for(int k=1;k<=50;++k){double re=0,im=0;for(int j=fs;j<n;++j){re+=a[j]*std::cos(tau*k*110.*j/fs);im+=a[j]*std::sin(tau*k*110.*j/fs);}double amp=std::hypot(re,im);mass+=amp;r.centroid+=amp*k*110.;}
    r.centroid/=mass;for(int j=fs;j<n;++j){r.rms+=a[j]*a[j];r.peak=std::max(r.peak,double(std::abs(a[j])));}r.rms=std::sqrt(r.rms/fs);
    // Periodic waveform must retain the same F0; compare one-period lag and
    // a deliberately wrong 1.5-period lag rather than confusing formants with F0.
    const int lag=int(std::lround(fs/110.));double err=0,power=0;for(int j=fs+lag;j<n;++j){const auto d=a[j]-a[j-lag];err+=d*d;power+=a[j]*a[j];}
    r.fundamental=std::sqrt(err/std::max(1.e-12,power));std::sort(timings.begin(),timings.end());r.p99=timings[size_t((timings.size()-1)*.99)];r.maxMs=timings.back();return r;}
int main(){for(int rate:{44100,48000,96000,192000}){
    // Both lanes must share an envelope without switching the analysis
    // waveform when the dominant lane changes. Channel swap is exact.
    humtune::ResonanceFormantShift leftFirst,rightFirst;
    leftFirst.prepare(rate);rightFirst.prepare(rate);
    leftFirst.setSemitones(12.f);rightFirst.setSemitones(12.f);
    for(int i=0;i<rate*2;++i){
        const double time=double(i)/rate;
        const float x=vocal(time,110.),a=float(.55+.35*std::sin(tau*3*time));
        const float l=x*a,r=-x*(1.1f-a);
        const auto u=leftFirst.process(l,r),v=rightFirst.process(r,l);
        const float error=std::max(std::abs(u[0]-v[1]),std::abs(u[1]-v[0]));
        if(!std::isfinite(error)||error>1.e-6f){std::cerr<<"swap mismatch rate="<<rate<<" sample="<<i<<" error="<<error<<" left="<<u[0]<<" right="<<u[1]<<" swapped="<<v[0]<<","<<v[1]<<'\n';need(false,"stereo formant channel-swap invariance");}
    }
    // Stress the identical-history shortcut with isolated stereo differences,
    // signed zeros, a transition back to mono, and parameter automation.
    humtune::ResonanceFormantShift shared,mirrored;
    shared.prepare(rate);mirrored.prepare(rate);
    for(int i=0;i<rate;++i){
        if(i%127==0){const float shift=float(9.+3.*std::sin(tau*i/(rate*.7)));shared.setSemitones(shift);mirrored.setSemitones(shift);}
        const float l=vocal(double(i)/rate,110.);
        const float r=i%10000<8000?l:i%10000==8000?l+.03f:-.5f*l;
        const auto u=shared.process(l,r),v=mirrored.process(r,l);
        need(std::abs(u[0]-v[1])<=1.e-6f&&std::abs(u[1]-v[0])<=1.e-6f,"mono/stereo history transition");
        if(i%10000>1000&&i%10000<8000)need(u[0]==u[1],"identical history must produce identical output");
    }
    const auto neutral=measure<humtune::ResonanceFormantShift>(rate,0),down=measure<humtune::ResonanceFormantShift>(rate,-12),up=measure<humtune::ResonanceFormantShift>(rate,12);
    const auto oldDown=measure<humtune::WideFormantShift>(rate,-12),oldUp=measure<humtune::WideFormantShift>(rate,12);
    std::cout<<rate<<" centroid old "<<oldDown.centroid<<" / "<<neutral.centroid<<" / "<<oldUp.centroid<<", new "<<down.centroid<<" / "<<neutral.centroid<<" / "<<up.centroid<<" RMS "<<down.rms<<" / "<<neutral.rms<<" / "<<up.rms<<" peaks "<<down.peak<<" / "<<up.peak<<" periodic residual "<<down.fundamental<<" / "<<up.fundamental<<'\n';
    need(down.centroid<neutral.centroid*.8&&up.centroid>neutral.centroid*1.25,"stronger shift required");
    need(down.centroid<oldDown.centroid*.9&&up.centroid>oldUp.centroid*1.1,"must improve previous wide shift");
    need(down.peak<1.&&up.peak<1.&&down.rms>neutral.rms*.20&&up.rms>neutral.rms*.20&&down.rms<neutral.rms*2.5&&up.rms<neutral.rms*2.5,"steady gain safety");
    need(down.fundamental<.35&&up.fundamental<.35,"F0 periodicity changed");
    // Preserve the established formant-strength gates above while requiring
    // substantially more positive-shift energy than the former FIR design.
    need(up.rms>=neutral.rms*.45,"extreme positive formant energy loss");
    // Mid-range upward settings should retain useful energy rather than
    // losing most of the vowel before reaching the established +12 endpoint.
    const auto moderate=measure<humtune::ResonanceFormantShift>(rate,6.f);
    need(moderate.rms>=neutral.rms*.38&&moderate.centroid>neutral.centroid*1.08&&moderate.fundamental<.35,
         "moderate positive formant energy and spectral movement");
    // A filter fitted to one vowel can amplify an unrelated hot partial at
    // any nonzero shift, not only the large positive settings. Reproduce
    // the previous overshoot in every unprotected region without clipping.
    for(const auto& test:std::array<std::array<int,2>,6>{{{-12,400},{-9,400},{-6,600},{-3,1500},{3,3000},{6,3000}}}){
        humtune::ResonanceFormantShift hot;hot.prepare(rate);hot.setSemitones(float(test[0]));
        for(int i=0;i<rate/3;++i){const double t=double(i)/rate;
            const float x=i<rate/5?vocal(t,110.):.92f*float(std::sin(tau*test[1]*t));
            const auto y=hot.process(x,-.5f*x);
            need(std::isfinite(y[0])&&std::abs(y[0])<=.970002f&&std::abs(y[0]+2*y[1])<2.e-5f,
                 "all-shift onset peak safety and stereo linkage");
        }
        hot.setSemitones(0.f);
        for(int i=0;i<rate/20;++i){const float x=.92f*float(std::sin(tau*test[1]*i/rate));const auto y=hot.process(x,-.5f*x);
            if(i>=int(rate*.026))need(y[0]==x&&y[1]==-.5f*x,"all-shift exact neutral recovery");}
    }
    // Reproduce an overshoot when the previously trained spectral envelope
    // encounters a hot, different vowel/harmonic onset. No lookahead; linked
    // stereo attenuation must keep sample peaks bounded and neutral exact.
    {
        humtune::ResonanceFormantShift hot;hot.prepare(rate);hot.setSemitones(12.f);
        for(int i=0;i<rate/2;++i){
            const double t=double(i)/rate;double v=0.;
            for(int k=1;k<=32;++k){const double hz=k*110.;const double amp=.045*std::exp(-.5*std::pow((hz-500.)/150.,2))+.027*std::exp(-.5*std::pow((hz-2300.)/240.,2))+.003/k;v+=amp*std::sin(tau*hz*t+.17*k);}
            const float x=i<rate/4?float(v):.92f*float(std::sin(tau*1000.*t));
            const auto y=hot.process(x,-.5f*x);
            need(std::isfinite(y[0])&&std::abs(y[0])<=.970002f&&std::abs(y[0]+2*y[1])<2.e-5f,"extreme positive onset peak safety and linked stereo");
        }
        hot.setSemitones(0.f);
        for(int i=0;i<rate/20;++i){const float x=.92f*float(std::sin(tau*1000.*i/rate));const auto y=hot.process(x,-.5f*x);
            if(i>=int(rate*.026))need(y[0]==x&&y[1]==-.5f*x,"peak safety must return to exact neutral");}
    }
    // Train on a voiced vowel, then inject high-band-dominant consonants.
    // The original formant bank could suppress or exaggerate these sounds.
    for(float shift:{-12.f,-6.f,6.f,12.f}){
        humtune::ResonanceFormantShift f;f.prepare(rate);f.setSemitones(shift);
        double energy=0.,difference=0.;
        for(int i=0;i<rate/2;++i){
            const double time=double(i)/rate;float x=vocal(time,110.);
            if(i>=rate/3){double h=0.;for(int k=0;k<19;++k)h+=.014*std::sin(tau*(3900.+191.3*k)*time+.71*k*k);x=float(h);}
            const auto y=f.process(x,-.5f*x);
            need(std::isfinite(y[0])&&std::abs(y[0]+2*y[1])<2.e-5f,"consonant stereo linkage");
            if(i>rate/3+rate/40){energy+=double(x)*x;const double d=y[0]-x;difference+=d*d;}
        }
        need(energy>0.&&std::sqrt(difference/energy)<.03,"high-band consonant preservation after settling");
    }
    // Sparse high-register harmonics must not be erased simply because the
    // shifted envelope model places power between observed harmonics.
    for(double f0:{440.,550.}){
        humtune::ResonanceFormantShift f;f.prepare(rate);f.setSemitones(-12.f);
        double inputPower=0.,outputPower=0.;std::vector<float> output(rate/2);
        for(int i=0;i<rate;++i){const double time=double(i)/rate;double x=0.;
            for(int k=1;k<std::min(80,int(9000/f0));++k){const double hz=k*f0;
                const double a=.045*std::exp(-.5*std::pow((hz-350.)/160.,2))+.027*std::exp(-.5*std::pow((hz-3000.)/240.,2))+.003/k;
                x+=a*std::sin(tau*hz*time+.17*k);}
            const auto y=f.process(float(x),float(-.5*x));
            need(std::isfinite(y[0])&&std::abs(y[0])<=.970002f,"high-register peak safety");
            if(i>=rate/2){inputPower+=x*x;outputPower+=double(y[0])*y[0];output[i-rate/2]=y[0];}
        }
        const double ratio=std::sqrt(outputPower/inputPower);
        std::cout<<"High register "<<f0<<" Hz negative formant RMS ratio "<<ratio<<'\n';
        need(ratio>.30,"extreme negative formant must retain high-register energy");
        double error=0.,power=0.;const int lag=int(std::lround(rate/f0));
        for(size_t i=size_t(lag);i<output.size();++i){const double d=output[i]-output[i-lag];error+=d*d;power+=double(output[i])*output[i];}
        need(std::sqrt(error/std::max(1.e-12,power))<.35,"high-register F0 periodicity");
    }
    // Cancel coefficient work at different phases; return to bit-exact
    // neutral and prove a subsequent activation starts with a clean state.
    for(double stop:{.051,.055,.080}){
        humtune::ResonanceFormantShift interrupted,fresh;
        interrupted.prepare(rate);fresh.prepare(rate);
        interrupted.setSemitones(12.f);
        for(int i=0;i<int(rate*stop);++i){const float x=vocal(double(i)/rate,110.);interrupted.process(x,-.5f*x);}
        interrupted.setSemitones(0.f);
        for(int i=0;i<int(rate*.04);++i){const float x=vocal(double(i)/rate,110.);const auto y=interrupted.process(x,-.5f*x);
            if(i>=int(rate*.026))need(y[0]==x&&y[1]==-.5f*x,"cancelled design must return to exact neutral");}
        interrupted.setSemitones(9.f);fresh.setSemitones(9.f);
        for(int i=0;i<int(rate*.12);++i){const float x=vocal(double(i)/rate,110.);need(interrupted.process(x,-.5f*x)==fresh.process(x,-.5f*x),"restart after cancelled design");}
    }
    // A sign reversal should start the next design at the first available
    // analysis tick, not wait for another 25 ms periodic scheduling slot.
    // Compare the actual audio to an independently warmed destination filter.
    for(int sign:{-1,1}){
        humtune::ResonanceFormantShift changing,destination;
        changing.prepare(rate);destination.prepare(rate);
        changing.setSemitones(12.f*sign);destination.setSemitones(-12.f*sign);
        const int reversal=int(rate*.501),window=rate/200;int lastUnsettled=0;
        double error=0.,power=0.;
        for(int i=0;i<reversal+rate/10;++i){
            if(i==reversal)changing.setSemitones(-12.f*sign);
            const float x=vocal(double(i)/rate,110.);
            const auto a=changing.process(x,-.5f*x),b=destination.process(x,-.5f*x);
            need(std::isfinite(a[0])&&std::abs(a[0]+2*a[1])<2.e-5f&&std::abs(a[0])<=.970002f,"reversal safety");
            if(i>=reversal){const double d=double(a[0])-b[0];error+=d*d;power+=double(b[0])*b[0];
                if((i-reversal+1)%window==0){if(error>power*.01)lastUnsettled=i-reversal+1;error=power=0.;}}
        }
        const double ms=1000.*lastUnsettled/rate;
        std::cout<<"Formant sign reversal "<<sign<<" settled "<<ms<<" ms\n";
        need(ms<=30.1,"sign reversal must not wait for periodic design slot");
    }
    // Host automation, silence, silence exit, stereo differences. Measure DSP-only callbacks.
    humtune::ResonanceFormantShift f;f.prepare(rate);double peak=0,maxMs=0;std::vector<double> elapsed;std::array<float,128> x{};
    for(int i=0;i<rate*3;i+=128){for(int j=0;j<128;++j)x[j]=(i+j>rate&&i+j<rate*3/2)?0.f:vocal(double(i+j)/rate,110.);
        f.setSemitones(float(12*std::sin(tau*i/(rate*.7))));const auto t=std::chrono::steady_clock::now();
        for(int j=0;j<128;++j){auto y=f.process(x[j],-.55f*x[j]);need(std::isfinite(y[0])&&std::abs(y[1]+.55f*y[0])<2.e-5,"automation stereo/finite");peak=std::max(peak,double(std::abs(y[0])));}
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();elapsed.push_back(ms);maxMs=std::max(maxMs,ms);
    }std::sort(elapsed.begin(),elapsed.end());std::cout<<"automation peak "<<peak<<" p99 "<<elapsed[size_t(.99*(elapsed.size()-1))]<<" ms max "<<maxMs<<" ms deadline "<<128000./rate<<" ms\n";need(peak<1.,"automation peak safety");
}}
