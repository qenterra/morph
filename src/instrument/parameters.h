#pragma once
#include "contract.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace morph::instrument {
struct ParamSpec { const char* id; const char* name; float lo,hi,step; };
inline constexpr ParamSpec paramSpecs[]={
{"morph","Morph",0,1,.0001f},{"output","Output (dB)",-60,6,.01f},{"alignment","Alignment",0,2,1},
{"timbreLink","Link timbre",0,1,1},{"timbre","Timbre",0,1,.0001f},{"pitchLink","Link pitch",0,1,1},{"pitch","Pitch",0,1,.0001f},
{"attackLink","Link attack",0,1,1},{"attackMix","Attack source",0,1,.0001f},{"dynamicsLink","Link dynamics",0,1,1},{"dynamics","Dynamics",0,1,.0001f},
{"textureLink","Link texture",0,1,1},{"texture","Texture",0,1,.0001f},{"timingLink","Link timing",0,1,1},{"timing","Timing",0,1,.0001f},
{"stereoLink","Link stereo",0,1,1},{"stereo","Stereo",0,1,.0001f},
{"rootModeA","Root A mode",0,2,1},{"rootA","Root A MIDI",0,127,1},{"rootModeB","Root B mode",0,2,1},{"rootB","Root B MIDI",0,127,1},
{"modSource","Morph modulation",0,3,1},{"modLow","Mod low",0,1,.0001f},{"modHigh","Mod high",0,1,.0001f},{"modCurve","Mod curve",.1f,8,.01f},
{"modSeconds","Mod time (s)",.001f,120,.001f},{"modLowNote","Mod low note",0,127,1},{"modHighNote","Mod high note",0,127,1},
{"envAttack","Attack (s)",0,30,.0001f},{"envHold","Hold (s)",0,30,.0001f},{"envDecay","Decay (s)",0,30,.0001f},{"envSustain","Sustain",0,1,.0001f},
{"envRelease","Release (s)",0,30,.0001f},{"envAttackCurve","Attack curve",.1f,8,.01f},{"envDecayCurve","Decay curve",.1f,8,.01f},{"envReleaseCurve","Release curve",.1f,8,.01f},
{"mono","Mono",0,1,1},{"glide","Glide (s)",0,5,.0001f},{"bend","Bend range",0,48,.01f},{"rootRef","Fallback input note",0,127,1},
{"playback","Note playback",0,2,1},{"loopStart","Sustain start",0,1,.0001f},{"loopEnd","Sustain end",0,1,.0001f},{"velocitySensitivity","Velocity sensitivity",0,1,.0001f},{"polyHeadroom","Poly Headroom",0,1,1}
};
using Values=std::array<float,std::size(paramSpecs)>;
inline Values pack(const Settings& s) noexcept {
 Values v{};size_t i=0; auto add=[&](auto x){v[i++]=static_cast<float>(x);};add(s.morph);add(s.outputDb);add(s.alignment);
 for(auto d:s.detail){add(d.linked);add(d.value);}for(auto r:s.roots){add(r.mode);add(r.midi);}
 auto m=s.modulation;add(m.source);add(m.low);add(m.high);add(m.curve);add(m.seconds);add(m.lowNote);add(m.highNote);
 auto e=s.envelope;add(e.attack);add(e.hold);add(e.decay);add(e.sustain);add(e.release);add(e.attackCurve);add(e.decayCurve);add(e.releaseCurve);
 add(s.mono);add(s.glideSeconds);add(s.bendSemitones);add(s.rootReference);add(s.playback);add(s.loopStart);add(s.loopEnd);add(s.velocitySensitivity);add(s.polyHeadroom);jassert(i==v.size());return v;
}
inline Settings unpack(const Values& input) noexcept { Settings s; auto v=input;size_t i=0;
 const auto defaults=pack(Settings{});for(size_t n=0;n<v.size();++n)v[n]=std::clamp(std::isfinite(v[n])?v[n]:defaults[n],paramSpecs[n].lo,paramSpecs[n].hi);
 auto f=[&](){return v[i++];};auto n=[&](){return int(std::lround(f()));};s.morph=f();s.outputDb=f();s.alignment=Alignment(n());
 for(auto& d:s.detail){d.linked=n()!=0;d.value=f();}for(auto& r:s.roots){r.mode=RootMode(n());r.midi=n();}
 auto& m=s.modulation;m.source=ModSource(n());m.low=f();m.high=f();m.curve=f();m.seconds=f();m.lowNote=n();m.highNote=n();
 auto& e=s.envelope;e.attack=f();e.hold=f();e.decay=f();e.sustain=f();e.release=f();e.attackCurve=f();e.decayCurve=f();e.releaseCurve=f();
 s.mono=n()!=0;s.glideSeconds=f();s.bendSemitones=f();s.rootReference=n();s.playback=Playback(n());s.loopStart=f();s.loopEnd=f();s.velocitySensitivity=f();s.polyHeadroom=n()!=0;return s;
}
}
