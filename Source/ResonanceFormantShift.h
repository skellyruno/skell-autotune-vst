#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cmath>
#include <complex>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace humtune {
// Causal vocal-tract envelope relocation. Estimate a smooth all-pole LPC
// envelope from past samples, evaluate it at f / 2^(semitones/12), and
// realize the regularized envelope ratio as a minimum-phase FIR. The
// harmonic excitation is never resampled. No transport FIFO, locks or heap.
class ResonanceFormantShift {
public:
    static constexpr int extraLatency=0;
    void prepare(double sr) noexcept {
        rate=std::clamp(std::isfinite(sr)?sr:48000.,8000.,192000.);
        decimation=std::max(1,int(std::lround(rate/12000.)));
        analysisRate=rate/decimation;
        const double w=tau*std::min(4800.,analysisRate*.38)/rate;
        const double a=std::sin(w)*.7071067811865476;
        lpB=(1.-std::cos(w))*.5/(1.+a);lpA1=-2.*std::cos(w)/(1.+a);lpA2=(1.-a)/(1.+a);
        size=std::clamp(int(std::lround(.035*analysisRate)),order+2,int(window[0].size()));
        interval=std::max(1,int(std::lround(.025*analysisRate)));
        fadeFrames=std::max(1,int(std::lround(.012*rate)));
        peakRelease=float(1.-std::exp(-1./(.025*rate)));
        // A short, causal high-band energy detector distinguishes typical
        // sibilant bursts from voiced vowels. No delay or audio buffering.
        const double cw=tau*std::min(3500.,rate*.30)/rate,ca=std::sin(cw)*.7071067811865476;
        consonantB=float((1.+std::cos(cw))*.5/(1.+ca));
        consonantA1=float(-2.*std::cos(cw)/(1.+ca));consonantA2=float((1.-ca)/(1.+ca));
        consonantEnergyAlpha=float(1.-std::exp(-1./(.0015*rate)));
        consonantAttack=float(1.-std::exp(-1./(.001*rate)));
        consonantRelease=float(1.-std::exp(-1./(.008*rate)));
        taps=std::clamp(int(std::lround(.0028*rate)),32,maxTaps);
        fftSize=256;while(fftSize<2*taps)fftSize*=2;
        for(int i=0;i<size;++i)taper[i]=.54-.46*std::cos(tau*i/double(size-1));
        // All twiddle tables prepared outside the callback.
        for(int i=0;i<fftSize/2;++i)twiddle[i]=std::polar(1.,-tau*i/fftSize);
        analysisFFT=512;while(analysisFFT<size)analysisFFT*=2;
        for(int i=0;i<analysisFFT/2;++i)analysisTwiddle[i]=std::polar(1.,-tau*i/analysisFFT);
        for(int k=0;k<=analysisFFT/2;++k){
            const double hz=double(k)*analysisRate/analysisFFT;
            analysisDenom[k]=std::max(.01,std::norm(1.-.92*std::polar(1.,-tau*hz/analysisRate)));
        }
        const double upper=std::min(rate*.47,10000.);
        for(int k=0;k<=fftSize/2;++k){
            const double hz=double(k)*rate/fftSize;
            bins[k]={hz,std::clamp((hz-70.)/150.,0.,1.)*std::clamp((upper-hz)/4500.,0.,1.),
                hz<upper?std::polar(1.,-tau*std::clamp(hz,100.,analysisRate*.46)/analysisRate):C{},
                hz<=analysisRate*.46?std::max(.01,std::norm(1.-.92*std::polar(1.,-tau*hz/analysisRate))):0.};
        }
        activeBins=0;while(activeBins<=fftSize/2&&bins[activeBins].hz<upper)++activeBins;
        for(int k=0;k<taps;++k)tailWindow[k]=k<taps*3/4?1.:.5+.5*std::cos(3.141592653589793*(k-taps*3/4)/double(std::max(1,taps-1-taps*3/4)));
        const double damping=std::exp(-3.141592653589793*90./analysisRate);double d=1.;
        for(int k=1;k<=order;++k){d*=damping;radial[k]=d;}
        cachedTarget=99.f;
        reset(); target=0.f;
    }
    void setSemitones(float st) noexcept {
        target=std::isfinite(st)?std::clamp(st,-12.f,12.f):0.f;
        if(std::abs(target)>1.e-5f){
            const int sign=target>0.f?1:-1;
            if(lastSign!=0&&sign!=lastSign)urgentDesign=true;
            lastSign=sign;
        }else urgentDesign=false;
        if(!running&&std::abs(target)>1.e-5f){reset();running=true;lastSign=target>0.f?1:-1;}
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(!running)return {l,r};
        const float input[]{std::isfinite(l)?l:0.f,std::isfinite(r)?r:0.f};
        // Analyze each channel independently; summing autocorrelations avoids
        // cancellation and waveform splices when channel dominance changes.
        double low[]{input[0],input[1]};
        for(int c=0;c<2;++c)for(auto& s:antiAlias[c]){const double y=lpB*low[c]+s.z1;s.z1=2.*lpB*low[c]-lpA1*y+s.z2;s.z2=lpB*low[c]-lpA2*y;low[c]=y;}
        if(++decTick>=decimation){decTick=0;
            for(int c=0;c<2;++c){window[c][write]=low[c]-.92*prev[c];prev[c]=low[c];}
            write=(write+1)%size;filled=std::min(size,filled+1);
            // Do not publish a design from the opposite side of an automated
            // zero crossing. The existing bank remains until a valid replacement.
            if(job!=Job::idle&&(std::abs(target)<1.e-5f||target*designTarget<0.f)){job=Job::idle;cachedTarget=99.f;}
            const bool scheduled=++tick>=interval;
            if(scheduled)tick=0;
            if((scheduled||urgentDesign)&&filled==size&&!transition&&job==Job::idle&&std::abs(target)>1.e-5f){
                urgentDesign=false;tick=0;beginAnalysis();
            }
            if(job!=Job::idle){
                // At ordinary sample rates, spread the FFT and envelope work
                // over at most two small units per analysis tick. High rates
                // retain one unit per tick. Audio runs from the last valid FIR.
                const int steps=rate<=48000.?2:1;
                for(int i=0;i<steps&&job!=Job::idle;++i)stepAnalysis();
            }
        }
        if(std::abs(target)<1.e-5f&&!transition&&!identity[active])startIdentity();
        // Duplicated circular input gives a contiguous newest-first FIR vector.
        if(--position<0)position=taps-1;
        for(int c=0;c<2;++c)history[c][position]=history[c][position+taps]=input[c];
        // Identical input histories need only one convolution. A differing
        // sample invalidates the shortcut until it has left the entire FIR.
        if(std::bit_cast<uint32_t>(input[0])!=std::bit_cast<uint32_t>(input[1]))equalRun=0;
        else if(equalRun<taps)++equalRun;
        const bool identical=equalRun>=taps;
        std::array<float,2> output{};
        const float mix=transition?std::min(1.f,float(fadePosition+1)/fadeFrames):0.f;
        if(identical){
            const float* h=history[0].data()+position;
            float from,to;
            if(rate>=192000.&&transition&&!identity[active]&&!identity[1-active]){
                const auto both=dotMonoPair(coeff[active].data(),coeff[1-active].data(),h,taps);
                from=both[0];to=both[1];
            }else{
                from=identity[active]?input[0]:dot(coeff[active].data(),h,taps);
                to=!transition?from:identity[1-active]?input[0]:dot(coeff[1-active].data(),h,taps);
            }
            const float y=from+(to-from)*mix;output[0]=output[1]=std::isfinite(y)?y:input[0];
        }else{
            const float* l=history[0].data()+position;const float* r=history[1].data()+position;
            std::array<float,2> from,to;
            if(rate>=192000.&&transition&&!identity[active]&&!identity[1-active]){
                const auto both=dotStereoPair(coeff[active].data(),coeff[1-active].data(),l,r,taps);
                from=both[0];to=both[1];
            }else{
                from=identity[active]?std::array<float,2>{input[0],input[1]}:dotStereo(coeff[active].data(),l,r,taps);
                to=!transition?from:identity[1-active]?std::array<float,2>{input[0],input[1]}:dotStereo(coeff[1-active].data(),l,r,taps);
            }
            for(int c=0;c<2;++c){const float y=from[c]+(to[c]-from[c])*mix;output[c]=std::isfinite(y)?y:input[c];}
        }
        // Preserve the already tuned excitation during high-band-dominant
        // consonants. Shared detector and crossfade retain stereo balance.
        float high=0.f,energy=0.f;
        for(int c=0;c<2;++c){auto& state=consonantState[c];const float x=input[c];
            const float h=consonantB*x+state[0];
            state[0]=-2.f*consonantB*x-consonantA1*h+state[1];
            state[1]=consonantB*x-consonantA2*h;
            high+=h*h;energy+=x*x;
        }
        consonantHigh+=consonantEnergyAlpha*(high-consonantHigh);
        consonantFull+=consonantEnergyAlpha*(energy-consonantFull);
        float want=0.f;
        if(consonantFull>1.e-8f&&consonantHigh>.24f*consonantFull)
            want=consonantHigh>=.54f*consonantFull?1.f:(consonantHigh/consonantFull-.24f)/.30f;
        consonantMix+=(want-consonantMix)*(want>consonantMix?consonantAttack:consonantRelease);
        if(consonantMix<1.e-6f)consonantMix=0.f;
        for(int c=0;c<2;++c)output[c]+=(input[c]-output[c])*consonantMix;
        // Any nonidentity filter can overshoot on a new vowel or transient.
        // Keep the measured stereo-linked guard active during either bank.
        // Identity is untouched and the existing release law remains causal.
        const bool protect=!identity[active]||(transition&&!identity[1-active]);
        if(protect||peakGain<1.f){
            const float peak=std::max(std::abs(output[0]),std::abs(output[1]));
            const float desired=protect&&peak>.97f?.97f/peak:1.f;
            peakGain=desired<peakGain?desired:std::min(desired,peakGain+peakRelease*(1.f-peakGain));
            if(peakGain>1.f-1.e-6f)peakGain=1.f;
            output[0]*=peakGain;output[1]*=peakGain;
        }
        if(transition&&++fadePosition>=fadeFrames){active=1-active;transition=false;}
        if(std::abs(target)<1.e-5f&&!transition&&identity[active]){reset();return {l,r};}
        return output;
    }
private:
    static constexpr int order=14,maxTaps=544,maxFFT=2048;
    static constexpr double tau=6.283185307179586;
    using C=std::complex<double>;
    struct State{double z1=0,z2=0;};
    static float dot(const float* a,const float* b,int n) noexcept {
        float x0=0,x1=0,x2=0,x3=0,x4=0,x5=0,x6=0,x7=0;int i=0;
        for(;i+7<n;i+=8){x0+=a[i]*b[i];x1+=a[i+1]*b[i+1];x2+=a[i+2]*b[i+2];x3+=a[i+3]*b[i+3];
            x4+=a[i+4]*b[i+4];x5+=a[i+5]*b[i+5];x6+=a[i+6]*b[i+6];x7+=a[i+7]*b[i+7];}
        float sum=((x0+x1)+(x2+x3))+((x4+x5)+(x6+x7));for(;i<n;++i)sum+=a[i]*b[i];return sum;
    }
    static std::array<float,2> dotStereo(const float* a,const float* l,const float* r,int n) noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        __m128 l0=_mm_setzero_ps(),l1=l0,r0=l0,r1=l0;int i=0;
        for(;i+7<n;i+=8){const auto a0=_mm_loadu_ps(a+i),a1=_mm_loadu_ps(a+i+4);
            l0=_mm_add_ps(l0,_mm_mul_ps(a0,_mm_loadu_ps(l+i)));l1=_mm_add_ps(l1,_mm_mul_ps(a1,_mm_loadu_ps(l+i+4)));
            r0=_mm_add_ps(r0,_mm_mul_ps(a0,_mm_loadu_ps(r+i)));r1=_mm_add_ps(r1,_mm_mul_ps(a1,_mm_loadu_ps(r+i+4)));}
        alignas(16) float x[8],y[8];_mm_store_ps(x,l0);_mm_store_ps(x+4,l1);_mm_store_ps(y,r0);_mm_store_ps(y+4,r1);
        float left=((x[0]+x[1])+(x[2]+x[3]))+((x[4]+x[5])+(x[6]+x[7]));
        float right=((y[0]+y[1])+(y[2]+y[3]))+((y[4]+y[5])+(y[6]+y[7]));
        for(;i<n;++i){left+=a[i]*l[i];right+=a[i]*r[i];}return {left,right};
#else
        return {dot(a,l,n),dot(a,r,n)};
#endif
    }
    static std::array<std::array<float,2>,2> dotStereoPair(const float* a,const float* b,const float* l,const float* r,int n) noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        __m128 al0=_mm_setzero_ps(),al1=al0,ar0=al0,ar1=al0,bl0=al0,bl1=al0,br0=al0,br1=al0;
        int i=0;
        for(;i+7<n;i+=8){
            const auto l0=_mm_loadu_ps(l+i),l1=_mm_loadu_ps(l+i+4),r0=_mm_loadu_ps(r+i),r1=_mm_loadu_ps(r+i+4);
            const auto a0=_mm_loadu_ps(a+i),a1=_mm_loadu_ps(a+i+4),b0=_mm_loadu_ps(b+i),b1=_mm_loadu_ps(b+i+4);
            al0=_mm_add_ps(al0,_mm_mul_ps(a0,l0));al1=_mm_add_ps(al1,_mm_mul_ps(a1,l1));
            ar0=_mm_add_ps(ar0,_mm_mul_ps(a0,r0));ar1=_mm_add_ps(ar1,_mm_mul_ps(a1,r1));
            bl0=_mm_add_ps(bl0,_mm_mul_ps(b0,l0));bl1=_mm_add_ps(bl1,_mm_mul_ps(b1,l1));
            br0=_mm_add_ps(br0,_mm_mul_ps(b0,r0));br1=_mm_add_ps(br1,_mm_mul_ps(b1,r1));
        }
        auto reduce=[](__m128 x0,__m128 x1){alignas(16) float x[8];_mm_store_ps(x,x0);_mm_store_ps(x+4,x1);return ((x[0]+x[1])+(x[2]+x[3]))+((x[4]+x[5])+(x[6]+x[7]));};
        float al=reduce(al0,al1),ar=reduce(ar0,ar1),bl=reduce(bl0,bl1),br=reduce(br0,br1);
        for(;i<n;++i){al+=a[i]*l[i];ar+=a[i]*r[i];bl+=b[i]*l[i];br+=b[i]*r[i];}
        return {{{al,ar},{bl,br}}};
