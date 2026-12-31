#include "contract.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace morph::instrument {
namespace {
constexpr int grid = 64, movingGrid = 16; // note-relative grids; independent of host block boundaries
constexpr int channels = 16;
float bounded(float v, float low, float high, float fallback) noexcept {
    return std::clamp(std::isfinite(v) ? v : fallback, low, high);
}
float shape(float x, float curve) noexcept {
    return curve == 1.f ? x : std::pow(x, curve);
}
int ticks(float seconds, double sr) noexcept {
    return static_cast<int>(std::llround(bounded(seconds,0.f,120.f,0.f)*sr));
}
struct EnvSpec {
    int a,h,d,r;
    float s,ac,dc,rc;
    EnvSpec(const AHDSR& p, double sr) noexcept
        : a(ticks(p.attack,sr)), h(ticks(p.hold,sr)), d(ticks(p.decay,sr)), r(ticks(p.release,sr)),
          s(bounded(p.sustain,0,1,1)), ac(bounded(p.attackCurve,.1f,10,1)),
          dc(bounded(p.decayCurve,.1f,10,1)), rc(bounded(p.releaseCurve,.1f,10,1)) {}
};
struct Envelope {
    enum class Stage { attack,hold,decay,sustain,release,off };
    Stage stage = Stage::off;
    int pos=0, releaseSamples=0;
    float last=0,start=0,releaseShape=1;
    void startNote() noexcept { stage=Stage::attack; pos=0; last=0; }
    void off(const EnvSpec& spec) noexcept {
        if (stage==Stage::release || stage==Stage::off) return;
        start=last; releaseSamples=spec.r; releaseShape=spec.rc; pos=0;
        stage=releaseSamples>0 && start>0 ? Stage::release : Stage::off;
    }
    float next(const EnvSpec& spec) noexcept {
        switch(stage) {
        case Stage::attack:
            if (pos<spec.a) { last=shape(float(pos++)/float(spec.a),spec.ac); break; }
            stage=Stage::hold; pos=0; [[fallthrough]];
        case Stage::hold:
            if (pos<spec.h) { ++pos; last=1; break; }
            stage=Stage::decay; pos=0; [[fallthrough]];
        case Stage::decay:
            if (pos<spec.d) {
                last=1.f+(spec.s-1.f)*shape(float(pos++)/float(spec.d),spec.dc); break;
            }
            stage=Stage::sustain; [[fallthrough]];
        case Stage::sustain: last=spec.s; break;
        case Stage::release:
            if (pos<releaseSamples) {
                last=start*(1.f-shape(float(pos++)/float(releaseSamples),releaseShape)); break;
            }
            stage=Stage::off; [[fallthrough]];
        case Stage::off: last=0; break;
        }
        return last;
    }
};
float driver(const Settings& s, int key, float velocity, double age) noexcept {
    const auto& m=s.modulation;
    float t=0;
    switch(m.source) {
    case ModSource::manual: return bounded(s.morph,0,1,.5f);
    case ModSource::time: t=static_cast<float>(age)/bounded(m.seconds,.001f,120.f,1.f); break;
    case ModSource::velocity: t=velocity; break;
    case ModSource::note: {
        const int lo=std::clamp(m.lowNote,0,127), hi=std::clamp(m.highNote,0,127);
        t=hi==lo ? float(key>=lo) : float(key-lo)/float(hi-lo); break;
    }
    }
    const float u=shape(bounded(t,0,1,0),bounded(m.curve,.1f,10,1));
    return std::lerp(bounded(m.low,0,1,0),bounded(m.high,0,1,1),u);
}
struct Voice {
    HybridVoice synth;
    Envelope env;
    int key=0,channel=0;
    float vel=0,startMidi=60;
    std::uint64_t token=0,age=0,glideStart=0,keyOrdinal=0;
    int glideLength=0;
    bool active=false,down=false,unassignedHeadroom=false;
    float onsetGain=1;
    float lastL=0,lastR=0,tailL=0,tailR=0;
    int tail=0,fadeIn=0;
    float pitch(std::uint64_t sample) const noexcept {
        if(glideLength<=0 || sample<=glideStart) return glideLength>0 ? startMidi : float(key);
        return std::lerp(startMidi,float(key),std::min(1.f,float(sample-glideStart)/float(glideLength)));
    }
};
struct Held { std::uint64_t stamp=0, strikes=0, count=0; float velocity=0; };
} // namespace

