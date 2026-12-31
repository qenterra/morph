// Scheduling/RT contract tests. Build the production VoiceEngine with a bounded analytic voice
// double (-DMORPH_TEST_SYNTH). No assumption is made about transfer quality in this suite.
#include "../src/instrument/contract.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <vector>

using namespace morph::instrument;
#ifdef MORPH_TEST_SYNTH
namespace {
thread_local bool checkAlloc=false;
thread_local int allocs=0;
}
void* operator new(std::size_t n) {
    if(checkAlloc) ++allocs;
    if(auto* p=std::malloc(n?n:1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {std::free(p);}
void operator delete(void* p,std::size_t) noexcept {std::free(p);}
namespace morph::instrument {
struct HybridVoice::Impl { double sr=48000; int samples=0; };
HybridVoice::HybridVoice():p(std::make_unique<Impl>()) {}
HybridVoice::~HybridVoice()=default;
void HybridVoice::prepare(double rate) {p->sr=rate;}
void HybridVoice::reset(std::uint32_t) noexcept {p->samples=0;}
bool HybridVoice::render(const PairModel& pair,const Settings& s,const NoteControl& note,StereoOut out) noexcept {
    const auto& src=pair.inputs[pair.inputs[0]?0:1];
    const int limit=static_cast<int>(src->sampleCount*p->sr/src->sampleRate);
    auto b=s.detail[0].linked ? s.morph : s.detail[0].value;
    for(int i=0;i<out.count;++i,++p->samples) {
        const bool active=p->samples<limit || s.playback==Playback::sustainLoop;
        // The L channel exposes pitch; R exposes the synthesized hybrid's own contour and driver.
        out.left[i]=active?note.midi/128.f:0;
        out.right[i]=active ? (0.25f+0.5f*b) : 0;
    }
    return p->samples<limit || s.playback==Playback::sustainLoop;
}
}
namespace {
constexpr int rate=8000;
PairModel pair() {
    auto x=std::make_shared<SourceModel>();x->sampleRate=rate;x->sampleCount=16000;
    return {{x,x},{}};
}
Settings neutral() {
    Settings s;s.polyHeadroom=false;s.outputDb=0;s.envelope={0,0,0,1,.004f,1,1,1};return s;
}
Event on(int t,int n=64,float v=1,int ch=1) {return {t,EventType::noteOn,ch,n,v};}
Event off(int t,int n=64,int ch=1) {return {t,EventType::noteOff,ch,n,0};}
Event cc(int t,EventType c,float x=1,int ch=1) {return {t,c,ch,0,x};}
bool near(float a,float b,float tol=.0001f) {return std::abs(a-b)<tol;}
struct Buffer {
    std::vector<float> l,r;
    explicit Buffer(int n):l(n),r(n){}
    void render(VoiceEngine& e,const PairModel& p,const Settings& s,std::span<const Event> ev) {
        e.render(&p,s,ev,{l.data(),r.data(),int(l.size())});
    }
};
void timingAndEnvelope() {
    {auto m=pair();auto s=neutral();VoiceEngine v;v.prepare(rate,64);Buffer b(64);std::array quiet{on(0,64,.25f)};
     s.velocitySensitivity=0;b.render(v,m,s,quiet);const float full=b.l[32];v.panic();s.velocitySensitivity=1;b.render(v,m,s,quiet);assert(full>0 && near(b.l[32],full*.25f));}
    auto p=pair();auto s=neutral();VoiceEngine e;e.prepare(rate,64); Buffer b(390);
    s.envelope={.010f,.005f,.010f,.25f,.010f,1,1,1};
    std::array events{on(13),off(53)};b.render(e,p,s,events);
    assert(b.l[12]==0 && b.l[13]==0 && near(b.l[33],.125f));
    assert(near(b.l[53],b.l[52]) && near(b.l[93],b.l[52]/2) && b.l[133]==0);
    e.panic();std::array hold{on(0),off(240)};b.render(e,p,s,hold);
    assert(near(b.l[80],.5f) && near(b.l[119],.5f) && near(b.l[160],.3125f));
    assert(near(b.l[200],.125f) && near(b.l[239],.125f) && e.activeVoices()==0);
    e.panic(); s.envelope.attackCurve=2;std::array nt{on(0)};b.render(e,p,s,nt);
    assert(near(b.l[40],.125f));
}
void pedalsBendsAndPanic() {
    auto p=pair();auto s=neutral();VoiceEngine e;e.prepare(rate,64);Buffer b(250);
    std::array ev{on(2,64,.8f,2),cc(7,EventType::sustain,1,2),off(20,64,2),
                  cc(40,EventType::bend,1,1),cc(51,EventType::bend,1,2),
                  cc(61,EventType::sustain,0,2),cc(85,EventType::allSoundOff,1,2)};
    b.render(e,p,s,ev);
    assert(b.l[1]==0 && near(b.l[2],.4f) && near(b.l[40],.4f));
    assert(near(b.l[51],.8f*66/128) && b.l[83]>0 && b.l[85]==0 && e.activeVoices()==0);
    e.panic();std::array repeated{on(0),on(1),off(8),cc(46,EventType::allNotesOff)};b.render(e,p,s,repeated);
    assert(near(b.l[7],1) && near(b.l[45],.5f) && b.l[80]==0);
    e.panic();std::array zero{on(0),on(10,64,0)};b.render(e,p,s,zero);
    assert(b.l[43]==0);
}
void modesAndModulation() {
    auto p=pair();VoiceEngine e;e.prepare(rate,64);auto s=neutral();Buffer b(180);
    std::array ev{on(0,64,.5f),off(18)};
    s.playback=Playback::oneShot;b.render(e,p,s,ev);assert(near(b.l[179],.25f));
    e.panic();s.playback=Playback::gate;s.modulation.source=ModSource::velocity;
    s.modulation.low=.1f;s.modulation.high=.9f;s.modulation.curve=2;
    std::array sustain{on(0,64,.5f)};b.render(e,p,s,sustain);
    assert(near(b.r[70],.5f*(.25f+.5f*.3f)));
    s.detail[0]={false,.9f};b.render(e,p,s,{});assert(near(b.r[70],.35f));
    s.detail[0].linked=true;s.modulation={ModSource::note,1,0,1,1,48,80};
    b.render(e,p,s,{});assert(near(b.r[70],.25f));
    e.panic(); s.modulation={ModSource::time,0,1,2,.016f,48,80};b.render(e,p,s,sustain);
    assert(near(b.r[0],.125f) && near(b.r[64],.1875f) && near(b.r[128],.375f));
    // Distinct identities: source Time alignment is not MIDI notes' playback policy.
    auto shortSrc=std::make_shared<SourceModel>();shortSrc->sampleRate=rate;shortSrc->sampleCount=40;
    p.inputs={shortSrc,shortSrc};e.panic();s.alignment=Alignment::loop;
    b.render(e,p,s,sustain);assert(b.l[99]==0);
    e.panic();s.playback=Playback::sustainLoop;b.render(e,p,s,sustain);assert(b.l[99]>0);
    std::array noteEnd{off(0)};b.render(e,p,s,noteEnd);assert(b.l[50]==0);
}
void glideMonoAndSteal() {
    {auto m=pair();auto s=neutral();s.envelope.release=0;VoiceEngine v;v.prepare(rate,64);Buffer b(64);std::array<Event,17> many;for(int k=0;k<17;++k)many[k]=on(k,60+k);b.render(v,m,s,many);std::array repeat{on(0,60)};b.render(v,m,s,repeat);std::array release{off(0,60)};b.render(v,m,s,release);assert(v.activeVoices()==16);b.render(v,m,s,release);assert(v.activeVoices()==15);}
    auto p=pair();VoiceEngine e;e.prepare(rate,67);auto s=neutral();
    s.mono=true;s.glideSeconds=.010f;
    std::array ev{on(0,48),on(23,72),off(124,72),off(235,48)};Buffer b(320);b.render(e,p,s,ev);
    assert(near(b.l[22],48/128.f) && near(b.l[23],48/128.f) && b.l[65]>b.l[23] && near(b.l[112],72/128.f));
    assert(b.l[172]<b.l[124] && near(b.l[220],48/128.f) && b.l[282]==0);
    e.panic();s.mono=false;s.glideSeconds=0;std::array<Event,17> many;
    for(int k=0;k<16;++k) many[k]=on(0,40+k,.05f);
    many[16]=on(22,110,1);b.render(e,p,s,many);
    assert(e.activeVoices()==16 && near(b.l[22],b.l[21]) && b.l[42]>b.l[22]);
    e.panic();b.render(e,p,s,{});assert(b.l[0]==0 && e.activeVoices()==0);
}
void monoGlideOwnership() {
    auto p=pair();auto s=neutral();s.polyHeadroom=false;
    // Mono remembers its Glide parameter when switched to Poly. A latent value
    // must not bend subsequent polyphonic notes, including recalled presets.
    s.mono=true;s.glideSeconds=.010f;
    VoiceEngine e;e.prepare(rate,64); Buffer mono(128);
    std::array legato{on(0,48),on(23,72)};
    mono.render(e,p,s,legato);
    assert(near(mono.l[23],48/128.f) && near(mono.l[120],72/128.f));
    s.mono=false;Buffer clear(64);clear.render(e,p,s,{});
    std::array chord{on(0,48),on(23,72),on(29,60)};
    Buffer poly(128),fresh(128),zero(128);
    poly.render(e,p,s,chord);
    VoiceEngine ref;ref.prepare(rate,64);
    fresh.render(ref,p,s,chord);
    ref.panic();auto disabled=s;disabled.glideSeconds=0;
    zero.render(ref,p,disabled,chord);
    assert(poly.l==zero.l && fresh.l==zero.l);
    assert(near(poly.l[23],120/128.f) && near(poly.l[29],180/128.f));
    // No serialized-value mutation; return to Mono restores the user's glide.
    s.mono=true;clear.render(e,p,s,{});
    mono.render(e,p,s,legato);assert(near(mono.l[23],48/128.f) && near(mono.l[120],72/128.f));
}
void fixedChordHeadroom() {
    auto m=pair();auto s=neutral();s.polyHeadroom=true;s.envelope.release=0;
    VoiceEngine e;e.prepare(rate,128);
    Buffer b(32);
    std::array<Event,16> chord;
    for(int k=0;k<16;++k) chord[k]=on(0,64,1.f,k+1);
    // Plugin-side MIDI staging may split simultaneous events into zero-size slices.
    e.render(&m,s,{chord.data(),5},{nullptr,nullptr,0});
    b.render(e,m,s,{chord.data()+5,11});
    assert(near(b.r[12],2.f)); // 16 equally sounding notes with 1/sqrt(16) gain
    for(int k=0;k<15;++k){const std::array ev{cc(0,EventType::allSoundOff,1,k+1)};
        b.render(e,m,s,ev);assert(near(b.r[12],.125f*(15-k)));} // no re-gain when chord thins
    e.panic();std::array solo{on(0,64,1.f,1)};b.render(e,m,s,solo);
    auto single=b.r;assert(near(single[12],.5f));
    std::array extra{on(0,64,1.f,2)};b.render(e,m,s,extra);
    assert(near(b.r[12],.5f*std::sqrt(2.f)));
    std::array stopSecond{cc(0,EventType::allSoundOff,1,2)};b.render(e,m,s,stopSecond);
    assert(b.r==single); // original held voice never moved
    e.panic();s.polyHeadroom=false;b.render(e,m,s,solo);assert(b.r==single);
    // Identical sample-timed result irrespective of buffer size and same-offset grouping.
    std::vector<Event> notes;for(int k=0;k<16;++k)notes.push_back(on(60,k+48));
    notes.push_back(off(409,48));notes.push_back(on(478,85));
    s.polyHeadroom=true;std::vector<float> reference;
    for(int block:{32,64,512}){e.panic();std::vector<float> output(1024);
        for(int pos=0;pos<1024;pos+=block){std::vector<Event> local;for(auto event:notes)if(event.offset>=pos && event.offset<pos+block){event.offset-=pos;local.push_back(event);}
            e.render(&m,s,local,{output.data()+pos,nullptr,block});}
        if(reference.empty())reference=output;else assert(reference==output);}
}
void partitionAndRT() {
    auto p=pair(); auto s=neutral();s.glideSeconds=.007f;s.modulation.source=ModSource::time;
    std::array all{on(13,57),on(49,83,.6f),cc(67,EventType::bend,.68f),
                   cc(72,EventType::sustain),off(88,83),off(139,57),cc(177,EventType::sustain,0)};
    VoiceEngine a,b;a.prepare(rate,256); b.prepare(rate,37);
    Buffer full(261),split(261);full.render(a,p,s,all);
    std::array<Event,16> blockEvents{};
    for(int pos=0;pos<261;) {
        const int n=std::min(int(3+(pos*13)%31),261-pos);int ec=0;
        for(auto event:all) if(event.offset>=pos && event.offset<pos+n) {
            event.offset-=pos;blockEvents[ec++]=event;
        }
        b.render(&p,s,{blockEvents.data(),std::size_t(ec)},{split.l.data()+pos,split.r.data()+pos,n});
        pos+=n;
    }
    assert(full.l==split.l && full.r==split.r);
    VoiceEngine stress;stress.prepare(48000,64);Buffer audio(64);
    std::array<Event,64> storm{};
    const auto start=std::chrono::steady_clock::now();
    for(int block=0;block<8192;++block) {
        for(int i=0;i<64;++i) storm[i]=on(i,(i+block)%128,float(1+i)/64,1+(i%16));
        checkAlloc=true;stress.render(&p,s,storm,{audio.l.data(),audio.r.data(),64});checkAlloc=false;
        assert(stress.activeVoices()<=16);
        assert(std::all_of(audio.l.begin(),audio.l.end(),[](float x){return std::isfinite(x);}));
    }
    auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::printf("524288 dense sample-offset events; voice-double wall %.1f ms; heap allocations %d\n",ms,allocs);
    assert(allocs==0);
}
}
int main() {
    timingAndEnvelope();pedalsBendsAndPanic();modesAndModulation();glideMonoAndSteal();monoGlideOwnership();fixedChordHeadroom();partitionAndRT();
    std::puts("Voice scheduling, AHDSR, modulation, legato, pedal, bend, allocation and partition tests passed.");
}
#endif
