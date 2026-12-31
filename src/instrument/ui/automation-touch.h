#pragma once
#include "../editor-host.h"
#include "../parameters.h"

namespace morph::instrument::ui {
// Every held gesture belongs to the control that opened it. In particular,
// one device releasing a knob cannot end an unrelated touch on another knob.
class AutomationTouches {
    struct Held { juce::Component* control; const char* parameter; };
    EditorHost& host;
    std::vector<Held> held;
public:
    explicit AutomationTouches(EditorHost& h):host(h){}
    void begin(juce::Component& c,const char* id){
        if(!c.isEnabled()||!c.isVisible())return;
        if(std::any_of(held.begin(),held.end(),[&](const Held& h){return h.control==&c&&h.parameter==std::string_view(id);}))return;
        held.push_back({&c,id});host.parameterTouch(id,true);
    }
    void end(juce::Component& c){
        for(size_t n=held.size();n-->0;)if(held[n].control==&c){
            const auto id=held[n].parameter;held.erase(held.begin()+static_cast<std::ptrdiff_t>(n));host.parameterTouch(id,false);
        }
    }
    void endAll(){while(!held.empty())end(*held.back().control);}
    void endInactive(){
        for(size_t n=held.size();n-->0;){
            auto& c=*held[n].control;
            if(!c.isEnabled()||!c.isVisible()){
                const auto id=held[n].parameter;held.erase(held.begin()+static_cast<std::ptrdiff_t>(n));host.parameterTouch(id,false);
            }
        }
    }
    // A two-axis point can change one or two parameters. Don't touch a DAW
    // automation lane until that specific axis moves.
    void beginChanged(juce::Component& c,const Settings& before,const Settings& after){
        const auto old=pack(before),next=pack(after);
        for(size_t i=0;i<old.size();++i){
            if(old[i]==next[i])continue;
            const auto& p=paramSpecs[i];const juce::NormalisableRange<float> range{p.lo,p.hi,p.step};
            if(range.snapToLegalValue(old[i])!=range.snapToLegalValue(next[i]))begin(c,p.id);
        }
    }
    void bind(juce::Slider& slider,const char* id){
        slider.onDragStart=[this,&slider,id]{begin(slider,id);};
        slider.onDragEnd=[this,&slider]{end(slider);};
    }
};
}
