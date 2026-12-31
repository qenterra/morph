// Exercise the complete native note path (not a voice double). No external samples.
#include "../src/instrument/phrase-render.h"
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <numbers>
#include <vector>
using namespace morph::instrument;
namespace {
thread_local bool watching = false;
std::atomic<int> allocations{0};
constexpr int modelRate = 48000;
using Signal = std::vector<float>;
}
void* operator new(std::size_t n) {
    if (watching) ++allocations;
    if (void* p=std::malloc(n?n:1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }
namespace {
ModelPtr source(double seconds,float hz,double event=-1) {
    auto m=std::make_shared<SourceModel>();
    m->sampleCount=int(std::lround(seconds*modelRate)); m->detectedRoot=60; m->rootConfidence=1;
    m->activityKnown=true; m->activeRanges={{0,m->sampleCount}}; m->onsets={0};
    m->frames.resize(1+(m->sampleCount+m->hop-1)/m->hop);
    for(size_t i=0;i<m->frames.size();++i) {
        auto& f=m->frames[i]; f.used=1; f.pitchClass=PitchClass::monophonic; f.voicing=f.pitchConfidence=1;
        f.f0Hz=hz; f.stereoCorrelation=1; f.rms=.282843f;
        const double tau=2*std::numbers::pi_v<double>;
        auto& p=f.partial[0]; p.hz=hz; p.track=1; p.left=p.right=.4f;
        p.phaseLeft=p.phaseRight=float(std::remainder(tau*.01*double(i)*hz,tau));
    }
    if(event>=0) {
        TransientAtom a; a.start=int(std::lround(event*m->sampleCount))-8; a.peakOffset=8;
        a.pcm.resize(24); a.pcm[8]={.7f,.7f}; m->onsets.push_back(a.start); m->transientAtoms.push_back(std::move(a));
    }
    return m;
}
Settings neutral() {
    Settings s; s.outputDb=0; s.velocitySensitivity=0; s.envelope={0,0,0,1,.1f,1,1,1};
    s.roots={Root{RootMode::manual,60},Root{RootMode::manual,60}}; return s;
}
Signal midi(const PairModel& pair,Settings s,int rate,int total,bool irregular,int note=60,int off=-1) {
    VoiceEngine engine; engine.prepare(rate,257); Signal out(total);
    std::array<float,257> other;
    for(int pos=0;pos<total;) {
        const int n=std::min(total-pos,irregular?1+((17*pos+31)%257):127);
        std::array<Event,2> events{}; size_t k=0;
        if(!pos)events[k++]={0,EventType::noteOn,1,note,1};
        if(off>=pos&&off<pos+n)events[k++]={off-pos,EventType::noteOff,1,note,0};
        watching=true; engine.render(&pair,s,{events.data(),k},{out.data()+pos,other.data(),n}); watching=false;
        pos+=n;
    }
    return out;
}
float peak(const Signal& s,int a,int b) {
    float x=0;for(int j=a;j<b;++j)x=std::max(x,std::abs(s[size_t(j)]));return x;
}
void near(const Signal& a,const Signal& b,float tol) {
    assert(a.size()==b.size()); float e=0;
    for(size_t i=0;i<a.size();++i)e=std::max(e,std::abs(a[i]-b[i]));
    if(!(e<=tol))std::fprintf(stderr,"audio max error %g (limit %g)\n",e,tol);
    assert(e<=tol);
}
void plannedGate() {
    auto a=source(.25,200), b=source(4,400); auto pair=makePair(a,b), reverse=makePair(b,a);
    for(int rate:{44100,48000}) {
        auto s=neutral(); s.modulation={ModSource::time,0,1,3,2,36,84};
        auto held=midi(pair,s,rate,rate*4+100,true);
        // Original failure: last audible at .251375s (~.2% Morph).
        assert(peak(held,rate*3,rate*3+1000)>.2f); assert(peak(held,rate*4,rate*4+100)==0);
        near(held,midi(pair,s,rate,int(held.size()),false),2e-6f);
        auto rev=s;rev.modulation.low=1;rev.modulation.high=0;
        near(held,midi(reverse,rev,rate,int(held.size()),true),5e-6f);
        auto high=midi(pair,s,rate,rate*3,false,72);
        assert(peak(high,rate*3-1000,rate*3)>.2f); // MIDI transposition is not playback rate.
        const int off=rate/8;
        auto released=midi(pair,s,rate,rate,true,60,off);
        assert(peak(released,off+rate/8,rate)==0); // Time never overrules note-off.
        auto pinned=s; pinned.detail[size_t(Dimension::timing)]={false,0};
        auto shortNote=midi(pair,pinned,rate,rate,true);
        assert(peak(shortNote,rate/4,rate)==0); // Explicit Timing A still chooses short A.
        auto stationary=s;stationary.modulation.high=0;
        auto noSweep=midi(pair,stationary,rate,rate,true); assert(peak(noSweep,rate/4,rate)==0);
    }
}
Signal atoms(const PairModel& pair,int rate,int total,bool irregular,bool swap,bool jump,bool onsetMorph,bool planned=false) {
    HybridVoice v;v.prepare(rate);v.reset(239);auto s=neutral();
    s.detail[size_t(Dimension::attack)]={false,swap?1.f:0.f};
    if(planned)s.modulation={ModSource::time,swap?1.f:0.f,swap?0.f:1.f,4,1.5f,36,84};
    Signal out(total);std::array<float,64> right;
    for(int pos=0;pos<total;) {
        const int quantum=16;
        const int cell=pos/quantum*quantum;
        const float u=jump?((cell<rate*.60||cell>=rate*1.17)?0.f:1.f):
            float(std::pow(std::min(cell/(1.5*rate),1.),4));
        s.morph=onsetMorph?.5f:(swap?1-u:u);
        if(onsetMorph)s.detail[size_t(Dimension::timing)]={false,swap?1-u:u};
        int n=std::min(total-pos,quantum-pos%quantum);
        if(irregular)n=std::min(n,1+(pos*3+13)%17);
        watching=true;v.render(pair,s,{1,60,float(double(pos)/rate),60,AuditionLayer::attack},
                              {out.data()+pos,right.data(),n});watching=false;
        pos+=n;
    }
    return out;
}
std::vector<int> hits(const Signal& s,int rate) {
    std::vector<int> group;int last=-rate;
    for(int i=0;i<int(s.size());++i)if(std::abs(s[i])>.005f){
        if(i-last>rate/50)group.push_back(i);last=i;}
    return group;
}
void noReplay() {
    auto a=source(1,200,.48); auto b=source(8,400);
    for(auto guide:{b,source(8,400,.9)}) {
        auto p=makePair(a,guide), rev=makePair(guide,a);
        for(int sr:{44100,48000})for(bool jump:{false,true})for(bool custom:{false,true}) {
            auto out=atoms(p,sr,sr*2,false,false,jump,custom);
            assert(hits(out,sr).size()==1 && peak(out,0,int(out.size()))>.2f);
            near(out,atoms(p,sr,sr*2,true,false,jump,custom),3e-6f);
            near(out,atoms(rev,sr,sr*2,true,true,jump,custom),3e-5f);
        }
    }
}
// Production analyzer fixture, not idealized atoms. A broad-band pulse is
// buried in one steady tone; the other is eight times longer and also has an
// extracted onset. Holding Time cannot lose the intended measurable attack.
void importedEvents() {
    auto signal=[](int n,double hz,bool attack) {
        morph::Audio x;for(auto& channel:x.ch)channel.resize(n);
        std::uint32_t rand=92154;
        for(int i=0;i<n;++i){
            float v=.08f*float(std::sin(2*std::numbers::pi_v<double>*i*hz/modelRate))*
                std::min({1.f,i/96.f,(n-1-i)/96.f});
            const int j=i-int(.48*modelRate);
            if(attack&&std::abs(j)<=48) {
                rand^=rand<<13;rand^=rand>>17;rand^=rand<<5;
                const double noise=double(rand)/2147483648.-1.;
                v+=float(noise*.84*std::exp(-double(j*j)/(2.*18.*18.)));
            }
            x.ch[0][i]=x.ch[1][i]=v;
        }
        return x;
    };
    auto a=analyze(signal(modelRate,200,true)),b=analyze(signal(modelRate*8,400,false));
    assert(a&&b&&a->transientAtoms.size()>=2&&b->transientAtoms.size()>=1);
    auto p=makePair(a,b), reverse=makePair(b,a);
    for(int sr:{44100,48000}) {
        auto s=neutral();s.modulation={ModSource::time,0,1,4,1.5f,36,84};
        s.detail[size_t(Dimension::attack)]={false,0};
        auto out=midi(p,s,sr,sr*2,false);
        auto groups=[&](const Signal& x){
            int last=-sr,count=0;
            for(int j=sr/20;j<int(x.size());++j)if(std::abs(x[j]-x[j-1])>.1f){
                if(j-last>sr/50)++count;last=j;
            }
            return count;
        };
        assert(groups(out)==1 && peak(out,sr/3,sr*3/4)>.3f);
        near(out,midi(p,s,sr,sr*2,true),2e-6f);
        s.modulation.low=1;s.modulation.high=0;s.detail[size_t(Dimension::attack)]={false,1};
        near(out,midi(reverse,s,sr,sr*2,true),5e-5f);
    }
}
void multiplePlannedEvents() {
    // Measured atom sequence contains both matched and unmatched landmarks.
    // The pinned short source's event lane must not be stretched to the
    // longer *retirement* duration when the long donor remains reachable.
    auto a=std::make_shared<SourceModel>(*source(1,200,.48));
    auto hit=[&](float at){
        TransientAtom t;t.start=int(std::lround(at*modelRate))-8;t.peakOffset=8;
        t.pcm.resize(24);t.pcm[8]={.7f,.7f};return t;
    };
    a->transientAtoms.insert(a->transientAtoms.begin(),hit(.24f));
    a->transientAtoms.insert(a->transientAtoms.begin(),hit(.05f));
    a->onsets={0,a->transientAtoms[0].start,a->transientAtoms[1].start,a->transientAtoms[2].start};
    auto b=source(8,400,.24);
    const auto p=makePair(a,b), rev=makePair(b,a);
    for(int sr:{44100,48000}) {
        auto out=atoms(p,sr,sr*2,false,false,false,false,true);
        const auto h=hits(out,sr);
        assert(h.size()==3 && h[0]>sr*.04 && h[0]<sr*.07 && h[2]>sr*.47 && h[2]<sr*.65);
        near(out,atoms(p,sr,sr*2,true,false,false,false,true),1e-6f);
        near(out,atoms(rev,sr,sr*2,true,true,false,false,true),3e-5f);
    }
}
ModelPtr ridgeSource(int count,float hz) {
    auto m=std::make_shared<SourceModel>();m->sampleCount=count;
    m->activityKnown=true;m->activeRanges={{0,count}};m->frames.resize(1+(count+479)/480);
    auto r=std::make_shared<ResidualRidges>();r->samples.resize((count+2)/3);r->scale=.5f;
    for(size_t i=0;i<r->samples.size();++i){
        auto v=std::int8_t(std::lround(127*std::cbrt(std::cos(2*std::numbers::pi_v<double>*i*hz/(modelRate/3)))));
        r->samples[i]={v,v};
    }
    m->ridges=r;for(auto&f:m->frames){f.rms=f.ridgeRms=.35355f;f.stereoCorrelation=1;}
    return m;
}
Signal loopRender(const PairModel& pair,int rate,bool irregular,float side) {
    const int total=rate/2; HybridVoice v;v.prepare(rate);v.reset(239); auto s=neutral();
    s.alignment=Alignment::loop;s.playback=Playback::gate;s.morph=.5f;
    for(auto& d:s.detail)d={false,side};
    s.detail[size_t(Dimension::timing)]={false,1.f};
    Signal out(total);std::array<float,257> right;
    for(int pos=0;pos<total;){
        int n=std::min(total-pos,irregular?1+(pos*7+17)%257:127);
        watching=true;v.render(pair,s,{1,60,float(double(pos)/rate),60,AuditionLayer::noise},
                 {out.data()+pos,right.data(),n});watching=false;pos+=n;
    }
    return out;
}
void nativeLoopSeam() {
    const int len=5057;
    // Explicit native Loop still retriggers its measured atom at each exact
    // period. The declick on a residual cannot mask/duplicate a separate hit.
    {
        auto shortHit=source(double(len)/modelRate,250,.4);
        auto p=makePair(shortHit,source(1,400)); auto s=neutral();s.alignment=Alignment::loop;
        s.detail[size_t(Dimension::attack)]={false,0};s.detail[size_t(Dimension::timing)]={false,1};
        HybridVoice v;v.prepare(modelRate);v.reset(239);
        Signal out(4*len);std::array<float,127> r{};
        for(int pos=0;pos<int(out.size());){
            int n=std::min(127,int(out.size())-pos);
            v.render(p,s,{1,60,float(double(pos)/modelRate),60,AuditionLayer::attack},
                     {out.data()+pos,r.data(),n});pos+=n;
        }
        auto h=hits(out,modelRate);assert(h.size()==4);
        for(int k=1;k<4;++k)assert(h[k]-h[k-1]==len);
    }
    auto a=ridgeSource(len,375), b=ridgeSource(modelRate,400);auto pair=makePair(a,b);
    for(int sr:{44100,48000}){
        auto out=loopRender(pair,sr,false,0);
        near(out,loopRender(pair,sr,true,0),2e-6f);
        // Unselected short source cannot move a long source's phase/clock.
        near(loopRender(pair,sr,true,1),loopRender(makePair({},b),sr,true,1),2e-6f);
        float natural=0;
        for(int i=200;i<sr/12;++i)natural=std::max(natural,std::abs(out[i]-out[i-1]));
        for(int k=1;k<=4;++k){
            const int seam=int(std::lround(double(k*len)*sr/modelRate));
            float step=0;
            for(int i=seam-100;i<seam+180;++i)step=std::max(step,std::abs(out[i]-out[i-1]));
            assert(step<=natural*2);
            // After at most 5ms, the repeated source is back on its natural
            // phase and grid (allow one output sample when rates differ).
            const int local=sr/180;
            assert(std::abs(out[seam+local]-out[local])<2*natural);
        }
    }
}
void residualRebindAtWrap() {
    // At an unaligned source modulo boundary a very quiet final model
    // frame must never normalize the loud, newly restarted residual.
    const int len=36503;
    auto shortSrc=std::make_shared<SourceModel>(*ridgeSource(len,375));
    auto ridges=std::make_shared<ResidualRidges>(*shortSrc->ridges);
    auto envelope=[&](double t){return float(std::lerp(1.,.00012,std::clamp((t-.45)/.15,0.,1.)));};
    for(size_t i=0;i<ridges->samples.size();++i)
        for(auto& q:ridges->samples[i])q=std::int8_t(std::lround(float(q)*std::cbrt(envelope(double(i)*3/modelRate))));
    for(size_t k=0;k<shortSrc->frames.size();++k)shortSrc->frames[k].rms=shortSrc->frames[k].ridgeRms=.35355f*envelope(k*.01);
    shortSrc->ridges=ridges;
    auto longSrc=ridgeSource(modelRate*8,400);
    auto p=makePair(longSrc,shortSrc),rev=makePair(shortSrc,longSrc);
    auto render=[&](const PairModel& pair,int rate,float m,bool irregular){
        HybridVoice v;v.prepare(rate);v.reset(239);auto s=neutral();s.alignment=Alignment::loop;
        s.morph=m;Signal out(rate*4);std::array<float,256> r;
        for(int pos=0;pos<int(out.size());){
            int n=std::min(int(out.size())-pos,irregular?1+(pos*13+17)%256:127);
            watching=true;v.render(pair,s,{1,60,float(double(pos)/rate),60,AuditionLayer::noise},
                 {out.data()+pos,r.data(),n});watching=false;pos+=n;
        }return out;
    };
    for(int rate:{44100,48000})for(float m:{.25f,.5f,.75f}){
        auto y=render(p,rate,m,false);
        // Both bounded residuals have .5 full-scale amplitude; interpolated
        // target noise energy is bounded by the actual source levels.
        assert(peak(y,0,int(y.size()))<1.1f);
        near(y,render(p,rate,m,true),3e-6f);
        near(y,render(rev,rate,1-m,true),3e-6f);
    }
    // A selected short source that wraps to measured silence still retains
    // its actual phase and period. The source-local de-click drains if no
    // residual can be rebound for the first part of the next cycle.
    auto silentHead=std::make_shared<SourceModel>(*ridgeSource(5120,375));
    auto sridge=std::make_shared<ResidualRidges>(*silentHead->ridges);
    for(int j=0;j<320;++j)sridge->samples[size_t(j)]={};
    for(int j=0;j<2;++j)silentHead->frames[size_t(j)].rms=silentHead->frames[size_t(j)].ridgeRms=0;
    silentHead->ridges=sridge;
    auto silencePair=makePair(silentHead,longSrc);
    auto out=loopRender(silencePair,modelRate,false,0);
    near(out,loopRender(silencePair,modelRate,true,0),2e-6f);
    for(int k=1;k<=4;++k){
        int seam=k*5120;
        assert(std::abs(out[seam]-out[seam-1])<.01f);
        assert(peak(out,seam+120,seam+400)<1e-6f);
    }
}
void warpedResidualSupport() {
    // Measured frame energy near a deep decay can be orders of magnitude
    // lower than the samples a shifted grain actually reads. Test both
    // envelope directions without synthetic output limiting.
    auto shaped=[](bool rises){
        auto m=std::make_shared<SourceModel>(*ridgeSource(36503,375));
        auto r=std::make_shared<ResidualRidges>(*m->ridges);
        auto level=[&](double t){
            const auto u=std::clamp((t-.45)/.15,0.,1.);
            return float(rises?std::lerp(.00012,1.,u):std::lerp(1.,.00012,u));
        };
        for(size_t j=0;j<r->samples.size();++j)
            for(auto& q:r->samples[j])q=std::int8_t(std::lround(float(q)*std::cbrt(level(double(j)*3/modelRate))));
        for(size_t j=0;j<m->frames.size();++j)m->frames[j].rms=m->frames[j].ridgeRms=.35355f*level(j*.01);
        m->ridges=r;return ModelPtr(m);
    };
    auto longSrc=ridgeSource(modelRate*2,400);
    auto render=[&](const PairModel& pair,int rate,float m,int note,Alignment alignment,bool irregular){
        HybridVoice v;v.prepare(rate);v.reset(239);auto s=neutral();s.alignment=alignment;
        s.morph=m;Signal out(rate*2);std::array<float,256> r;
        for(int pos=0;pos<int(out.size());){
            const int n=std::min(int(out.size())-pos,irregular?1+(pos*13+17)%256:127);
            watching=true;v.render(pair,s,{1,float(note),float(double(pos)/rate),60,AuditionLayer::noise},
                 {out.data()+pos,r.data(),n});watching=false;pos+=n;
        }return out;
    };
    // These are analytic .5-full-scale residuals, not an arbitrary clipping
    // criterion for real music. Correct carrier normalization cannot create
    // the previously observed 28–46 FS mathematical amplification.
    float maximum=0;
    for(bool rises:{false,true}){
        auto a=shaped(rises);auto p=makePair(longSrc,a),rev=makePair(a,longSrc);
        for(int rate:{44100,48000,96000})for(auto mode:{Alignment::stretch,Alignment::free,Alignment::loop})
            for(int note:{36,48,60,72,84})for(float m:{0.f,.25f,.5f,.75f,1.f}){
                const auto y=render(p,rate,m,note,mode,false);const float mx=peak(y,0,int(y.size()));
                maximum=std::max(maximum,mx);
                if(!(mx<1.1f&&std::isfinite(mx)))std::fprintf(stderr,"Warp bound: rises=%d SR%d mode%d note%d morph%g max%g\n",rises,rate,int(mode),note,m,mx);
                assert(mx<1.1f && std::isfinite(mx));
                if(!rises || m==.5f){
                    near(y,render(p,rate,m,note,mode,true),4e-6f);
                    near(y,render(rev,rate,1-m,note,mode,true),4e-6f);
                }
            }
    }
    std::printf("450 warped residual cases: maximum %g FS (rates, modes, both envelope directions, MIDI36..84)\n",maximum);
}
void realMonoGlide() {
    auto p=makePair(source(1,250),{});
    auto phrase=[&](bool mono,float glide,int sr,bool switched) {
        VoiceEngine engine;engine.prepare(sr,256);auto s=neutral();s.polyHeadroom=false;
        if(switched){s.mono=true;s.glideSeconds=glide;
            float l[256],r[256];Event on{0,EventType::noteOn,1,60,1};
            engine.render(&p,s,{&on,1},{l,r,256});
            s.mono=false;engine.render(&p,s,{},{l,r,256});
        }
        s.mono=mono;s.glideSeconds=glide;Signal out(sr/2);std::array<float,256> r;
        for(int i=0;i<int(out.size());){
            int n=std::min(256,int(out.size())-i);
            std::array<Event,3> ev{};size_t k=0;
            for(int j=0;j<3;++j)if(j*sr/10>=i&&j*sr/10<i+n)
                ev[k++]={j*sr/10-i,EventType::noteOn,1,60+7*j,1};
            engine.render(&p,s,{ev.data(),k},{out.data()+i,r.data(),n});i+=n;
        }return out;
    };
    for(int sr:{44100,48000}) {
        auto expected=phrase(false,0,sr,false);
        assert(expected==phrase(false,.3f,sr,false));
        assert(expected==phrase(false,.3f,sr,true));
        assert(phrase(true,0,sr,false)!=phrase(true,.3f,sr,false));
    }
}
void exportTail() {
    auto p=makePair(source(1,250),{});
    auto s=neutral(); s.envelope.release=0;
    {
        VoiceEngine engine;engine.prepare(modelRate,256);
        std::array<float,256> l{},r{};
        std::array<Event,2> edge{{{0,EventType::noteOn,1,60,1},{255,EventType::noteOff,1,60,0}}};
        engine.render(&p,s,edge,{l.data(),r.data(),256});
        assert(engine.activeVoices()==0 && engine.hasPendingAudio());
        engine.render(&p,s,{},{l.data(),r.data(),94});
        assert(engine.activeVoices()==0 && engine.hasPendingAudio());
        engine.render(&p,s,{},{l.data(),r.data(),1});
        assert(!engine.hasPendingAudio());
    }
    for(int gate:{1,64,127,254,255,256,257,511,512,513}){
        auto file=renderPhrase(p,s,{60,1,float(gate)/modelRate},{});
        auto host=midi(p,s,modelRate,gate+512,true,60,gate);
        assert(file.frames()<=int(host.size()));
        for(const auto& ch:file.ch){
            Signal padded=ch; padded.resize(host.size(),0);
            near(host,padded,1e-6f);
        }
    }
}
}
int main() {
    plannedGate();noReplay();importedEvents();multiplePlannedEvents();realMonoGlide();exportTail();nativeLoopSeam();residualRebindAtWrap();warpedResidualSupport();assert(allocations.load()==0);
    std::puts("Native moving-Timing, export tail, source-loop seam, symmetry, host partitions, and render allocation passed.");
}
