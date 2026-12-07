#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <algorithm>
// Live, bounded UI history. Samples are actual detector and target readbacks,
// NOT recorded audio, measured output F0, or editable note objects.
class PitchGraphView final : public juce::Component {
public:
    PitchGraphView(){setOpaque(true);setTitle("Live pitch analysis");}
    void setAccent(juce::Colour c){accent=c;repaint();}
    void clear(){count=write=0;clock=0;repaint();}
    void push(float hz,float target,float cents,float confidence,float ref,float level,float elapsed){
        clock+=std::clamp(double(elapsed),0.,.1);
        const auto midi=[ref](float f){return f>0&&ref>0&&std::isfinite(f)?69.f+12.f*std::log2(f/ref):-1.f;};
        const bool valid=level>.002f&&confidence>.35f&&hz>0;
        samples[write]={clock,valid?midi(hz):-1.f,valid?midi(target):-1.f,
            valid&&std::isfinite(cents)?cents:0.f};
        write=(write+1)%samples.size();count=std::min(count+1,samples.size());repaint();
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff070b09));
        auto b=getLocalBounds().toFloat().reduced(10);
        const float s=juce::jlimit(.7f,1.4f,getWidth()/676.f);
        auto header=b.removeFromTop(32*s);
        g.setColour(accent);g.setFont(juce::Font(juce::FontOptions(16*s).withStyle("Bold")));
        g.drawText("GRAPH",header.removeFromLeft(78*s),juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xffa7b6ac));g.setFont(juce::Font(juce::FontOptions(11*s)));
        g.drawFittedText("LIVE ANALYSIS  /  READ ONLY",header.toNearestInt(),juce::Justification::centredRight,1);
        auto footer=b.removeFromBottom(27*s);
        g.setColour(juce::Colour(0xffa7b6ac));g.drawFittedText("Detected pitch: silver   |   Target: green   |   Correction: estimated from engine",footer.toNearestInt(),juce::Justification::centredLeft,1);
        auto lanes=b.removeFromLeft(37*s);auto plot=b.reduced(1);
        if(plot.getWidth()<10||plot.getHeight()<10)return;
        float centre=60;
        for(size_t n=0;n<count;++n){const auto& p=samples[(write+samples.size()-1-n)%samples.size()];if(p.pitch>=0){centre=std::round(p.pitch);break;}}
        const int low=juce::jlimit(12,96,int(centre)-12);
        const float row=plot.getHeight()/24.f;
        const auto y=[&](float m){return plot.getBottom()-(m-low+.5f)*row;};
        const auto x=[&](double t){return plot.getRight()-float((clock-t)/12.)*plot.getWidth();};
        static constexpr const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        for(int m=low;m<low+24;++m){
            const bool black=m%12==1||m%12==3||m%12==6||m%12==8||m%12==10;
            auto line=juce::Rectangle<float>(plot.getX(),y(float(m))-.5f*row,plot.getWidth(),row);
            g.setColour(juce::Colour(black?0xff0a100d:0xff131b16));g.fillRect(line);
            g.setColour(juce::Colour(0xff27332a));g.drawHorizontalLine(juce::roundToInt(line.getBottom()),plot.getX(),plot.getRight());
            g.setFont(juce::Font(juce::FontOptions(juce::jlimit(8.f,11.f,row*.77f))));
            g.setColour(juce::Colour(0xffa7b6ac));g.drawText(juce::String(names[m%12])+juce::String(m/12-1),
                juce::Rectangle<float>(lanes.getX(),line.getY(),lanes.getWidth(),row),juce::Justification::centredRight);
        }
        juce::Graphics::ScopedSaveState clip(g);g.reduceClipRegion(plot.toNearestInt());
        for(int t=0;t<=12;++t){g.setColour(juce::Colour(0xff26362b));g.drawVerticalLine(juce::roundToInt(plot.getRight()-t*plot.getWidth()/12.f),plot.getY(),plot.getBottom());}
        juce::Path raw,goal,estimated;bool last=false,lastTarget=false;
        for(size_t n=0;n<count;++n){
            const auto& p=samples[(write+samples.size()-count+n)%samples.size()];
            if(clock-p.time>12.)continue;
            if(p.pitch<0){last=lastTarget=false;continue;}
            const float px=x(p.time),py=y(p.pitch),ey=y(p.pitch+p.cents*.01f);
            if(!last){raw.startNewSubPath(px,py);estimated.startNewSubPath(px,ey);}
            else{raw.lineTo(px,py);estimated.lineTo(px,ey);}
            if(p.target>=0){
                if(!lastTarget)goal.startNewSubPath(px,y(p.target));else goal.lineTo(px,y(p.target));
                lastTarget=true;
            }else lastTarget=false;
            last=true;
        }
        g.setColour(accent.withAlpha(.30f));g.strokePath(goal,juce::PathStrokeType(3*s));
        g.setColour(juce::Colour(0xffd9e2db));g.strokePath(raw,juce::PathStrokeType(1.3f*s));
        g.setColour(accent);g.strokePath(estimated,juce::PathStrokeType(1.1f*s));
        if(count==0){g.setColour(juce::Colour(0xffa7b6ac));g.drawText("Play a vocal to capture pitch",plot,juce::Justification::centred);}
    }
private:
    struct Sample{double time=0;float pitch=-1,target=-1,cents=0;};
    std::array<Sample,512> samples{};size_t write=0,count=0;double clock=0;
    juce::Colour accent{0xff39ff1a};
};
