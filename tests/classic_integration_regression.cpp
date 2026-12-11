#include "../Source/ClassicEngine.h"
#include "../Source/SignalFeedback.h"
#include "PitchEditTimeline.hpp"
#define snap snap_reference
#include "SnapCore.original.h"
#undef snap
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>
#include <memory>
#include <chrono>
static void need(bool good,const char* message){if(!good){std::cerr<<message<<'\n';std::exit(1);}}
static constexpr double tau=6.283185307179586;
static float tone(double phase){return float(.19*std::sin(phase)+.035*std::sin(2*phase));}
static double peakFrequency(const std::vector<float>& audio,int fs){
    double best=0,frequency=0;const int start=fs, end=std::min(int(audio.size()),fs+fs/2);
    for(double f=200;f<=270;f+=.5){double re=0,im=0;for(int i=start;i<end;++i){
        const double w=.5-.5*std::cos(tau*(i-start)/double(end-start));
        re+=w*audio[i]*std::cos(tau*f*i/fs);im+=w*audio[i]*std::sin(tau*f*i/fs);}
        const double power=re*re+im*im;if(power>best){best=power;frequency=f;}
    }return frequency;
}
int main(){
    using Engine=humtune::ClassicEngine;
    need(Engine::humanizeCents(1.f,.08f)==0.f,"humanize onset protection");
    need(Engine::humanizeCents(1.f,.55f)==18.f,"humanize maximum");
    need(Engine::humanizeCents(.5f,.55f)==9.f,"humanize amount law");
    need(Engine::humanizeCents(1.f,.3f)>0.f&&Engine::humanizeCents(1.f,.3f)<18.f,"humanize sustained ramp");
    // Confidence dips must not restart a sustained note. A genuine note
    // transition must release the deadband, not drop it in a single hop.
    {
        skellytune::classic::HumanizeEnvelope h;
        constexpr double dt=.0027;
        for(int i=0;i<250;++i)h.tick(57,.95,dt,1.);
        need(std::abs(h.cents-18.)<1.e-9,"Humanize envelope maximum");
        for(int i=0;i<10;++i)h.tick(57,.45,dt,1.);
        need(std::abs(h.cents-18.)<1.e-9,"brief confidence loss retains sustain");
        h.tick(57,.95,dt,1.);
        need(std::abs(h.cents-18.)<1.e-9,"same-note return retains sustain");
        double previous=h.cents;
        for(int i=0;i<10;++i){h.tick(59,.95,dt,1.);
            need(std::abs(h.cents-previous)<=720.*dt+1.e-9,"bounded Humanize transition");previous=h.cents;}
        need(h.cents<1.e-9,"new-note onset recovers full correction");
        for(int i=0;i<250;++i)h.tick(59,.95,dt,1.);
        h.tick(59,.95,dt,0.);
        need(h.cents>16.&&h.cents<18.,"Humanize automation release");
        for(int i=0;i<15;++i)h.tick(59,.95,dt,0.);
        need(h.cents==0.,"Humanize zero after release");
    }
    // Short uncertainty must not reset Humanize; real phrase gaps must.
    // Exercise different detector-hop clocks and abrupt automation, rather
    // than assuming a fixed callback duration or integer sample rate.
    for(double dt:{.001,.0027,.005,.010}){
        skellytune::classic::HumanizeEnvelope h;
        auto tick=[&](int note,double confidence,double amount){const double before=h.cents;
            h.tick(note,confidence,dt,amount);
            need(std::isfinite(h.cents)&&h.cents>=0.&&h.cents<=18.&&
                 std::abs(h.cents-before)<=720.*dt+1.e-9,"Humanize bounded hop transition");};
        for(int i=0;i<int(std::ceil(.65/dt));++i)tick(57,.95,1.);
        need(h.cents==18.,"Humanize sustain at varying detector rates");
        for(int i=0;i<int(std::floor(.030/dt));++i)tick(-1,.0,1.);
        need(h.note==57&&h.cents==18.,"short unvoiced gap retains Humanize");
        tick(57,.95,1.);need(h.cents==18.&&h.gap==0.,"short gap return");
        for(int i=0;i<int(std::ceil(.090/dt));++i)tick(-1,.0,1.);
        need(h.note==-1&&h.age==0.&&h.cents==0.,"phrase gap resets Humanize");
        for(int i=0;i<int(std::floor(.080/dt));++i){tick(57,.95,1.);need(h.cents==0.,"same-note rearticulation receives onset protection");}
        for(int i=0;i<int(std::ceil(.55/dt));++i)tick(57,.95,1.);
        tick(57,.95,.5);need(h.cents<18.&&h.cents>=9.,"half Humanize automation slew");
        for(int i=0;i<int(std::ceil(.030/dt));++i)tick(57,.95,.5);
        need(h.cents==9.,"half Humanize settles");
        for(int i=0;i<int(std::ceil(.030/dt));++i)tick(57,.95,0.);
        need(h.cents==0.,"zero Humanize automation settles");
    }
    skellytune::feedback::Signal signal;
    for(int i=0;i<30;++i)signal.update(220,246.94f,195,.95f,.15f,57,59,.03f,true);
    need(signal.direction>.8f&&signal.correction>.9f&&signal.locked>.6f,"orb pitch feedback");
    need(signal.runeGain(0,9.5f/12.f)>signal.runeGain(0,1.5f/12.f),"detected note rune mapping");
    signal.update(0,0,0,0,0,-1,-1,.03f,false);need(signal.confidence==0&&signal.correction==0,"power off feedback");
    skelly::PitchEditTimeline timeline;need(timeline.add({100,300,59})>=0,"edit insert");
    need(timeline.targetAt(99)==-1&&timeline.targetAt(100)==59&&timeline.targetAt(300)==-1,"edit boundaries");
    need(timeline.framesUntilBoundary(90,0,1024,48000.)==480,"sample boundary");
    need(timeline.undoLast()&&!timeline.hasEdits(),"undo edit");
    for(int fs:{44100,48000,96000,192000}){
        std::array<bool,12> mask{};mask[9]=true;
        Engine e;e.setCustomScale(mask);e.prepare(fs,127);
        snap_reference::Engine original;original.prepare(fs,2);snap_reference::Params p;
        p.mode=0;p.latencyMs=0;p.mask=1u<<9;p.refHz=440;p.retuneMs=0;p.amount=1;p.minHz=80;
        original.setParams(p);original.reset();
        const int delay=std::max(8,int(std::lround(.0002*fs)));
        need(e.getLatencySamples()==delay&&original.actualDelaySamples()==delay,"native delay mismatch");
        const int n=fs*2;std::vector<float> l(n),r(n);for(int i=0;i<n;++i){l[i]=tone(tau*225*i/fs);r[i]=-.55f*l[i];}
        auto x=l,y=r;
        for(int i=0;i<n;i+=127){float* a[]={l.data()+i,r.data()+i};float* b[]={x.data()+i,y.data()+i};int k=std::min(127,n-i);e.process(a,2,k);original.setParams(p);original.process(b,2,k);}
        double maxError=0;for(int i=fs/4;i<n;++i){need(std::isfinite(l[i])&&std::abs(l[i])<1.f,"nonfinite/unsafe Classic");maxError=std::max(maxError,std::abs(double(l[i])-x[i]));maxError=std::max(maxError,std::abs(double(r[i])-y[i]));}
        need(maxError<1.e-7,"unaltered Classic parity failed");need(e.getTargetMidiNote()==57,"Classic target missing");
        auto sustained=[&](float amount){Engine h;h.setCustomScale(mask);h.setHumanize(amount);h.prepare(fs,127);
            std::array<float,127> b{};for(int i=0;i<n;i+=127){int k=std::min(127,n-i);for(int j=0;j<k;++j)b[j]=tone(tau*225*(i+j)/fs);float* a[]={b.data()};h.process(a,1,k);}return std::abs(h.getCorrectionCents());};
        const float hard=sustained(0.f),natural=sustained(1.f);
        std::cout<<"Humanize applied cents "<<hard<<" -> "<<natural<<"\n";need(hard-natural>10.f&&hard-natural<25.f,"humanize sustained correction not reduced");
        // Same captured input, arbitrary host blocks: the sustained envelope
        // must follow detector hops rather than callback partitioning.
        auto humanRender=[&](int block,float speed){
            auto h=std::make_unique<Engine>();h->setRootNote(9);h->setScaleType(0);h->setRetuneSpeed(speed);h->setHumanize(1.f);h->prepare(fs,block);
            std::vector<float> result(size_t(fs)*3);double phase=0.;
            for(size_t i=0;i<result.size();++i){const double t=double(i)/fs;
                phase+=tau*220.*std::exp2((40.+10.*std::sin(tau*5.*t)+(t>=2.2?200.:0.))/1200.)/fs;
                result[i]=t>=1.1&&t<1.17?0.f:tone(phase);}
            double previous=0.;
            for(size_t i=0;i<result.size();i+=size_t(block)){float* a[]={result.data()+i};const int count=int(std::min<size_t>(block,result.size()-i));h->process(a,1,count);
                const auto now=h->effectiveHumanizeCents();need(now>=0.&&now<=18.000001,"Humanize envelope bounds");
                if(block==32)need(std::abs(now-previous)<3.,"Humanize no instantaneous deadband collapse");
                previous=now;}
            need(h->getLatencySamples()==delay,"Humanize latency unchanged");
            return result;
        };
        for(float speed:{0.f,.2f,1.f}){
            const auto a=humanRender(32,speed),b=humanRender(127,speed),c=humanRender(512,speed);
            need(a==b&&b==c,"Humanize output must be block-size independent");
            for(float x:a)need(std::isfinite(x)&&std::abs(x)<1.f,"Humanize output safety");
        }
        // An explicitly empty keyboard gives exact delayed dry audio, not
        // the Snap core's internal chromatic fallback. Formant-only remains usable.
        auto neutralEngine=std::make_unique<Engine>();neutralEngine->setCustomScale({});neutralEngine->prepare(fs,127);
        std::vector<float> input(n),neutralOut(n);
        for(int i=0;i<n;++i)input[i]=neutralOut[i]=tone(tau*225*i/fs);
        for(int i=0;i<n;i+=127){float* a[]={neutralOut.data()+i};neutralEngine->process(a,1,std::min(127,n-i));}
        for(int i=0;i<n;++i)need(neutralOut[i]==(i<delay?0.f:input[i-delay]),"empty scale must be latency-aligned neutral");
        need(neutralEngine->getTargetMidiNote()==-1&&neutralEngine->getCorrectionCents()==0.f,"empty scale must not expose a target");
        need(neutralEngine->getDetectedHz()>0.f,"neutral scale must retain pitch analysis");
        auto formantOnly=std::make_unique<Engine>();formantOnly->setCustomScale({});formantOnly->setWideFormantSemitones(12.f);formantOnly->prepare(fs,127);
        auto coloured=input;for(int i=0;i<n;i+=127){float* a[]={coloured.data()+i};formantOnly->process(a,1,std::min(127,n-i));}
        double colourDelta=0;for(int i=fs;i<n;++i){need(std::isfinite(coloured[i])&&std::abs(coloured[i])<1.f,"formant-only output safety");colourDelta+=std::abs(coloured[i]-neutralOut[i]);}
        need(colourDelta>1.&&formantOnly->getTargetMidiNote()==-1&&formantOnly->getLatencySamples()==delay,"formant without pitch selection");
        Engine dry;dry.setEnabled(false);dry.setWideFormantSemitones(12.f);dry.prepare(fs,127);
        std::vector<float> impulse(fs/4);impulse[0]=.5f;
        for(int i=0;i<int(impulse.size());i+=127){float* a[]={impulse.data()+i};dry.process(a,1,std::min(127,int(impulse.size())-i));}
        for(int i=0;i<int(impulse.size());++i)need(impulse[i]==(i==delay?.5f:0.f),"bypass impulse PDC mismatch");
        // Bypass must silence all pitch-curve/formant processing and retain PDC.
        auto bypass=std::make_unique<Engine>();bypass->setCustomScale(mask);skellytune::classic::NoteContour bypassCurve;
        bypassCurve.curve={0,2000,{-100,-75,-50,-25,0,25,50,75,100}};
        bypass->setManualCorrection(59,0,100,25,12,bypassCurve);bypass->setEnabled(false);bypass->prepare(fs,127);
        auto bypassAudio=input;for(int i=0;i<n;i+=127){float* a[]={bypassAudio.data()+i};bypass->process(a,1,std::min(127,n-i),nullptr,1000.*i/fs);}
        need(bypassAudio==neutralOut&&bypass->getCorrectionCents()==0.f&&bypass->getLatencySamples()==delay,"power bypass must cover saved curves and formant");
        Engine manual;manual.setCustomScale(mask);manual.setManualTargetMidi(59);manual.prepare(fs,127);
        std::vector<float> rendered(n);for(int i=0;i<n;++i)rendered[i]=tone(tau*220*i/fs);
        std::vector<double> times;times.reserve(n/127+1);
        for(int i=0;i<n;i+=127){float* a[]={rendered.data()+i};const auto start=std::chrono::steady_clock::now();manual.process(a,1,std::min(127,n-i));times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
        need(manual.getTargetMidiNote()==59,"manual absolute note target failed");
        const double pitch=peakFrequency(rendered,fs);need(std::abs(pitch-246.94)<5.,"manual pitch audio failed");
        auto partial=[&](int speed,int strength,int checkpoint,int cents=0){
            auto tuned=std::make_unique<Engine>();tuned->setCustomScale(mask);tuned->setManualCorrection(59,speed,strength,cents);tuned->prepare(fs,127);
            std::vector<float> signal(n);for(int i=0;i<n;++i)signal[i]=tone(tau*220*i/fs);
            float early=0.f;for(int i=0;i<n;i+=127){float* a[]={signal.data()+i};tuned->process(a,1,std::min(127,n-i));if(i<checkpoint)early=tuned->getCorrectionCents();}
            need(tuned->getLatencySamples()==delay,"note controls latency");return std::pair{peakFrequency(signal,fs),early};};
        const auto zero=partial(0,0,fs/10),half=partial(0,50,fs/10),slow=partial(100,100,fs/10),fast=partial(0,100,fs/10);
        std::cout<<"Note strength Hz "<<zero.first<<" / "<<half.first<<" / "<<fast.first<<"; early cents "<<slow.second<<" / "<<fast.second<<'\n';
        need(std::abs(zero.first-220.)<4.&&std::abs(half.first-std::sqrt(220.*246.94))<4.&&std::abs(fast.first-246.94)<5.,"note strength audio response");
        need(std::abs(slow.second)+20.f<std::abs(fast.second),"note retune speed response");
        const auto fineDown=partial(0,100,fs/10,-50),fineUp=partial(0,100,fs/10,50);
        need(std::abs(fineDown.first-246.94165*std::exp2(-50./1200.))<4.&&std::abs(fineUp.first-246.94165*std::exp2(50./1200.))<4.&&fineUp.first-fineDown.first>10.,"fractional correction audio");
        std::cout<<"Fine pitch Hz "<<fineDown.first<<" / "<<fineUp.first<<'\n';
        // Independently measure output zero-crossing pitch, rather than the
        // correction engine's own telemetry. The test singer has a 40 c/s
        // drift and 30-cent, 5 Hz modulation around A3.
        auto contourRender=[&](int drift,int variation,int block){
            auto engine=std::make_unique<Engine>();engine->setCustomScale({});
            engine->setManualCorrection(57,0,100,0,-13,{1000,5700,40,drift,variation});engine->prepare(fs,block);
            std::vector<float> signal(n);double phase=0.;
            for(int i=0;i<n;++i){const double time=double(i)/fs;
                phase+=tau*220.*std::exp2((40.*(time-1.)+30.*std::sin(tau*5.*time))/1200.)/fs;signal[i]=tone(phase);}
            for(int i=0;i<n;i+=block){float* a[]={signal.data()+i};engine->process(a,1,std::min(block,n-i),nullptr,1000.*i/fs);}
            need(engine->getLatencySamples()==delay,"contour latency");return signal;
        };
        auto contourMeasure=[&](const std::vector<float>& a,double hz=5.){
            double old=-1.,sx=0.,sy=0.,sxx=0.,sxy=0.,si=0.,co=0.;std::vector<std::pair<double,double>> points;
            for(int i=1;i<n;++i){need(std::isfinite(a[i])&&std::abs(a[i])<1.f,"contour output safety");
                if(a[i-1]<=0&&a[i]>0){const double now=(i-1-double(a[i-1])/(a[i]-a[i-1]))/fs;
                    if(old>=0&&now-old>.003&&now-old<.006&&now>.3&&now<1.8){const double t=(now+old)*.5,c=1200.*std::log2(1./(now-old)/220.);points.push_back({t,c});sx+=t;sy+=c;sxx+=t*t;sxy+=t*c;}old=now;}}
            const double samples=double(points.size());need(samples>250,"insufficient contour output pitch");
            const double slope=(sxy-sx*sy/samples)/(sxx-sx*sx/samples);
            for(auto [t,c]:points){const double r=c-sy/samples-slope*(t-sx/samples);si+=r*std::sin(tau*hz*t);co+=r*std::cos(tau*hz*t);}
            return std::pair{slope,2.*std::hypot(si,co)/samples};
        };
        for(int mode=0;mode<4;++mode){const int drift=(mode&1)?100:0,variation=(mode&2)?100:0;
            const auto audio=contourRender(drift,variation,127);const auto measured=contourMeasure(audio);
            need(std::abs(measured.first-(drift?40.:0.))<5.&&std::abs(measured.second-(variation?30.:0.))<6.,"independent contour audio response");
            if(mode==3){const auto other=contourRender(drift,variation,512);const auto m=contourMeasure(other);
                need(std::abs(m.first-measured.first)<.5&&std::abs(m.second-measured.second)<.5,"contour block-size pitch stability");}
            std::cout<<"Contour mode "<<mode<<" slope "<<measured.first<<" cents/s, modulation "<<measured.second<<" cents\n";
        }
        skellytune::classic::NoteContour curve;curve.curve={0,2000,{-100,-75,-50,-25,0,25,50,75,100}};
        auto drawRender=[&](int block){auto f=std::make_unique<Engine>();f->setCustomScale({});f->setManualCorrection(57,0,100,0,-13,curve);f->prepare(fs,block);
            std::vector<float> a(n);for(int i=0;i<n;++i)a[i]=tone(tau*220.*i/fs);
            for(int i=0;i<n;i+=block){float* ptr[]={a.data()+i};f->process(ptr,1,std::min(block,n-i),nullptr,1000.*i/fs);}
            need(f->getLatencySamples()==delay,"curve latency");return a;};
        const auto drawn=drawRender(127);const auto measuredCurve=contourMeasure(drawn),otherCurve=contourMeasure(drawRender(512));
        need(std::abs(measuredCurve.first-100.)<5.&&measuredCurve.second<6.,"drawn curve audible ramp");
        need(std::abs(measuredCurve.first-otherCurve.first)<.5,"drawn curve block stability");
        std::cout<<"Drawn target slope "<<measuredCurve.first<<" cents/s\n";
        // Dense curve has intermediate extrema absent from nine-point curves.
        curve.curve={0,2000,{}};curve.curve.points=33;
        for(int k=0;k<33;++k)curve.curve.cents[size_t(k)]=k%4==1?60:k%4==3?-60:0;
        const auto denseAudio=drawRender(127),denseOther=drawRender(512);
        const auto denseMeasure=contourMeasure(denseAudio,4.),denseMeasureOther=contourMeasure(denseOther,4.);
        need(std::abs(denseMeasure.second-48.63)<6.&&std::abs(denseMeasure.second-denseMeasureOther.second)<.5,"dense curve pitch response and block stability");
        std::cout<<"Dense target curve measured "<<denseMeasure.second<<" cents at 4 Hz\n";
        // An independent generated rate/depth must change measured output
        // pitch on a steady input, not merely draw an oscillating UI trace.
        for(int rateTenths:{40,70}){
            curve={};curve.vibrato={0,2000,rateTenths,50};
            const auto a=drawRender(127),b=drawRender(512);
            const auto measured=contourMeasure(a,rateTenths*.1),other=contourMeasure(b,rateTenths*.1);
            const auto wrong=contourMeasure(a,rateTenths==40?7.:4.);
            need(std::abs(measured.second-50.)<6.&&wrong.second<8.,"generated vibrato rate and depth");
            need(std::abs(measured.second-other.second)<.5,"generated vibrato block stability");
            std::cout<<"Generated vibrato "<<rateTenths*.1<<" Hz measured "<<measured.second<<" cents\n";
        }
        std::sort(times.begin(),times.end());
        std::cout<<fs<<" Hz native delay "<<delay<<" samples / "<<1000.*delay/fs<<" ms; Classic max parity error "<<maxError<<"; edited pitch "<<pitch<<" Hz; callback p99 "<<times[size_t((times.size()-1)*.99)]<<" ms\n";
        // Same pitch correction with the established wide formant stage active.
        auto centroid=[&](float shift,bool note=false){Engine f;f.setCustomScale(mask);f.setWideFormantSemitones(note?0.f:shift);if(note)f.setManualCorrection(57,0,100,0,int(shift));f.prepare(fs,127);std::vector<float> a(n);
            for(int i=0;i<n;++i){double v=0;for(int k=1;k<=12;++k){const double hz=220.*k;v+=(.065*std::exp(-.5*std::pow((hz-1100.)/350.,2))+.012/k)*std::sin(tau*hz*i/fs);}a[i]=float(v);}
            for(int i=0;i<n;i+=127){float* ptr[]={a.data()+i};f.process(ptr,1,std::min(127,n-i));}
            double mass=0,weighted=0;for(int k=1;k<=12;++k){double re=0,im=0;for(int i=fs;i<n;++i){need(std::isfinite(a[i])&&std::abs(a[i])<1.f,"formant unsafe");re+=a[i]*std::cos(tau*220*k*i/fs);im+=a[i]*std::sin(tau*220*k*i/fs);}const double m=std::hypot(re,im);mass+=m;weighted+=m*220*k;}
            need(f.getLatencySamples()==delay,"formant extra latency");return weighted/mass;};
        const double down=centroid(-12),base=centroid(0),up=centroid(12);
        std::cout<<"formant centroid "<<down<<" / "<<base<<" / "<<up<<'\n';need(down<base-20&&up>base+20,"formant direction");
        const double noteDown=centroid(-12,true),noteUp=centroid(12,true);
        need(noteDown<base-20&&noteUp>base+20,"note formant audio direction");
        std::cout<<"Note formant centroid "<<noteDown<<" / "<<noteUp<<'\n';
    }
}