struct VoiceEngine::Impl {
    std::array<Voice,maxVoices> voices;
    std::array<std::array<Held,128>,channels> keys{};
    std::array<float,channels> bends{};
    std::array<bool,channels> pedals{};
    std::array<float,grid> tmpL{},tmpR{};
    double sr=48000;
    int fade=96;
    std::uint64_t serial=0;
    float lastGain=1, gainTarget=1, lastDb=0;
    int gainRemaining=0;
    bool gainInit=false,mono=false,prepared=false,hadModel=false,newChord=false;

    void clear() noexcept {
        for(auto& v:voices) { v.active=v.down=false; v.lastL=v.lastR=0; v.tail=v.fadeIn=0; }
        keys={}; bends={}; pedals={}; serial=0; gainInit=false; gainRemaining=0;newChord=false;
    }
    void retire(Voice& v) noexcept {
        v.tailL=v.lastL; v.tailR=v.lastR;
        v.tail=(std::abs(v.tailL)+std::abs(v.tailR)>1.e-10f) ? fade : 0;
        v.active=v.down=false;
    }
    void kill(int ch) noexcept {
        for(auto& v:voices) if(v.channel==ch) {
            v.active=v.down=false; v.lastL=v.lastR=0; v.tail=v.fadeIn=0;
        }
        keys[static_cast<std::size_t>(ch)]={}; pedals[ch]=false;
    }
    static bool isReleased(const Voice& v) noexcept {
        return v.env.stage==Envelope::Stage::release || v.env.stage==Envelope::Stage::off;
    }
    void chooseMono(bool wanted) noexcept {
        if(mono==wanted) return;
        for(auto& v:voices) if(v.active) retire(v);
        keys={}; pedals={}; mono=wanted;
    }
    Voice& choose(const Settings& s) noexcept {
        if(s.mono) return voices.front();
        for(auto& v:voices) if(!v.active && v.tail==0) return v;
        for(auto& v:voices) if(!v.active) return v;
        auto score=[](const Voice& v) {
            // Prefer a fading voice, then a released sustain-pedal voice, then the oldest.
            return std::pair{isReleased(v) ? 0 : (v.down ? 2 : 1), v.token};
        };
        return *std::min_element(voices.begin(),voices.end(),
            [&score](const Voice& a,const Voice& b){return score(a)<score(b);});
    }
    void retarget(Voice& v,int ch,int key,float velocity,int glideLength,std::uint64_t stamp) noexcept {
        v.startMidi=v.pitch(v.age); v.glideStart=v.age; v.glideLength=glideLength;
        v.key=key; v.channel=ch; v.vel=velocity; v.down=true; v.token=stamp;
    }
    void noteOn(int ch,int key,float velocity,const Settings& s) noexcept {
        ++serial;
        auto& held=keys[ch][key];
        ++held.strikes; ++held.count;
        held.stamp=serial; held.velocity=velocity;
        // The Mono-only control retains its value across mode changes, but
        // Poly notes must attack immediately at their own MIDI pitches.
        const int glide=s.mono?ticks(s.glideSeconds,sr):0;
        Voice& v=choose(s); v.keyOrdinal=held.strikes;
        if(s.mono && v.active && v.down && !isReleased(v) && glide>0) {
            retarget(v,ch,key,velocity,glide,serial); return;
        }
        // A newly triggered mono note can glide from its sounding predecessor.
        float from=float(key);
        if(glide>0) {
            const Voice* recent=nullptr;
            for(const auto& other:voices) if(other.active && other.channel==ch && !isReleased(other)
                && (!recent || other.token>recent->token)) recent=&other;
            if(recent) from=recent->pitch(recent->age);
        }
        if(v.active) retire(v);
        v.active=v.down=true; v.unassignedHeadroom=true;newChord=true;v.key=key; v.channel=ch; v.vel=velocity; v.age=0; v.token=serial;
        v.startMidi=from; v.glideStart=0; v.glideLength=glide;
        v.fadeIn=v.tail>0 ? fade : 0; v.env.startNote();
        // Replay at a given note is reproducible irrespective of earlier auditions.
        v.synth.reset(0x9e3779b9u * static_cast<std::uint32_t>(1+ch*128+key));
    }
    bool previousHeld(Voice& v,const Settings& s) noexcept {
        const Held* best=nullptr; int bc=0,bk=0;
        for(int ch=0;ch<channels;++ch) for(int key=0;key<128;++key) {
            const auto& h=keys[ch][key];
            if(h.count>0 && (!best || h.stamp>best->stamp)) {best=&h;bc=ch;bk=key;}
        }
        if(!best) return false;
        retarget(v,bc,bk,best->velocity,ticks(s.glideSeconds,sr),best->stamp);
        return true;
    }
    void release(Voice& v,const EnvSpec& env) noexcept {
        v.down=false; v.env.off(env);
        if(v.env.stage==Envelope::Stage::off) retire(v);
    }
    void noteOff(int ch,int key,const Settings& s,const EnvSpec& env) noexcept {
        auto& held=keys[ch][key];
        if(held.count==0) return;
        --held.count;
        const auto releasedOrdinal=held.strikes-held.count;
        Voice* victim=nullptr;
        for(auto& v:voices) if(v.active && v.down && v.key==key && v.channel==ch &&
            (s.mono || v.keyOrdinal==releasedOrdinal) && (!victim || v.token<victim->token)) victim=&v;
        if(!victim) return;
        if(s.mono && held.count>0) return;
        if(s.mono && s.playback!=Playback::oneShot && previousHeld(*victim,s)) return;
        victim->down=false;
        if(s.playback!=Playback::oneShot && !pedals[ch]) release(*victim,env);
    }
    void event(const Event& e,const Settings& s,const EnvSpec& env) noexcept {
        if(e.channel<1 || e.channel>channels) return;
        int ch=e.channel-1;
        switch(e.type) {
        case EventType::noteOn:
            if(e.note>=0 && e.note<128) {
                float v=bounded(e.value,0,1,0);
                if(v>0) noteOn(ch,e.note,v,s); else noteOff(ch,e.note,s,env);
            } break;
        case EventType::noteOff:
            if(e.note>=0 && e.note<128) noteOff(ch,e.note,s,env);
            break;
        case EventType::bend: bends[ch]=bounded(e.value,-1,1,0); break;
        case EventType::sustain: {
            bool on=e.value>=.5f;
            if(!on && pedals[ch] && s.playback!=Playback::oneShot)
                for(auto& v:voices) if(v.active && !v.down && v.channel==ch) release(v,env);
            pedals[ch]=on; break;
        }
        case EventType::allNotesOff:
            keys[ch]={};
            for(auto& v:voices) if(v.active && v.channel==ch) {
                v.down=false; if(!pedals[ch] && s.playback!=Playback::oneShot) release(v,env);
            }
            break;
        case EventType::allSoundOff: kill(ch); break;
        }
    }
    void voiceSpan(Voice& v,const PairModel& pair,const Settings& s,const EnvSpec& env,
                   float* l,float* r,int n) noexcept {
        int i=0;
        while(i<n && (v.active || v.tail>0)) {
            const int quantum=(v.age<v.glideStart+std::uint64_t(v.glideLength) ||
                               s.modulation.source==ModSource::time) ? movingGrid : grid;
            const auto cell=v.age-(v.age%quantum);
            const int len=std::min(n-i,quantum-static_cast<int>(v.age%quantum));
            bool more=false;
            if(v.active) {
                auto mod=s;
                mod.morph=driver(s,v.key,v.vel,double(cell)/sr);
                // Keep the modulation range: HybridVoice plans the lifetime of a linked Time sweep.
                const auto pitchAt=v.age>=v.glideStart+std::uint64_t(v.glideLength) ? v.age : std::max(cell,v.glideStart);
                NoteControl nc{v.vel,v.pitch(pitchAt)+bends[v.channel]*bounded(s.bendSemitones,0,96,2),
                               static_cast<float>(double(v.age)/sr),v.key};
                more=v.synth.render(pair,mod,nc,{tmpL.data(),tmpR.data(),len});
            }
            for(int j=0;j<len;++j) {
                float a=0,b=0;
                if(v.active) {
                    float gain=v.onsetGain*std::lerp(1.f,v.vel,bounded(s.velocitySensitivity,0,1,1))*v.env.next(env);
                    if(v.fadeIn>0) {gain*=1.f-float(v.fadeIn--)/float(fade);}
                    a=tmpL[j]*gain; b=tmpR[j]*gain;
                    ++v.age;
                    if(v.env.stage==Envelope::Stage::off) v.active=v.down=false;
                }
                if(v.tail>0) {
                    float t=float(v.tail--)/float(fade);
                    a+=v.tailL*t; b+=v.tailR*t;
                }
                v.lastL=a;v.lastR=b;
                if(l) l[i+j]+=a;
                if(r) r[i+j]+=b;
            }
            // The synth owns natural-end taper and zeros; a tail here would depend on
            // whether the host block happened to end exactly at the source boundary.
            if(v.active && !more) {v.active=v.down=false;}
            i+=len;
        }
    }
    void span(const PairModel& pair,const Settings& s,const EnvSpec& env,StereoOut out,int offset,int len) noexcept {
        if(len<=0) return;
        // Resolve only before a positive span: same-timestamp note-ons stay one group
        // even if the bounded host MIDI staging flushed a zero-length dispatch first.
        if (newChord) {
            unsigned existing=0, fresh=0;
            for (const auto& voice:voices) if (voice.active) (voice.unassignedHeadroom ? fresh : existing)++;
            // Sum of assigned gains grows as sqrt(voices) for sequential notes.
            // Rationalized incremental budget prevents unequal gains within a chord.
            // Once emitted, a voice retains its gain. Older notes never pump at a release.
            const float gain = (s.polyHeadroom && !s.mono && fresh)
                ? 1.f/(std::sqrt(float(existing+fresh))+std::sqrt(float(existing))) : 1.f;
            for (auto& voice:voices) if (voice.active && voice.unassignedHeadroom) {
                voice.onsetGain=gain; voice.unassignedHeadroom=false;
            }
            newChord=false;
        }
        auto* l=out.left?out.left+offset:nullptr; auto* r=out.right?out.right+offset:nullptr;
        for(auto& v:voices) if(v.active || v.tail) voiceSpan(v,pair,s,env,l,r,len);
    }
    void outputGain(StereoOut out,float db) noexcept {
        db=bounded(db,-96,12,-6);
        if(!gainInit || db!=lastDb) {
            gainTarget=db<=-96 ? 0 : std::pow(10.f,db*.05f);
            lastDb=db;
            if(!gainInit) {lastGain=gainTarget; gainInit=true;}
            else gainRemaining=fade;
        }
        for(int i=0;i<out.count;++i) {
            if(gainRemaining>0) {lastGain+=(gainTarget-lastGain)/float(gainRemaining);--gainRemaining;}
            if(out.left) out.left[i]*=lastGain;
            if(out.right) out.right[i]*=lastGain;
        }
    }
};
VoiceEngine::VoiceEngine(): p(std::make_unique<Impl>()) {}
VoiceEngine::~VoiceEngine()=default;
void VoiceEngine::prepare(double rate,int) {
    p->sr=std::clamp(std::isfinite(rate)?rate:48000.,8000.,384000.);
    p->fade=std::max(1,int(std::lround(.002*p->sr)));
    for(auto& v:p->voices) v.synth.prepare(p->sr);
    p->prepared=true; p->clear();
}
void VoiceEngine::panic() noexcept {p->clear();}
int VoiceEngine::activeVoices() const noexcept {
    return static_cast<int>(std::count_if(p->voices.begin(),p->voices.end(),[](const auto& v){return v.active;}));
}
bool VoiceEngine::hasPendingAudio() const noexcept {
    return std::any_of(p->voices.begin(),p->voices.end(),[](const auto& v){return v.active || v.tail>0;});
}
void VoiceEngine::render(const PairModel* model,const Settings& s,std::span<const Event> events,StereoOut out) noexcept {
    if(out.count<0) return;
    if(out.left) std::fill_n(out.left,out.count,0.f);
    if(out.right) std::fill_n(out.right,out.count,0.f);
    if(!p->prepared || !model || (!model->inputs[0] && !model->inputs[1])) {
        if(p->hadModel) {p->clear(); p->hadModel=false;}
        return;
    }
    p->hadModel=true;
    p->chooseMono(s.mono);
    const EnvSpec env(s.envelope,p->sr); int cursor=0;
    for(const auto& event:events) {
        const auto next=std::clamp(event.offset,cursor,out.count);
        p->span(*model,s,env,out,cursor,next-cursor);
        p->event(event,s,env);cursor=next;
    }
    p->span(*model,s,env,out,cursor,out.count-cursor);
    p->outputGain(out,s.outputDb);
}
} // namespace morph::instrument