#else
        return {dotStereo(a,l,r,n),dotStereo(b,l,r,n)};
#endif
    }
    static std::array<float,2> dotMonoPair(const float* a,const float* b,const float* h,int n) noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        __m128 a0=_mm_setzero_ps(),a1=a0,b0=a0,b1=a0;int i=0;
        for(;i+7<n;i+=8){const auto h0=_mm_loadu_ps(h+i),h1=_mm_loadu_ps(h+i+4);
            a0=_mm_add_ps(a0,_mm_mul_ps(_mm_loadu_ps(a+i),h0));a1=_mm_add_ps(a1,_mm_mul_ps(_mm_loadu_ps(a+i+4),h1));
            b0=_mm_add_ps(b0,_mm_mul_ps(_mm_loadu_ps(b+i),h0));b1=_mm_add_ps(b1,_mm_mul_ps(_mm_loadu_ps(b+i+4),h1));}
        auto reduce=[](__m128 x0,__m128 x1){alignas(16) float x[8];_mm_store_ps(x,x0);_mm_store_ps(x+4,x1);return ((x[0]+x[1])+(x[2]+x[3]))+((x[4]+x[5])+(x[6]+x[7]));};
        float aa=reduce(a0,a1),bb=reduce(b0,b1);for(;i<n;++i){aa+=a[i]*h[i];bb+=b[i]*h[i];}return {aa,bb};
