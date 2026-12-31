#pragma once
#include "contract.h"
#include <stdexcept>
namespace morph::instrument {
struct Phrase { int note=60; float velocity=.8f, gate=1; bool operator==(const Phrase&) const=default; };
inline Audio renderPhrase(const PairModel& pair, const Settings& settings, Phrase spec,const Cancel& stop) {
    VoiceEngine engine;constexpr int chunk=256;engine.prepare(rate,chunk);
    const int gate=std::clamp(int(std::lround(spec.gate*rate)),1,rate*90);
    int end=std::min(rate*maxSeconds,gate+int(std::ceil(settings.envelope.release*rate))+chunk);
    if(settings.playback==Playback::oneShot)
        for(auto& model:pair.inputs) if(model)end=std::max(end,std::min(rate*maxSeconds,model->sampleCount+chunk));
    Audio out;for(auto& c:out.ch)c.resize(size_t(end));int done=0;
    while(done<end){if(stop&&stop())throw std::runtime_error("Cancelled");
        int count=std::min(chunk,end-done);std::array<Event,2> events;size_t n=0;
        if(!done)events[n++]={0,EventType::noteOn,1,spec.note,spec.velocity};
        if(done<=gate&&gate<done+count)events[n++]={gate-done,EventType::noteOff,1,spec.note,0};
        engine.render(&pair,settings,std::span<const Event>(events.data(),n),{out.ch[0].data()+done,out.ch[1].data()+done,count});done+=count;
        if(!engine.hasPendingAudio())break;
    }
    for(auto& c:out.ch)c.resize(size_t(done));return out;
}
}
