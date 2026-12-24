#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace morphui::hardware {
using juce::jlimit;
struct KeyTravel {
    float from=0.f,target=0.f;
    double start=0.,duration=0.;
    float depthAt(double now) const noexcept {
        if(duration<=0.||now>=start+duration)return target;
        const float t=jlimit(0.f,1.f,float((now-start)/duration));
        return from+(target-from)*(t*(2.f-t));
    }
    void aim(float next,double now,bool reduced) noexcept {
        if(reduced){from=target=next;start=now;duration=0.;return;}
        if(next==target)return;
        from=depthAt(now);target=next;start=now;
        const auto distance=std::abs(next-from);
        duration=distance>.001f?jlimit(26.,80.,double(distance)*80.):0.;
    }
    bool moving(double now) const noexcept {return duration>0.&&now<start+duration;}
};
}
