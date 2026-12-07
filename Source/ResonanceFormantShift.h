#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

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
        size=std::clamp(int(std::lround(.035*analysisRate)),order+2,int(window.size()));
        interval=std::max(1,int(std::lround(.025*analysisRate)));
        smooth=1.-std::exp(-1./(.018*rate));
        fadeFrames=std::max(1,int(std::lround(.012*rate)));
        taps=std::clamp(int(std::lround(.0028*rate)),32,maxTaps);
        fftSize=256;while(fftSize<2*taps)fftSize*=2;
        for(int i=0;i<size;++i)taper[i]=.54-.46*std::cos(tau*i/double(size-1));
        // All twiddle tables prepared outside the callback.
        for(int i=0;i<fftSize/2;++i)twiddle[i]=std::polar(1.,-tau*i/fftSize);
        reset(); target=0.f;
    }
    void setSemitones(float st) noexcept {
        target=std::isfinite(st)?std::clamp(st,-12.f,12.f):0.f;
        if(!running&&std::abs(target)>1.e-5f){reset();running=true;}
    }
    std::array<float,2> process(float l,float r) noexcept {
        if(!running)return {l,r};
        const float input[]{std::isfinite(l)?l:0.f,std::isfinite(r)?r:0.f};
        for(int c=0;c<2;++c){const auto x=input[c];lanePower[c]+=smooth*(double(x)*x-lanePower[c]);}
        double low=input[lanePower[1]>1.25*lanePower[0]?1:0];
        for(auto& s:antiAlias){const double y=lpB*low+s.z1;s.z1=2.*lpB*low-lpA1*y+s.z2;s.z2=lpB*low-lpA2*y;low=y;}
        if(++decTick>=decimation){decTick=0;
            const double pre=low-.92*prev;prev=low;window[write]=pre;write=(write+1)%size;filled=std::min(size,filled+1);
            if(++tick>=interval){tick=0;if(filled==size&&!transition&&std::abs(target)>1.e-5f)analyze();}
        }
        if(std::abs(target)<1.e-5f&&!transition&&!identity[active])startIdentity();
        // Duplicated circular input gives a contiguous newest-first FIR vector.
        if(--position<0)position=taps-1;
        for(int c=0;c<2;++c)history[c][position]=history[c][position+taps]=input[c];
        std::array<float,2> output{};
        const float mix=transition?std::min(1.f,float(fadePosition+1)/fadeFrames):0.f;
        for(int c=0;c<2;++c){const float* h=history[c].data()+position;
            const float from=identity[active]?input[c]:dot(coeff[active].data(),h,taps);
            const float to=!transition?from:identity[1-active]?input[c]:dot(coeff[1-active].data(),h,taps);
            const float y=from+(to-from)*mix;output[c]=std::isfinite(y)?y:input[c];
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
    void reset() noexcept {
        window.fill(0.);for(auto& h:history)h.fill(0.f);antiAlias.fill({});lanePower.fill(0.);
        prev=0;write=filled=tick=decTick=position=active=fadePosition=0;transition=false;running=false;identity={true,true};
    }
    void startIdentity() noexcept {if(!transition&&!identity[active]){identity[1-active]=true;fadePosition=0;transition=true;}}
    void fft(bool inverse) noexcept {
        for(int i=1,j=0;i<fftSize;++i){int bit=fftSize>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(spectrum[i],spectrum[j]);}
        for(int len=2;len<=fftSize;len*=2){const int step=fftSize/len;
            for(int i=0;i<fftSize;i+=len)for(int j=0;j<len/2;++j){const C w=inverse?std::conj(twiddle[j*step]):twiddle[j*step];const C u=spectrum[i+j],v=spectrum[i+j+len/2]*w;spectrum[i+j]=u+v;spectrum[i+j+len/2]=u-v;}}
        if(inverse)for(int i=0;i<fftSize;++i)spectrum[i]/=double(fftSize);
    }
    void analyze() noexcept {
        std::array<double,640> x{};double mean=0.;
        for(int i=0;i<size;++i)mean+=window[(write+i)%size];
        mean/=size;
        for(int i=0;i<size;++i)x[i]=(window[(write+i)%size]-mean)*taper[i];
        std::array<double,order+1> r{},a{};
        for(int j=0;j<=order;++j)for(int i=j;i<size;++i)r[j]+=x[i]*x[i-j];
        if(r[0]<1.e-8){startIdentity();return;}
        // Regularization avoids overfitting individual harmonics and narrow
        // unstable peaks. Levinson-Durbin operates only on past input.
        double error=r[0]*1.003;a[0]=1.;
        for(int k=1;k<=order;++k){double v=r[k];for(int j=1;j<k;++j)v+=a[j]*r[k-j];
            const double reflection=std::clamp(-v/std::max(1.e-14,error),-.98,.98);
            const auto previous=a;for(int j=1;j<k;++j)a[j]=previous[j]+reflection*previous[k-j];
            a[k]=reflection;error*=1.-reflection*reflection;
        }
        // Bandwidth expansion: 90 Hz radial decay suppresses excitation
        // leakage into the tract estimate without imposing a pitch shift.
        const double damping=std::exp(-3.141592653589793*90./analysisRate);double d=1.;
        for(int k=1;k<=order;++k){d*=damping;a[k]*=d;}
        auto logEnvelope=[&](double hz){const C z=std::polar(1.,-tau*std::clamp(hz,100.,analysisRate*.46)/analysisRate);
            C v=a[order];for(int k=order-1;k>=0;--k)v=v*z+a[k];return -.5*std::log(std::max(1.e-9,std::norm(v)));};
        const double ratio=std::exp2(double(target)/12.);
        double powerIn=0.,powerOut=0.;
        // Compute the gain ratio in log magnitude, with the shifted and
        // original envelopes explicitly evaluated at their physical frequencies.
        // Taper high frequencies to unity to preserve consonant clarity.
        for(int k=0;k<=fftSize/2;++k){const double hz=double(k)*rate/fftSize;
            if(hz>=std::min(rate*.47,10000.)){spectrum[k]=0.;continue;}
            const double original=logEnvelope(hz),wanted=logEnvelope(hz/ratio);
            const double low=std::clamp((hz-70.)/150.,0.,1.);
            const double high=std::clamp((std::min(rate*.47,10000.)-hz)/4500.,0.,1.);
            const double edge=low*high;
            const double logGain=edge*std::clamp(1.45*(wanted-original),-3.20,2.05); // bounded log amplitude ratio
            spectrum[k]=logGain;
            if(hz<=analysisRate*.46){const auto z=std::polar(1.,-tau*hz/analysisRate);
                const double p=std::exp(2.*original)/std::max(.01,std::norm(1.-.92*z));
                powerIn+=p;powerOut+=p*std::exp(2.*logGain);
            }
        }
        const double compensation=std::clamp(.5*std::log(std::max(1.e-12,powerIn)/std::max(1.e-12,powerOut)),-.69,.69);
        for(int k=0;k<=fftSize/2;++k){const double hz=double(k)*rate/fftSize;
            const double edge=std::clamp((hz-70.)/150.,0.,1.)*std::clamp((std::min(rate*.47,10000.)-hz)/4500.,0.,1.);
            spectrum[k]=std::clamp(spectrum[k].real()+compensation*edge,-3.20,1.9);
            if(k>0&&k<fftSize/2)spectrum[fftSize-k]=spectrum[k];
        }
        // Real cepstrum -> minimum-phase response. No linear-phase pre-ring
        // or fixed group-delay buffer. Crossfade complete bounded FIRs.
        fft(true);for(int k=1;k<fftSize/2;++k)spectrum[k]*=2.;for(int k=fftSize/2+1;k<fftSize;++k)spectrum[k]=0.;
        fft(false);for(int k=0;k<fftSize;++k)spectrum[k]=std::exp(spectrum[k]);fft(true);
        auto& h=coeff[1-active];double norm=0.;
        for(int k=0;k<taps;++k){const double tail=k<taps*3/4?1.:.5+.5*std::cos(3.141592653589793*(k-taps*3/4)/double(std::max(1,taps-1-taps*3/4)));
            h[k]=float(spectrum[k].real()*tail);norm+=std::abs(h[k]);}
        // Bounded l1 norm protects arbitrary input transients; no hard clip.
        if(!std::isfinite(norm)||norm<1.e-6){startIdentity();return;}
        if(norm>6.)for(int k=0;k<taps;++k)h[k]*=float(6./norm);
        identity[1-active]=false;fadePosition=0;transition=true;
    }
    std::array<double,640> window{},taper{};std::array<std::array<float,maxTaps*2>,2> history{};
    std::array<std::array<float,maxTaps>,2> coeff{};std::array<bool,2> identity{true,true};
    std::array<C,maxFFT> spectrum{};std::array<C,maxFFT/2> twiddle{};
    std::array<State,2> antiAlias{};std::array<double,2> lanePower{};
    double rate=48000.,analysisRate=12000.,lpB=0,lpA1=0,lpA2=0,smooth=0,prev=0;
    int size=420,interval=288,decimation=4,write=0,filled=0,tick=0,decTick=0,position=0,taps=168,fftSize=1024;
    int active=0,fadeFrames=1,fadePosition=0;float target=0;bool running=false,transition=false;
};
} // namespace humtune
