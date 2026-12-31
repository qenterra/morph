#include "../src/instrument/contract.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <new>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace morph::instrument;
namespace {
constexpr int SR = 48000;
constexpr double tau = 2 * std::numbers::pi;
std::atomic<bool> audit{false};
std::atomic<unsigned> allocations{0}, deletions{0};
void req(bool b, const char* s) {
    if (!b)
        throw std::runtime_error(s);
}
using Clips = std::array<std::vector<float>, 2>;
ModelPtr sequence(int samples, std::initializer_list<float> hz, float amp = .5f, float right = 1,
                  float noise = 0, int band = 9) {
    auto m = std::make_shared<SourceModel>();
    m->sampleCount = samples;
    m->frames.resize(std::size_t((samples + 479) / 480 + 1));
    for (std::size_t i = 0; i < m->frames.size(); ++i) {
        auto& f = m->frames[i];
        for (float value : hz) {
            auto n = f.used++;
            auto& q = f.partial[n];
            q.hz = value;
            q.track = 73u + 91u * n;
            q.left = amp / (n + 1);
            q.right = q.left * std::abs(right);
            q.phaseLeft = float(std::remainder(tau * value * double(i) * .01, tau));
            q.phaseRight = q.phaseLeft + (right < 0 ? float(std::numbers::pi) : 0.f);
        }
        f.noiseLeft[band] = noise;
        f.noiseRight[band] = .5f * noise;
        f.noiseCorrelation[band] = -.75f;
        f.rms = .7071f * amp;
    }
    return m;
}
Clips run(const PairModel& pair, Settings s, int length = SR, int chunks = 137, int root = 60,
          AuditionLayer layer = AuditionLayer::all) {
    HybridVoice v;
    v.prepare(SR);
    v.reset(57);
    Clips out;
    for (auto& c : out)
        c.resize(length);
    for (int t = 0; t < length; t += chunks) {
        int n = std::min(length - t, chunks);
        v.render(pair, s, {1, float(root), float(double(t) / SR), root, layer},
                 {out[0].data() + t, out[1].data() + t, n});
    }
    for (auto& c : out)
        for (float x : c)
            req(std::isfinite(x), "non-finite sample");
    return out;
}
double spectral(const std::vector<float>& x, double hz, int t = 2400, int n = 33600) {
    double a = 0, b = 0, w = 0;
    for (int i = 0; i < n; ++i) {
        double window = .5 - .5 * std::cos(tau * i / n);
        a += x[t + i] * std::cos(tau * i * hz / SR) * window;
        b += x[t + i] * std::sin(tau * i * hz / SR) * window;
        w += window;
    }
    return 2 * std::hypot(a, b) / w;
}
double rms(const std::vector<float>& a, int start, int n) {
    double p = 0;
    for (int i = start; i < start + n; ++i)
        p += a[i] * a[i];
    return std::sqrt(p / n);
}
double diff(const Clips& a, const Clips& b) {
    double mx = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (size_t i = 0; i < a[ch].size(); ++i)
            mx = std::max(mx, std::abs(double(a[ch][i] - b[ch][i])));
    return mx;
}
Settings setting(float t) {
    Settings s;
    s.morph = t;
    s.roots[0] = {RootMode::manual, 60};
    s.roots[1] = s.roots[0];
    return s;
}
std::shared_ptr<SourceModel> pulse(int when, float gain) {
    auto m = std::make_shared<SourceModel>(*sequence(SR, {}, 0));
    TransientAtom a;
    a.start = when;
    a.peakOffset = 2;
    a.pcm.resize(20);
    a.pcm[2][0] = gain;
    a.pcm[3][1] = -gain * .65f;
    m->transientAtoms.push_back(a);
    return m;
}
void tonal() {
    auto a = sequence(SR, {240.f}), b = sequence(SR, {960.f}, .3f, -.5f);
    auto p = makePair(a, b), ar = makePair(a, {}), br = makePair({}, b);
    auto middle = run(p, setting(.5)), left = run(p, setting(0)), right = run(p, setting(1));
    auto sa = run(ar, setting(.73)), sb = run(br, setting(.12));
    req(diff(sa, left) < 1.e-5 && diff(sb, right) < 1.e-5, "endpoints must equal standalone model");
    req(spectral(middle[0], 480) > .25 && spectral(middle[0], 240) < .001 && spectral(middle[0], 960) < .001,
        "hybrid must move one partial between inputs, not stack two");
    req(spectral(left[0], 240) > .495 && spectral(right[0], 960) > .296, "endpoint amplitude");
    req(diff(middle, run(makePair(b, a), setting(.5))) < 1.e-4, "symmetric intermediate");
    req(diff(middle, run(p, setting(.5), SR, 17)) < 2.e-4, "irregular blocks");
    auto st = setting(.5);
    st.detail[unsigned(Dimension::pitch)] = {false, 1.f};
    req(spectral(run(p, st)[0], 960) > .24, "independent pitch control");
    auto silent = sequence(SR, {}, 0);
    auto fade = run(makePair(a, silent), setting(.5));
    req(spectral(fade[0], 240) > .23 && spectral(fade[0], 240) < .27, "tonal-to-silence energy fade");
    auto zero = run(makePair({}, {}), setting(.5), 1024);
    req(rms(zero[0], 0, 1024) == 0, "empty pair silence");
    auto am = std::make_shared<SourceModel>(*a);
    am->detectedRoot = 57;
    am->rootConfidence = .99;
    st = setting(0);
    st.roots[0] = {RootMode::automatic, 60};
    req(spectral(run(makePair(am, {}), st, SR, 64, 69)[0], 480) > .49, "manual/automatic pitch mapping");
}
void detailsAndEdges() {
    auto a = std::make_shared<SourceModel>(*sequence(SR, {300, 600}, .6f));
    auto b = std::make_shared<SourceModel>(*sequence(SR, {300, 600}, .3f, -.5f));
    for (auto& f : b->frames)
        for (int j = 0; j < 2; ++j) {
            auto& p = f.partial[j];
            const float scale = j ? 1.8f : .1f;
            p.left *= scale;
            p.right *= scale;
        }
    auto pair = makePair(a, b);
    auto prop = [&](Dimension d, float z) {
        auto s = setting(.5);
        s.detail[unsigned(d)] = {false, z};
        return run(pair, s);
    };
    auto bright = prop(Dimension::timbre, 1), dark = prop(Dimension::timbre, 0);
    req(spectral(bright[0], 600) / spectral(bright[0], 300) > 5 &&
            spectral(dark[0], 600) / spectral(dark[0], 300) < .55,
        "shape independent of pitch/loudness");
    auto loud = prop(Dimension::dynamics, 0), quiet = prop(Dimension::dynamics, 1);
    req(rms(loud[0], 2400, 30000) > 1.7 * rms(quiet[0], 2400, 30000), "independent dynamics");
    auto stA = prop(Dimension::stereo, 0), stB = prop(Dimension::stereo, 1);
    req(stA[0][2031] * stA[1][2031] >= 0 && stB[0][2031] * stB[1][2031] <= 0,
        "independent interchannel phase");
    auto n = sequence(SR, {}, 0, 1, .25f, 11), h = sequence(SR, {300}, .5f);
    auto s = setting(.5);
    s.detail[unsigned(Dimension::texture)] = {false, 0};
    auto clear = run(makePair(h, n), s);
    s.detail[unsigned(Dimension::texture)] = {false, 1};
    auto diffuse = run(makePair(h, n), s);
    req(spectral(clear[0], 300) > .3 && spectral(diffuse[0], 300) < .007,
        "texture selects harmonicity separately");
    auto longShort = makePair(sequence(SR, {300}), sequence(SR / 4, {300}));
    s = setting(.5);
    s.detail[unsigned(Dimension::timing)] = {false, 0};
    auto longClip = run(longShort, s);
    s.detail[unsigned(Dimension::timing)] = {false, 1};
    auto shortClip = run(longShort, s);
    req(rms(longClip[0], SR / 2, 1200) > .2 && rms(shortClip[0], SR / 2, 1200) == 0, "independent timing");
    auto tiny = std::make_shared<SourceModel>(*pulse(0, .8));
    tiny->sampleCount = 1;
    tiny->transientAtoms[0] = {0, 0, {{.8f, -.3f}}};
    auto micros = run(makePair(tiny, {}), setting(.5), 64);
    req(micros[0][0] == .8f && micros[1][0] == -.3f && rms(micros[0], 1, 63) == 0,
        "single-sample atom survives end taper");
    auto noTone = makePair(a, {});
    HybridVoice low;
    low.prepare(8000);
    low.reset(1);
    float l[19], r[19];
    for (int i = 0; i < 64; i++) {
        low.render(noTone, setting(0), {1, 127, float(i * 19. / 8000), 127}, {l, r, 19});
        for (float x : l)
            req(std::isfinite(x), "low host rate / high MIDI fold");
    }
}
void chordAndTime() {
    auto a = sequence(SR, {200, 300, 400}), b = sequence(SR, {450, 675, 900});
    auto p = makePair(a, b);
    auto m = run(p, setting(.5));
    for (float hz : {300.f, 450.f, 600.f})
        req(spectral(m[0], hz) > .14, "distinct polyphonic trajectories");
    // All tracks cross frequency sorting between frames; their local IDs, not rank,
    // must keep the original trajectory identity.
    auto curved = std::make_shared<SourceModel>(*a);
    for (size_t t = 0; t < curved->frames.size(); ++t) {
        auto& f = curved->frames[t];
        f.partial[0].hz = 200 + 2 * t;
        f.partial[1].hz = 400 - 2 * t;
        std::sort(f.partial.begin(), f.partial.begin() + f.used, [](auto x, auto y) { return x.hz < y.hz; });
    }
    auto curvedSig = run(makePair(curved, {}), setting(0));
    req(rms(curvedSig[0], 12000, 24000) > .20, "crossing tracks remain audible");
    auto shortB = sequence(SR / 4, {960.f});
    p = makePair(sequence(SR, {240}), shortB);
    auto s = setting(.5);
    const int late = SR / 2;
    s.alignment = Alignment::free;
    auto free = run(p, s);
    s.alignment = Alignment::loop;
    auto loop = run(p, s);
    req(spectral(free[0], 240, late, 2400) > .19 && spectral(loop[0], 480, late, 2400) > .35,
        "free ends vs loop repeats");
    s.playback = Playback::sustainLoop;
    s.loopStart = .2f;
    s.loopEnd = .6f;
    auto held = run(p, s, 2 * SR);
    req(rms(held[0], SR + 2048, 8192) > .15, "held region stays active");
    for (int i = 1; i < 2 * SR; ++i)
        req(std::abs(held[0][i] - held[0][i - 1]) < .1, "sustain oscillator phase continuity");
}
// Isolate the measured phase-bearing residual from the stochastic and tonal
// layers: output image, true reconstruction bandwidth and upper-key behavior
// should be independently observable through the actual voice renderer.
void persistentRoleLanes() {
    // A rotating set of almost inaudible low peaks may not make a bank of
    // unchanged, loud upper partials disappear every other frame.
    auto fixed=std::make_shared<SourceModel>();fixed->sampleCount=SR;fixed->activityKnown=true;
    fixed->activeRanges={{0,SR}};fixed->frames.resize(101);
    for(size_t j=0;j<fixed->frames.size();++j){auto& f=fixed->frames[j];f.used=25;
        for(int k=0;k<25;++k){const float hz=500+39*k;auto& p=f.partial[k];
            p.track=k+1;p.hz=hz;p.left=p.right=.05f/(1+.08f*k);
            p.phaseLeft=p.phaseRight=float(std::remainder(tau*.01*j*hz,tau));}}
    auto perturbed=std::make_shared<SourceModel>(*fixed);
    for(size_t j=4;j<perturbed->frames.size();j+=2){auto& f=perturbed->frames[j];
        const int extras=5+j%9;
        std::move_backward(f.partial.begin(),f.partial.begin()+f.used,f.partial.begin()+f.used+extras);
        f.used+=extras;
        for(int k=0;k<extras;++k){auto& p=f.partial[k];p={};p.track=200+int(j)*16+k;
            p.hz=30+20*k;p.left=p.right=1e-5f;}}
    const auto ref=run(makePair(fixed,{}),setting(0));
    const auto changed=run(makePair(perturbed,{}),setting(0));
    double err=0,power=0;for(int j=2400;j<SR-960;++j){const double x=ref[0][j];
        const double d=x-changed[0][j];err+=d*d;power+=x*x;}
    req(err/power<.0001,"faint births cannot remap continuing harmonics across oscillator lanes");
}
// A single-note pluck with a high octave root and a lower detuned chord have
// no common F0 ladder. The manual import roots align their chord scaffold. A
// foreign high harmonic must never drag the main note several octaves away.
void manualRootsAndPolyphony() {
    constexpr double dsharp=311.126983722;
    auto single=sequence(SR,{523.251131f,1046.50226f},.40f);
    auto chord=sequence(SR,{155.563492f,184.997211f,233.081881f,622.253967f,4666.90476f},.25f);
    auto a=std::make_shared<SourceModel>(*single),b=std::make_shared<SourceModel>(*chord);
    a->activityKnown=b->activityKnown=true;a->activeRanges={{0,SR}};b->activeRanges={{0,SR}};
    a->detectedRoot=72;a->rootConfidence=1;
    b->detectedRoot=-1;b->rootConfidence=0;
    for(auto& f:a->frames){f.pitchClass=PitchClass::monophonic;f.f0Hz=523.251131f;f.pitchConfidence=1;}
    for(auto& f:b->frames)f.pitchClass=PitchClass::ambiguous;
    auto pair=makePair(a,b);
    auto s=setting(.5f);s.roots[0]={RootMode::manual,72};s.roots[1]={RootMode::manual,51};
    auto blend=run(pair,s,SR,127,63);
    const auto root=spectral(blend[0],dsharp),minor=spectral(blend[0],369.994422),fifth=spectral(blend[0],466.163762);
    req(root>.07 && minor>.01 && fifth>.01,"manual roots align the one-note and polyphonic families at actual harmonic pitches");
    req(spectral(blend[0],std::sqrt(dsharp*9333.80952))<.015,"no unrelated fundamental-to-overtone synthetic glide");
    auto reversed=s;std::swap(reversed.roots[0],reversed.roots[1]);
    req(diff(blend,run(makePair(b,a),reversed,SR,127,63))<2e-5,"pitch-family exchange symmetry");
    req(diff(blend,run(pair,s,SR,31,63))<2e-5,"pitch-family callback partition");
    for(int m=0;m<2;++m){s.morph=float(m);
        const auto dry=m?makePair({},b):makePair(a,{});
        req(diff(run(pair,s,SR,127,63),run(dry,s,SR,127,63))<1e-5,
            "polyphonic bridge preserves either pure source endpoint");}

    auto left=std::make_shared<SourceModel>(*sequence(SR,{311.126983f},.4f,0));
    auto right=std::make_shared<SourceModel>(*sequence(SR,{622.253967f},.4f,0));
    for(auto& p:{left,right}){p->activityKnown=true;p->activeRanges={{0,SR}};}
    for(auto& frame:right->frames){frame.partial[0].right=frame.partial[0].left;frame.partial[0].left=0;}
    s=setting(.5f);
    s.detail[unsigned(Dimension::pitch)]={false,0};
    s.detail[unsigned(Dimension::timbre)]={false,0};
    s.detail[unsigned(Dimension::stereo)]={false,1};
    const auto pan=run(makePair(left,right),s);
    req(rms(pan[0],2400,29000)<.001f&&rms(pan[1],2400,29000)>.20f,
        "independent stereo selection can move unfamiliar pitch families completely across image");
}
void separatedArticulationClock() {
    // One plucked decay and a substantially longer sustained chord. Stretch
    // must keep its historical result duration and pitch structure, but the
    // one-shot's independently selected amplitude should not be multiplied
    // by the donor's full duration (or re-trigger at a sustain-loop seam).
    auto a=std::make_shared<SourceModel>(*sequence(SR/2,{310},.43));
    auto b=std::make_shared<SourceModel>(*sequence(3*SR,{310,620},.25));
    a->activityKnown=b->activityKnown=true;
    a->activeRanges={{0,SR/2}};b->activeRanges={{0,3*SR}};
    a->onsets={0};b->onsets={0};
    for(size_t j=0;j<a->frames.size();++j){
        auto& f=a->frames[j];const float gain=std::exp(-float(j)*.01f/.08f);
        f.partial[0].left*=gain;f.partial[0].right*=gain;f.rms*=gain;
    }
    a->transientAtoms=pulse(480,.5)->transientAtoms;
    auto pair=makePair(a,b),reverse=makePair(b,a);
    Settings s=setting(.5f);s.detail[unsigned(Dimension::dynamics)]={false,0};
    s.detail[unsigned(Dimension::attack)]={false,0};
    const auto held=run(pair,s,2*SR,127);
    const auto early=rms(held[0],.065*SR,.05*SR),late=rms(held[0],.8*SR,.05*SR);
    req(early>.05&&late<early*.08,"independent short decay is not linearly stretched into sustained donor");
    auto r=s;r.detail[unsigned(Dimension::dynamics)].value=1;r.detail[unsigned(Dimension::attack)].value=1;
    req(diff(held,run(reverse,r,2*SR,127))<1e-5,"measured one-shot articulation is not biased to input A");
    req(diff(held,run(pair,s,2*SR,31))<1e-5,"articulation clock invariant to callback partition");
    const auto attack=run(pair,s,SR,97,60,AuditionLayer::attack);
    auto peak=std::max_element(attack[0].begin(),attack[0].end())-attack[0].begin();
    req(std::abs(peak-1687)<=1&&attack[0][peak]>.45&&rms(attack[0],peak+5,200)<.001,
        "transient atom retains native width while preserving linked peak timing");
    s.playback=Playback::sustainLoop;
    const auto looping=run(pair,s,3*SR,127);
    req(rms(looping[0],2.1*SR,.1*SR)<.002,"sustaining the spectral loop does not retrigger one-shot decay");
    // Explicitly selecting a region that contains the attack still loops a
    // conventional source. For the lengthened native-decay share, however,
    // a truncating note envelope must not leave raw orphan clicks behind.
    s.loopStart=0;s.loopEnd=.25f;
    const auto intro=run(pair,s,3*SR,127,60,AuditionLayer::attack);
    auto maxabs=[](const auto& ch,int begin,int end){float peak=0;for(int j=begin;j<end;++j)peak=std::max(peak,std::abs(ch[j]));return peak;};
    req(maxabs(intro[0],0,SR/4)>.4&&maxabs(intro[0],SR*3/2,SR*3)<.001,
        "an onset-containing loop decays its transformed one-shot attack instead of emitting orphan clicks");
    req(diff(intro,run(pair,s,3*SR,31,60,AuditionLayer::attack))<1e-5,
        "wrapped attack gain uses absolute event age rather than callback start");
    auto dryLoop=setting(0);dryLoop.playback=Playback::sustainLoop;dryLoop.loopStart=0;dryLoop.loopEnd=.25f;
    const auto pureLoop=run(pair,dryLoop,SR,127,60,AuditionLayer::attack);
    req(maxabs(pureLoop[0],SR/2,SR)>.4&&diff(pureLoop,run(makePair(a,{}),dryLoop,SR,31,60,AuditionLayer::attack))<1e-5,
        "explicit pure-source attack loop retains intentional repetition");
    // A one-onset sound with a second broad, audible swell is NOT a simple
    // decay, even if it is short. Both short compound gestures and longer
    // whole-phrase dynamics keep the ordinary stretched envelope timing.
    for(const double length:{1.6,4.0}){
        auto shaped=std::make_shared<SourceModel>(*sequence(int(length*SR),{310},.43));
        auto longPad=std::make_shared<SourceModel>(*sequence(int(length*3*SR),{310},.25));
        shaped->activityKnown=longPad->activityKnown=true;shaped->onsets={0};longPad->onsets={0};
        shaped->activeRanges={{0,shaped->sampleCount}};longPad->activeRanges={{0,longPad->sampleCount}};
        for(size_t j=0;j<shaped->frames.size();++j){
            auto& f=shaped->frames[j];const double t=j*.01;
            const float envelope=float(.02+.4*std::exp(-t/.15)+.25*std::exp(-std::pow((t-.4*length)/(.12*length),2)));
            f.partial[0].left=f.partial[0].right=envelope;f.rms=.7071f*envelope;
        }
        auto contour=setting(.5f);contour.detail[unsigned(Dimension::dynamics)]={false,0};
        auto y=run(makePair(shaped,longPad),contour,int(2*length*SR));
        const int center=int(.8*length*SR),window=int(.04*length*SR);
        req(rms(y[0],center-window,2*window)>.14&&rms(y[0],center-window,2*window)>
                 1.5*rms(y[0],int(.55*length*SR),2*window),
            "secondary musical swell keeps its normal stretched position, not short-event decay mapping");
    }

    for(int k=0;k<2;++k){
        auto dry=setting(float(k));const auto solo=k?makePair({},b):makePair(a,{});
        req(diff(run(pair,dry,3*SR),run(solo,dry,3*SR))<1e-5,"measured single decay preserves both full linked endpoints");
    }
}
void independentHarmonicExcitation() {
    // Measured mono carriers at different pitches; source A only contains
    // its fundamental. A donor harmonic missing from A must be synthesized
    // on A's selected pitch ladder, not appear at the donor's native pitch.
    auto a=std::make_shared<SourceModel>(*sequence(SR,{200},.48f));
    auto b=std::make_shared<SourceModel>(*sequence(SR,{337,674,1011,1348,1685,2022},.48f));
    const std::array<float,6> amplitude{.10f,.31f,.23f,.16f,.12f,.09f};
    for(int side=0;side<2;++side){
        auto& m=side?b:a;m->detectedRoot=60;m->rootConfidence=1;m->activityKnown=true;
        m->activeRanges={{0,SR}};
        for(auto& f:m->frames){
            f.pitchClass=PitchClass::monophonic;f.pitchConfidence=1;f.f0Hz=side?337.f:200.f;
            for(int j=0;j<f.used;++j)if(side)f.partial[j].left=f.partial[j].right=amplitude[j];
        }
    }
    const auto pair=makePair(a,b);
    auto s=setting(.5f);s.detail[unsigned(Dimension::pitch)]={false,0};
    s.detail[unsigned(Dimension::timbre)]={false,1};
    auto bright=run(pair,s,SR,127);
    req(spectral(bright[0],400)>.26&&spectral(bright[0],600)>.18&&spectral(bright[0],800)>.11,
        "missing donor harmonics are excited at explicitly selected carrier");
    req(spectral(bright[0],337)<.006&&spectral(bright[0],674)<.006&&spectral(bright[0],1011)<.006,
        "independent pitch control never imports the other monophonic note");
    auto dark=s;dark.detail[unsigned(Dimension::timbre)].value=0;
    req(spectral(run(pair,dark)[0],400)<.006,
        "timbre controls newly excited harmonics independently of pitch");
    req(std::abs(rms(bright[0],2400,30000)-rms(run(pair,dark)[0],2400,30000))<.012,
        "harmonic energy redistribution retains shared dynamics");
    auto reverse=s;reverse.detail[unsigned(Dimension::pitch)].value=1;
    reverse.detail[unsigned(Dimension::timbre)].value=0;
    req(diff(bright,run(makePair(b,a),reverse,SR,127))<1e-5&&
        diff(bright,run(pair,s,SR,31))<1e-5,"harmonic excitation preserves source exchange and callback partition");
    for(int m=0;m<2;++m){auto dry=setting(float(m));const auto solo=m?makePair({},b):makePair(a,{});
        req(diff(run(pair,dry),run(solo,dry))<1e-5,"pure linked source remains a native model");}

    auto poly=std::make_shared<SourceModel>(*sequence(SR,{337,421,503,674,842,1006},.40f));
    poly->activityKnown=true;poly->activeRanges={{0,SR}};
    const auto mapped=run(makePair(a,poly),s);
    req(spectral(mapped[0],400)>.055&&spectral(mapped[0],337)<.025&&spectral(mapped[0],421)<.025,
        "trusted carrier can receive polyphonic donor spectral mass without importing its note ladder");
    auto left=std::make_shared<SourceModel>(*a),right=std::make_shared<SourceModel>(*b);
    for(auto& f:left->frames)for(int j=0;j<f.used;++j)f.partial[j].right=0;
    for(auto& f:right->frames)for(int j=0;j<f.used;++j)f.partial[j].left=0;
    auto image=s;image.detail[unsigned(Dimension::stereo)]={false,1};
    const auto panned=run(makePair(left,right),image);
    req(rms(panned[0],2400,30000)<.001f&&rms(panned[1],2400,30000)>.20f,
        "stereo follows its own selected source for newly synthesized partials");

    auto high=run(pair,s,SR,127,127);
    const double carrier=200*std::exp2(67./12.);
    req(spectral(high[0],carrier)>.015&&spectral(high[0],std::abs(SR-3*carrier))<.008,
        "excited high harmonics are band-limited rather than folded into output");

    // Exercise rapid changes between the native and independent excitation
    // representations during one note. Separate banks retain outgoing
    // ramps and the same underlying source phases; no discrete restarts.
    HybridVoice voice;voice.prepare(SR);voice.reset(15);
    std::vector<float> l(SR),r(SR);
    allocations=0;deletions=0;audit=true;
    for(int t=0;t<SR;t+=64){
        auto x=s;const float u=float(t)/SR;
        x.detail[unsigned(Dimension::timbre)].value=u<.3f?0:u<.6f?1:0;
        voice.render(pair,x,{1,60,float(t)/SR,60},{l.data()+t,r.data()+t,std::min(64,SR-t)});
    }
    audit=false;req(allocations==0&&deletions==0,"harmonic excitation callback allocation/free");
    float jump=0,peak=0;for(int j=1;j<SR;++j){req(std::isfinite(l[j]),"finite excitation automation");
        peak=std::max(peak,std::abs(l[j]));jump=std::max(jump,std::abs(l[j]-l[j-1]));}
    req(peak<1.10f&&jump<.26f,"rapid timbre changes do not click or double the native oscillator bank");
    // Repeated Pitch transitions through the polyphonic center also move
    // between representations. Preserve oscillator phase and bounded sample
    // changes instead of reallocating an in-place native lane to a new note.
    voice.reset(15);const auto polyPair=makePair(a,poly);
    allocations=0;deletions=0;audit=true;
    for(int t=0;t<SR;t+=64){
        auto x=s;const int region=(t*4)/SR;
        x.detail[unsigned(Dimension::pitch)].value=region==0?0:region==1?.5f:region==2?1:0;
        voice.render(polyPair,x,{1,60,float(t)/SR,60},{l.data()+t,r.data()+t,std::min(64,SR-t)});
    }
    audit=false;req(allocations==0&&deletions==0,"mixed pitch and timbre automation callback allocation/free");
    jump=peak=0;for(int j=1;j<SR;++j){req(std::isfinite(l[j]),"finite mixed-pitch automation");
        peak=std::max(peak,std::abs(l[j]));jump=std::max(jump,std::abs(l[j]-l[j-1]));}
    req(peak<1.10f&&jump<.35f,"pitch-family representation changes preserve bounded sample transitions");

    auto unknown=std::make_shared<SourceModel>(*sequence(SR,{503,701,913},.4f));
    unknown->activityKnown=true;unknown->activeRanges={{0,SR}};unknown->detectedRoot=60;unknown->rootConfidence=1;
    for(auto& f:unknown->frames){f.pitchClass=PitchClass::ambiguous;f.pitchConfidence=0;f.f0Hz=0;}
    const auto untrusted=makePair(unknown,b);auto raw=s;raw.roots[0].mode=RootMode::unpitched;raw.roots[1].mode=RootMode::unpitched;
    req(diff(run(untrusted,s),run(untrusted,raw))<1e-5,
        "an old global root cannot force a poorly explained local polyphonic spectrum onto a false single ladder");
    // A mostly monophonic import may contain an actual chord locally.
    // The global root remains trustworthy, but the selected pitch family
    // must not erase the fifth when the analysis explicitly abstains.
    auto locallyAmbiguous=std::make_shared<SourceModel>(*sequence(SR,{200,400,600},.4f));
    auto stable=std::make_shared<SourceModel>(*locallyAmbiguous);
    for(auto* m:{locallyAmbiguous.get(),stable.get()}){
        m->activityKnown=true;m->activeRanges={{0,SR}};m->detectedRoot=60;m->rootConfidence=1;
        for(size_t j=0;j<m->frames.size();++j){auto& f=m->frames[j];
            const bool chord=m==locallyAmbiguous.get()&&j>=30&&j<=90;
            f.pitchClass=chord?PitchClass::ambiguous:PitchClass::monophonic;
            f.pitchConfidence=chord?0:1;f.f0Hz=chord?0:200;f.voicing=1;
            f.partial[2].hz=chord?300:600;f.partial[2].left=f.partial[2].right=chord?.16f:.06f;
            f.partial[2].phaseLeft=f.partial[2].phaseRight=float(std::remainder(tau*.01*j*f.partial[2].hz,tau));
            f.rms=std::sqrt(.5f*(.4f*.4f+.2f*.2f+f.partial[2].left*f.partial[2].left));
        }
    }
    const auto changing=makePair(locallyAmbiguous,stable);
    for(float tone:{.5f,1.f}){
        auto x=s;x.detail[unsigned(Dimension::timbre)].value=tone;
        const auto result=run(changing,x);
        // Sample between the smoothed classifier transitions, rather than
        // mistaking boundary clicks for sustained chord energy.
        auto fallback=x;fallback.roots[0].mode=fallback.roots[1].mode=RootMode::unpitched;
        const auto native=run(changing,fallback);
        constexpr int begin=SR*38/100,length=SR*44/100;
        const auto fifth=spectral(result[0],300,begin,length);
        req(fifth>.045&&fifth>.90*spectral(native[0],300,begin,length),
            "locally ambiguous selected carrier retains its measured fifth despite global root confidence");
        req(std::abs(rms(result[0],begin,length)-rms(native[0],begin,length))<.010,
            "local confidence guard does not change established note dynamics");
        auto swapped=x;swapped.detail[unsigned(Dimension::pitch)].value=1;
        swapped.detail[unsigned(Dimension::timbre)].value=1-tone;
        req(diff(result,run(makePair(stable,locallyAmbiguous),swapped))<1e-5&&
            diff(result,run(changing,x,SR,31))<1e-5,
            "local confidence guard preserves symmetry and callback partition");
        float change=0;for(int j=1;j<SR;++j)change=std::max(change,std::abs(result[0][j]-result[0][j-1]));
        req(change<.20f,"local ambiguity transition does not click or double the oscillator bank");
    }
    voice.reset(15);allocations=0;deletions=0;audit=true;
    for(int t=0;t<SR;t+=64)voice.render(changing,s,{1,60,float(t)/SR,60},
        {l.data()+t,r.data()+t,std::min(64,SR-t)});
    audit=false;req(allocations==0&&deletions==0,"local ambiguity transition callback allocation/free");
    auto detuned=std::make_shared<SourceModel>(*sequence(SR,{200,202,400,404,600,606},.4f));
    detuned->activityKnown=true;detuned->activeRanges={{0,SR}};detuned->detectedRoot=60;detuned->rootConfidence=1;
    for(auto& f:detuned->frames){f.pitchClass=PitchClass::monophonic;f.pitchConfidence=1;f.f0Hz=200;
        for(int j=0;j<f.used;++j)f.partial[j].left=f.partial[j].right=.15f;}
    const auto crowded=makePair(detuned,b);
    req(diff(run(crowded,s),run(crowded,raw))<1e-5,
        "crowded unison harmonics retain the native path rather than collapsing beating");

    const auto dryEndpoint=run(pair,setting(0));const auto near=run(pair,setting(.0001f));
    double error=0,power=0;for(int j=0;j<SR;++j){const double d=near[0][j]-dryEndpoint[0][j];
        error+=d*d;power+=double(dryEndpoint[0][j])*dryEndpoint[0][j];}
    req(error/power<.0004,"new harmonic bank fades continuously away from the dry endpoint");


    // Timbre and pitch never change independent transient/residual controls.
    auto noiseA=std::make_shared<SourceModel>(*a),noiseB=std::make_shared<SourceModel>(*b);
    noiseA->transientAtoms=pulse(4800,.4)->transientAtoms;noiseB->transientAtoms=pulse(6200,.2)->transientAtoms;
    for(auto& f:noiseA->frames){f.noiseLeft[7]=f.noiseRight[7]=.07f;}
    for(auto& f:noiseB->frames){f.noiseLeft[9]=f.noiseRight[9]=.05f;}
    const auto mixed=makePair(noiseA,noiseB);
    req(diff(run(mixed,s,SR,127,60,AuditionLayer::noise),run(mixed,dark,SR,127,60,AuditionLayer::noise))<1e-5&&
        diff(run(mixed,s,SR,127,60,AuditionLayer::attack),run(mixed,dark,SR,127,60,AuditionLayer::attack))<1e-5,
        "harmonic excitation is independent of texture and attack layers");
}
void coherentResidual() {
    auto make = [](int channel, double hz) {
        auto m=std::make_shared<SourceModel>(); m->sampleCount=SR; m->activityKnown=true;
        m->activeRanges={{0,SR}}; m->frames.resize(101);
        auto r=std::make_shared<ResidualRidges>(); r->scale=.5f;
        r->samples.resize(SR/ResidualRidges::decimation);
        for(size_t j=0;j<r->samples.size();++j)
            r->samples[j][channel]=std::int8_t(std::lround(127*std::cbrt(std::sin(tau*hz*j/(SR/3.)))));
        m->ridges=r; for(auto& f:m->frames)f.rms=f.ridgeRms=.25f;
        return m;
    };
    auto p=makePair(make(0,6500),make(1,6500)); auto s=setting(.5f);
    s.detail[unsigned(Dimension::texture)]={false,0};
    s.detail[unsigned(Dimension::stereo)]={false,0};
    auto left=run(p,s);
    const double fundamental=spectral(left[0],6500), image=spectral(left[0],9500);
    req(fundamental>.47 && image<fundamental*.002,"no audible decimation image at native root");
    s.detail[unsigned(Dimension::stereo)].value=1;
    auto right=run(p,s);
    req(rms(right[0],2400,30000)<.001 && rms(right[1],2400,30000)>.33,
        "coherent texture follows independent stereo control incl. hard-left to hard-right");
    auto upper=run(makePair(make(0,1500),{}),setting(0),SR,127,84);
    req(spectral(upper[0],6000)>.44,"upper MIDI notes retain residual components below output Nyquist");

    HybridVoice voice;voice.prepare(SR);voice.reset(17);std::array<float,32> l{},r{};
    {
        auto temporary=makePair(make(0,1500),{});
        voice.render(temporary,setting(0),{1,60,0,60,AuditionLayer::noise},{l.data(),r.data(),17});
    } // All external model data are gone with 47 samples left in the control quantum.
    auto silent=makePair(sequence(SR,{},0),{});
    voice.render(silent,setting(0),{1,60,17.f/SR,60,AuditionLayer::noise},{l.data(),r.data(),32});
    for(int j=0;j<32;++j)req(l[j]==0&&r[j]==0,"no stale ridge access after caller changes model");

    // Equal-sized replacement at the same sample address and the same slot must
    // never observe the previous pair's decoded FIR window. Deliberately swap
    // between callbacks that are inside one quantum, instead of resetting a note.
    voice.reset(17);
    {
        auto temporary=makePair(make(0,1500),{});
        voice.render(temporary,setting(0),{1,60,0,60,AuditionLayer::noise},{l.data(),r.data(),17});
    }
    const auto other=makePair(make(0,6500),{});
    const auto reference=run(other,setting(0),SR,17,60,AuditionLayer::noise);
    voice.render(other,setting(0),{1,60,17.f/SR,60,AuditionLayer::noise},{l.data(),r.data(),32});
    for(int j=0;j<32;++j)req(std::abs(l[j]-reference[0][j+17])<1e-5f&&std::abs(r[j])<1e-6f,
        "decoded window generation never survives source replacement");
}
void residual() {
    auto a = sequence(SR, {}, 0, 1, .20f, 9);
    auto b = sequence(SR, {}, 0, 1, .08f, 12);
    auto p = makePair(a, b);
    auto ca = run(p, setting(0));
    auto cb = run(p, setting(1));
    auto r = run(makePair(a, {}), setting(.5));
    req(diff(ca, r) < 1e-4, "noise endpoint deterministic");
    double lv = rms(ca[0], 12000, 30000), rv = rms(ca[1], 12000, 30000), cross = 0;
    for (int i = 12000; i < 42000; ++i)
        cross += ca[0][i] * ca[1][i];
    cross /= 30000 * lv * rv;
    req(lv > .17 && lv < .23 && rv > .08 && rv < .12 && cross < -.66 && cross > -.84,
        "band RMS/stereo correlation");
    req(rms(cb[0], 10000, 30000) > .067 && rms(cb[0], 10000, 30000) < .093, "donor-only residual energy");
    auto x = pulse(4800, .9), y = pulse(14400, .5);
    auto pair = makePair(x, y);
    auto ra = run(pair, setting(0)), rb = run(pair, setting(1)), hy = run(pair, setting(.5));
    req(ra[0][4802] > .895 && rb[0][14402] > .496, "phase-bearing native impulse");
    req(hy[0][9602] > .694 && hy[1][9603] < -.44 && std::abs(hy[0][4802]) < 1e-3,
        "single moved attack plus stereo arrival");
    auto sh = setting(.5);
    sh.detail[unsigned(Dimension::attack)] = {false, 0};
    sh.detail[unsigned(Dimension::dynamics)] = {false, 0};
    req(run(pair, sh)[0][9602] > .895, "independent attack selection and dynamics");
    sh.detail[unsigned(Dimension::dynamics)] = {false, 1};
    req(std::abs(run(pair, sh)[0][9602] - .5) < .004, "impulse Dynamics controls strength");
    auto leftHit = pulse(4800, .6), rightHit = pulse(14400, .6);
    for (auto& q : leftHit->transientAtoms.front().pcm)
        q[1] = 0;
    for (auto& q : rightHit->transientAtoms.front().pcm) {
        q[1] = q[0];
        q[0] = 0;
    }
    sh.detail[unsigned(Dimension::stereo)] = {false, 1};
    auto panned = run(makePair(leftHit, rightHit), sh);
    req(panned[1][9602] > .59 && std::abs(panned[0][9602]) < .001, "impulse stereo overrides attack pan");
    auto opposed = run(makePair(pulse(4800, .6), pulse(4800, -.6)), setting(.5));
    req(rms(opposed[0], 4795, 25) > .06, "opposite-polarity attacks do not null at midpoint");
    std::cout << "Noise measured L/R " << lv << "/" << rv << " corr " << cross << "\n";
}
#ifdef MORPH_TEST_SOURCE_ANALYSIS
void integrated() {
    morph::Audio x;
    for (auto& channel : x.ch)
        channel.resize(SR);
    for (int i = 0; i < SR; ++i) {
        double t = double(i) / SR;
        double fade = std::min({1., t / .005, (1 - t) / .005});
        const float k = float(fade * .46 * std::cos(tau * 440 * t + .62));
        x.ch[0][i] = k;
        x.ch[1][i] = -.6f * k;
    }
    auto note = analyze(x);
    auto p = makePair(note, {});
    auto dry = run(p, setting(0));
    double err = 0, raw = 0;
    for (int i = 2400; i < SR - 2400; ++i) {
        auto delta = x.ch[0][i] - dry[0][i];
        err += delta * delta;
        raw += x.ch[0][i] * x.ch[0][i];
    }
    std::cout << "Analyze -> pair -> synthesis measured 440 Hz, SNR " << 10 * std::log10(raw / (err + 1.e-30))
              << " dB, amplitude " << spectral(dry[0], 440) << ", peak input/output " << x.ch[0][257] << "/"
              << dry[0][257] << "\n";
    req(10 * std::log10(raw / (err + 1.e-30)) > 30, "sine reconstruction SNR");
    req(spectral(dry[0], 440) > .44, "actual source analysis must rebuild loud fundamental");
    morph::Audio pulseInput;
    for (auto& ch : pulseInput.ch)
        ch.resize(SR);
    pulseInput.ch[0][6000] = .8f;
    pulseInput.ch[1][6001] = -.7f;
    auto impulse = run(makePair(analyze(pulseInput), {}), setting(0));
    req(impulse[0][6000] > .77 && impulse[1][6001] < -.67, "actual analysis preserves short stereo impulse");
}
#endif
void fluctuatingModelsAndSolos() {
    auto a = std::make_shared<SourceModel>(*sequence(SR, {277.f, 564.f, 830.f}, .44));
    auto b = std::make_shared<SourceModel>(*sequence(SR / 2, {399.f, 640.f}, .33f, -.5f));
    a->transientAtoms = pulse(4800, .25)->transientAtoms;
    b->transientAtoms = pulse(8000, -.2)->transientAtoms;
    for (auto* m : {a.get(), b.get()})
        for (size_t i = 0; i < m->frames.size(); ++i) {
            auto& f = m->frames[i];
            int band = int((i / 3 + 5) % bandCount), alt = int((i / 7 + 8) % bandCount);
            f.noiseLeft[band] = .09f;
            f.noiseRight[band] = .048f;
            f.noiseCorrelation[band] = .8f;
            f.noiseRight[alt] += (i % 5 == 0 ? .045f : 1.e-6f);
            if (i % 17 < 3)
                f.used = 0;
        }
    auto p = makePair(a, b), reverse = makePair(b, a);
    auto s = setting(.5);
    s.alignment = Alignment::free;
    auto all = run(p, s), body = run(p, s, SR, 137, 60, AuditionLayer::body),
         noise = run(p, s, SR, 137, 60, AuditionLayer::noise),
         hit = run(p, s, SR, 137, 60, AuditionLayer::attack);
    for (int c = 0; c < 2; ++c)
        for (int j = 0; j < SR; ++j)
            req(std::abs(all[c][j] - body[c][j] - noise[c][j] - hit[c][j]) < 1.5e-6f,
                "isolated layers must sum to original");
    req(rms(body[0], 1000, 10000) > .02 && rms(noise[0], 1000, 10000) > .01 &&
            *std::max_element(hit[0].begin(), hit[0].end()) > .09,
        "component solos audible");
    req(diff(all, run(reverse, s)) < 2.e-5, "busy and silent lanes preserve orientation at middle");
    for (int k = 0; k < 2; ++k) {
        s.morph = float(k);
        auto effective = run(p, s), pure = run(k ? makePair({}, b) : makePair(a, {}), s);
        req(diff(effective, pure) < 1.e-5,
            "source reconstruction invariant despite reactivating noise and tonal lanes");
        s.morph = k ? .9999f : .0001f;
        auto near = run(p, s);
        double sum = 0, pow = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < SR; ++i) {
                const double d = near[ch][i] - pure[ch][i];
                sum += d * d;
                pow += double(pure[ch][i]) * pure[ch][i];
            }
        req(sum / pow < .0004, "adjacent endpoint continuity on sparse partials and changing residual");
    }
}
void detailedSupportAndWrapping() {
    auto a = std::make_shared<SourceModel>(*sequence(SR, {310}, .43));
    a->activityKnown = true;
    a->activeRanges = {{12000, 18000}, {36000, 42000}};
    const auto b = sequence(SR, {440}, .3);
    auto solo = run(makePair(a, {}), setting(0));
    req(rms(solo[0], 11000, 1000) == 0 && rms(solo[0], 17000, 960) > .2 && rms(solo[0], 18500, 512) == 0,
        "true source silence either side of measured activity");
    auto pair = makePair(a, b);
    req(rms(run(pair, setting(1))[0], 11000, 1000) > .19 && rms(run(pair, setting(.5))[0], 11000, 1000) > .08,
        "dormant A must not gate a sustained B");
    auto src = std::make_shared<SourceModel>(*sequence(SR, {}, 0));
    TransientAtom atom;
    atom.start = 4800;
    atom.peakOffset = 0;
    atom.pcm.resize(576);
    for (int i = 0; i < 576; ++i) {
        const float v = .8f * std::exp(-float(i) / 110) * std::sin(float(tau * 110 * i / SR) + .2f);
        atom.pcm[i] = {v, -v};
    }
    src->transientAtoms = {atom};
    auto p = makePair(src, {});
    auto ss = setting(0);
    ss.playback = Playback::sustainLoop;
    ss.loopStart = .08f;
    ss.loopEnd = .102f;
    const auto y = run(p, ss, 16000, 127), z = run(p, ss, 16000, 39);
    req(diff(y, z) < 1e-4, "wrap de-click independent of host partition");
    for (int seam = 4896; seam + 2 < 16000; seam += 1056)
        for (int i = seam - 1; i <= seam + 2; ++i)
            req(std::abs(y[0][i] - y[0][i - 1]) < .009f, "no sharp repeated wrap step in measured transient");
    ss.loopStart = .1001f;
    ss.loopEnd = .1012f;
    auto tiny = run(p, ss, 8000, 7);
    for (float v : tiny[0])
        req(std::abs(v) < 1, "bounded correction in tiny region");
}
void overlappingStretchedAttacks() {
    auto a = std::make_shared<SourceModel>(*sequence(SR / 3, {}, 0));
    auto b = std::make_shared<SourceModel>(*sequence(SR, {}, 0));
    auto hit = [](int start, int count, float gain) {
        TransientAtom t;
        t.start = start;
        t.peakOffset = 1;
        t.pcm.resize(count);
        for (int i = 1; i < count - 1; ++i) {
            const auto v = gain * std::exp(-float(i - 1) / 100);
            t.pcm[i] = {v, -.6f * v};
        }
        return t;
    };
    // Two unmatched A attacks fall within the stretched B tail. A nearest-peak
    // scheduler used to drop part of B at C=100 even when the A events had zero gain.
    a->transientAtoms = {hit(4799, 32, .3f), hit(4863, 32, .4f), hit(4930, 32, .26f)};
    b->transientAtoms = {hit(14399, 576, .65f)};
    auto ab = makePair(a, b), ba = makePair(b, a);
    for (auto align : {Alignment::stretch, Alignment::free, Alignment::loop}) {
        auto s = setting(1);
        s.alignment = align;
        auto y = run(ab, s), pure = run(makePair({}, b), s);
        req(rms(pure[0], 14400, 400) > .12, "fixture has long measured attack tail");
        req(diff(y, pure) < 1.e-5, "overlapping donor attacks cannot truncate an audible source");
        s.morph = .9999f;
        const auto near = run(ab, s);
        double error = 0, energy = 0;
        for (int j = 0; j < SR; ++j) {
            double e = near[0][j] - pure[0][j];
            error += e * e;
            energy += double(pure[0][j]) * pure[0][j];
        }
        req(error / energy < .0004, "stretch-near-endpoint continuous reconstruction");
        s.morph = .5f;
        const auto z = run(ab, s);
        req(diff(z, run(ba, s)) < 2.e-5, "overlapping attack symmetry");
        req(diff(z, run(ab, s, SR, 7)) < 2.e-5, "overlapping attacks independent of host splits");
    }
    // Native source samples may contain more than one extracted interval in a render
    // quantum. A one-atom-per-block implementation misses the second short event.
    a->transientAtoms = {hit(2400, 4, .6f), hit(2405, 4, .4f)};
    auto native = makePair(a, {});
    auto s = setting(0);
    auto y = run(native, s, SR / 3, 64);
    req(y[0][2401] > .599 && y[0][2406] > .399, "two attacks inside same render span");
    req(diff(y, run(native, s, SR / 3, 5)) < 1.e-5, "native atom traversal partition stable");
}
void asymmetricStretchClock() {
    // These unequal, non-integral-second durations used to put the selected
    // duration 1 ulp away from its standalone source, changing a frame floor at
    // exact hop boundaries (even with zero donor gain). Alternating phase slopes
    // make such a mistake audible long after the boundary.
    auto a = std::make_shared<SourceModel>(*sequence(547123, {311.f}, .33f));
    auto b = std::make_shared<SourceModel>(*sequence(17591, {349.f, 702.f}, .26f, -.5f));
    for (auto* m : {a.get(), b.get()}) {
        auto& f = m->frames;
        for (size_t i = 0; i < f.size(); ++i)
            for (unsigned j = 0; j < f[i].used; ++j) {
                auto& p = f[i].partial[j];
                const float shift = .13f * std::sin(float(i * 1.93 + j));
                p.phaseLeft += shift;
                p.phaseRight += shift;
            }
    }
    const auto p = makePair(a, b), reverse = makePair(b, a);
    for (int k = 0; k < 2; ++k) {
        auto s = setting(float(k));
        const auto solo = run(k ? makePair({}, b) : makePair(a, {}), s, 547123, 127);
        const auto together = run(p, s, 547123, 127);
        req(diff(solo, together) < 1.e-5, "stretch endpoints preserve exact native time lattice");
        s.morph = k ? .9999f : .0001f;
        const auto near = run(p, s, 547123, 127);
        double error = 0, energy = 0;
        for (size_t n = 0; n < solo[0].size(); ++n) {
            double e = near[0][n] - solo[0][n];
            error += e * e;
            energy += double(solo[0][n]) * solo[0][n];
        }
        req(error / energy < .0004, "stretch near-edge phase trajectory continuity");
        s.morph = k ? .9999f : .0001f;
        auto rev = s;
        rev.morph = 1 - s.morph;
        req(diff(near, run(reverse, rev, 547123, 127)) < 1.e-5, "swapped near-edge source mapping");
    }
}
void cost() {
    auto m = std::make_shared<SourceModel>(*sequence(SR, {200}));
    for (auto& f : m->frames) {
        f.used = partialCount;
        for (unsigned j = 0; j < f.used; ++j) {
            auto& q = f.partial[j];
            q.track = j + 1;
            q.hz = 90 * (j + 1);
            q.left = q.right = .28f / (j + 1);
        }
        for (unsigned j = 0; j < bandCount; ++j) {
            f.noiseRight[j] = f.noiseLeft[j] = .009;
            f.noiseCorrelation[j] = .45;
        }
    }
    auto q = makePair(m, m);
    std::array<HybridVoice, maxVoices> bank;
    for (unsigned i = 0; i < bank.size(); ++i) {
        bank[i].prepare(SR);
        bank[i].reset(i + 23);
    }
    float l[128], r[128];
    auto s = setting(.47);
    s.playback = Playback::sustainLoop;
    double signature = 0;
    const auto begin = std::chrono::steady_clock::now();
    audit = true;
    for (int i = 0; i < SR; i += 128)
        for (unsigned j = 0; j < bank.size(); ++j) {
            bank[j].render(q, s, {.8f, float(54 + j), float(double(i) / SR), int(54 + j)}, {l, r, 128});
            signature += l[11] + r[17];
        }
    for (auto& v : bank)
        v.reset(13);
    audit = false;
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    req(std::isfinite(signature) && allocations == 0 && deletions == 0, "render/reset allocation/free");
    std::cout << "M1 single-thread x16 voices, 40 partials + 16 stereo residual bands, 48k/128: " << ms
              << " ms per 1.0s; no alloc/free\n";
}
} // namespace
void* operator new(std::size_t s) {
    if (audit)
        ++allocations;
    if (auto p = std::malloc(s ? s : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
    if (audit)
        ++deletions;
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    if (audit)
        ++deletions;
    std::free(p);
}
void* operator new[](std::size_t s) { return ::operator new(s); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
int main() {
    try {
        tonal();
        detailsAndEdges();
        chordAndTime();
        residual();
        coherentResidual();
        manualRootsAndPolyphony();
        separatedArticulationClock();
        independentHarmonicExcitation();
        persistentRoleLanes();
        fluctuatingModelsAndSolos();
        detailedSupportAndWrapping();
        overlappingStretchedAttacks();
        asymmetricStretchClock();
        cost();
#ifdef MORPH_TEST_SOURCE_ANALYSIS
        integrated();
#endif
        bool aborted = false;
        try {
            makePair(sequence(480, {}), {}, [] { return true; });
        } catch (const std::runtime_error&) {
            aborted = true;
        }
        req(aborted, "worker cancellation");
        std::cout << "Hybrid DSP checks passed\n";
        return 0;
    } catch (std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