#else
        return {dot(a,h,n),dot(b,h,n)};
#endif
    }
    void reset() noexcept {
        for(auto& w:window)w.fill(0.);
        for(auto& h:history)h.fill(0.f);
        antiAlias.fill({});prev.fill(0.);equalRun=taps;peakGain=1.f;
        consonantState={};consonantHigh=consonantFull=consonantMix=0.f;
        lastSign=0;urgentDesign=false;write=filled=tick=decTick=position=active=fadePosition=0;transition=false;running=false;identity={true,true};job=Job::idle;cachedTarget=99.f;
    }
    void startIdentity() noexcept {if(!transition&&!identity[active]){identity[1-active]=true;fadePosition=0;transition=true;}}
    // High-rate coefficient design is scheduled in small units on the existing
    // decimated clock. No new audio FIFO, worker, allocation or lock. The
    // existing active FIR stays valid until a complete replacement is ready.
    enum class Job {idle,autocorrelation,solve,measurePower,bins,compensation,fft,cepstrum,exponent,finish};
    void beginAnalysis() noexcept {
        double meanL=0.,meanR=0.;
        for(int i=0,p=write;i<size;++i){meanL+=window[0][p];meanR+=window[1][p];if(++p==size)p=0;}
        meanL/=size;meanR/=size;
        for(int i=0,p=write;i<size;++i){analysisX[i]=(window[0][p]-meanL)*taper[i];analysisY[i]=(window[1][p]-meanR)*taper[i];if(++p==size)p=0;}
        designTarget=target;
        // Shape only intermediate upward shifts, preserving both endpoints.
        designDepth=1.45-.35*std::sin(3.141592653589793*std::clamp(double(designTarget)/12.,0.,1.));
        cursor=0;job=Job::autocorrelation;
    }
    void beginFFT(bool inverse,Job next) noexcept {
        fftInverse=inverse;fftNext=next;fftLength=0;cursor=0;job=Job::fft;
    }
    void stepFFT() noexcept {
        const bool measuring=fftNext==Job::measurePower;
        const int length=measuring?analysisFFT:fftSize;
        const auto& table=measuring?analysisTwiddle:twiddle;
        if(fftLength==0){
            for(int i=1,j=0;i<length;++i){int bit=length>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(spectrum[i],spectrum[j]);}
            fftLength=2;return;
        }
        if(fftLength<=length){
            const int len=fftLength,step=length/len;
            for(int i=0;i<length;i+=len)for(int j=0;j<len/2;++j){const C w=fftInverse?std::conj(table[j*step]):table[j*step];const C u=spectrum[i+j],v=spectrum[i+j+len/2]*w;spectrum[i+j]=u+v;spectrum[i+j+len/2]=u-v;}
            fftLength*=2;return;
        }
        if(fftInverse)for(int i=0;i<length;++i)spectrum[i]/=double(length);
        cursor=0;job=fftNext;
    }
    double logEnvelope(C z) const noexcept {
        C v=lpc[order];for(int k=order-1;k>=0;--k)v=v*z+lpc[k];return -.5*std::log(std::max(1.e-9,std::norm(v)));
    }
    void stepAnalysis() noexcept {
        switch(job){
        case Job::idle:return;
        case Job::autocorrelation: {
            const int end=std::min(cursor+2,order+1);
            for(int j=cursor;j<end;++j){double l=0.,rgt=0.;for(int i=j;i<size;++i){l+=analysisX[i]*analysisX[i-j];rgt+=analysisY[i]*analysisY[i-j];}correlation[j]=.5*(l+rgt);}
            cursor=end;if(cursor==order+1)job=Job::solve;return;
        }
        case Job::solve: {
            if(correlation[0]<1.e-8){job=Job::idle;startIdentity();return;}
            double error=correlation[0]*1.003;lpc.fill(0.);lpc[0]=1.;
            for(int k=1;k<=order;++k){double v=correlation[k];for(int j=1;j<k;++j)v+=lpc[j]*correlation[k-j];
                const double reflection=std::clamp(-v/std::max(1.e-14,error),-.98,.98);
                const auto previous=lpc;for(int j=1;j<k;++j)lpc[j]=previous[j]+reflection*previous[k-j];
                lpc[k]=reflection;error*=1.-reflection*reflection;
            }
            for(int k=1;k<=order;++k)lpc[k]*=radial[k];
            designRatio=std::exp2(double(designTarget)/12.);powerIn=powerOut=0.;cursor=0;
            if(designTarget<0.f){
                // Pack the two real windows in a single complex FFT. Their
                // summed power follows from mirrored bin magnitudes.
                for(int i=0;i<analysisFFT;++i)spectrum[i]=i<size?C(analysisX[i],analysisY[i]):C{};
                measuredPower.fill(0.);beginFFT(false,Job::measurePower);
            }else job=Job::bins;
            return;
        }
        case Job::measurePower: {
            const int end=std::min(cursor+64,analysisFFT/2+1);
            for(int k=cursor;k<end;++k){
                const double p=(std::norm(spectrum[k])+std::norm(spectrum[(analysisFFT-k)%analysisFFT]))/analysisDenom[k];
                const double bin=double(k)*analysisRate/analysisFFT*fftSize/rate;
                const int lo=int(bin);const double f=bin-lo;
                if(lo<activeBins)measuredPower[lo]+=p*(1.-f);
                if(lo+1<activeBins)measuredPower[lo+1]+=p*f;
            }
            cursor=end;if(cursor==analysisFFT/2+1){cursor=0;job=Job::bins;}return;
        }
        case Job::bins: {
            const int end=std::min(cursor+16,activeBins);
            for(int k=cursor;k<end;++k){const auto& bin=bins[k];
                if(designTarget!=cachedTarget)shiftedZ[k]=std::polar(1.,-tau*std::clamp(bin.hz/designRatio,100.,analysisRate*.46)/analysisRate);
                const double original=logEnvelope(bin.z),wanted=logEnvelope(shiftedZ[k]);
                const double logGain=bin.edge*std::clamp(designDepth*(wanted-original),-3.20,2.05);
                spectrum[k]=logGain;
                if(bin.powerDenom>0.){const double p=designTarget<0.f?measuredPower[k]:std::exp(2.*original)/bin.powerDenom;powerIn+=p;powerOut+=p*std::exp(2.*logGain);}
            }
            cursor=end;
            if(cursor==activeBins){cachedTarget=designTarget;compensation=std::clamp(.5*std::log(std::max(1.e-12,powerIn)/std::max(1.e-12,powerOut)),-.69,designTarget<0.f?1.15:.69);cursor=0;job=Job::compensation;}
            return;
        }
        case Job::compensation: {
            const int end=std::min(cursor+128,fftSize/2+1);
            const double amount=std::clamp((double(designTarget)-6.)/6.,0.,1.);
            const double preserve=std::clamp(double(designTarget)/12.,0.,1.);
            for(int k=cursor;k<end;++k){
                if(k>=activeBins)spectrum[k]=0.;
                double gain=std::clamp(spectrum[k].real()+compensation*bins[k].edge,-3.20,1.9);
                // Progressively protect the pitch-bearing lower partials at
                // upward shifts. Keep the established extra lift above +6.
                const double protectedFloor=-.20+(-2.2-(-.20))*std::clamp((bins[k].hz-300.)/300.,0.,1.);
                gain+=preserve*(std::max(gain,protectedFloor)-gain)+amount*.35*bins[k].edge;
                // Modestly reduce the strongest upward spectral peaks so the
                // FIR norm bound attenuates the remaining vocal less.
                spectrum[k]=std::min(gain,1.9-preserve*(1.9-1.83));
                if(k>0&&k<fftSize/2)spectrum[fftSize-k]=spectrum[k];
            }
            cursor=end;if(cursor==fftSize/2+1)beginFFT(true,Job::cepstrum);return;
        }
        case Job::fft:stepFFT();return;
        case Job::cepstrum:
            for(int k=1;k<fftSize/2;++k)spectrum[k]*=2.;
            for(int k=fftSize/2+1;k<fftSize;++k)spectrum[k]=0.;
            beginFFT(false,Job::exponent);return;
        case Job::exponent: {
            const int end=std::min(cursor+128,fftSize);
            for(int k=cursor;k<end;++k)spectrum[k]=std::exp(spectrum[k]);
            cursor=end;if(cursor==fftSize)beginFFT(true,Job::finish);return;
        }
        case Job::finish: {
            auto& h=coeff[1-active];double norm=0.;
            for(int k=0;k<taps;++k){h[k]=float(spectrum[k].real()*tailWindow[k]);norm+=std::abs(h[k]);}
            job=Job::idle;
            if(!std::isfinite(norm)||norm<1.e-6){startIdentity();return;}
            if(norm>6.)for(int k=0;k<taps;++k)h[k]*=float(6./norm);
            identity[1-active]=false;fadePosition=0;transition=true;return;
        }
        }
    }
    Job job=Job::idle,fftNext=Job::idle;
    bool fftInverse=false;int fftLength=0,cursor=0;
    float designTarget=0.f;double designDepth=1.45,designRatio=1.,powerIn=0.,powerOut=0.,compensation=0.;
    std::array<double,640> analysisX{},analysisY{};
    std::array<double,order+1> correlation{},lpc{};
    struct Bin{double hz=0.,edge=0.;C z{};double powerDenom=0.;};
    std::array<Bin,maxFFT/2+1> bins{};std::array<C,maxFFT/2+1> shiftedZ{};
    std::array<double,maxTaps> tailWindow{};std::array<double,order+1> radial{};
    int activeBins=0,analysisFFT=512;float cachedTarget=99.f;
    std::array<C,maxFFT/2> analysisTwiddle{};
    std::array<double,maxFFT/2+1> analysisDenom{},measuredPower{};
    std::array<std::array<double,640>,2> window{};std::array<double,640> taper{};std::array<std::array<float,maxTaps*2>,2> history{};
    std::array<std::array<float,maxTaps>,2> coeff{};std::array<bool,2> identity{true,true};
    float peakGain=1.f,peakRelease=0.f;
    std::array<std::array<float,2>,2> consonantState{};
    float consonantB=0.f,consonantA1=0.f,consonantA2=0.f;
    float consonantEnergyAlpha=0.f,consonantAttack=0.f,consonantRelease=0.f;
    float consonantHigh=0.f,consonantFull=0.f,consonantMix=0.f;
    std::array<C,maxFFT> spectrum{};std::array<C,maxFFT/2> twiddle{};
    std::array<std::array<State,2>,2> antiAlias{};std::array<double,2> prev{};
    double rate=48000.,analysisRate=12000.,lpB=0,lpA1=0,lpA2=0;
    int size=420,interval=288,decimation=4,write=0,filled=0,tick=0,decTick=0,position=0,taps=168,fftSize=1024;
    int active=0,fadeFrames=1,fadePosition=0,equalRun=0,lastSign=0;float target=0;bool running=false,transition=false,urgentDesign=false;
};
} // namespace humtune
