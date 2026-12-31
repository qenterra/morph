#include "../src/instrument/contract.h"
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
using namespace morph;
using namespace morph::instrument;
namespace {
void require(bool ok,const char* expr,int line) {
    if(!ok){std::cerr<<"instrument-analysis:"<<line<<" failed: "<<expr<<"\n";std::exit(1);}
}
#define CHECK(expr) require(bool(expr),#expr,__LINE__)
constexpr double tau=2*std::numbers::pi;
Audio blank(int n) { Audio a; for(auto& c:a.ch)c.resize(n); return a; }
void add(Audio& a,double f,float l,float r,double phase=0) {
    for(int i=0;i<a.frames();++i) {
        const auto v=float(std::cos(tau*f*i/rate+phase));
        a.ch[0][i]+=l*v; a.ch[1][i]+=r*v;
    }
}
float residualRms(const ModelFrame& f) {
    double sum=0; for(auto b:f.noiseLeft)sum+=b*b; return float(std::sqrt(sum));
}
void checkFrames(const SourceModel& m) {
    CHECK(!m.frames.empty()); CHECK(m.sampleRate==rate&&m.hop>0&&m.sampleCount>0);
    for(const auto& f:m.frames) {
        CHECK(f.used<=partialCount&&f.onset>=0&&f.onset<=1&&std::isfinite(f.rms));
        for(unsigned j=0;j<f.used;++j) {
            CHECK(f.partial[j].track!=0&&f.partial[j].hz>0);
            if(j)CHECK(f.partial[j].hz>=f.partial[j-1].hz);
        }
        for(unsigned j=0;j<bandCount;++j) {
            CHECK(f.noiseLeft[j]>=0&&f.noiseRight[j]>=0);
            CHECK(std::abs(f.noiseCorrelation[j])<=1);
        }
    }
}
}
int main(int argc,char**) {
    if(argc>1) {
        auto longClip=blank(rate*maxSeconds);
        double angle=0;
        for(int i=0;i<longClip.frames();++i) {
            angle+=tau*(220+.5*std::sin(double(i)/rate))/rate;
            longClip.ch[0][i]=float(.29*std::sin(angle)+.14*std::cos(2*angle));
            longClip.ch[1][i]=-.8f*longClip.ch[0][i];
        }
        auto t=std::chrono::steady_clock::now();
        auto m=analyze(longClip);
        const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();
        std::size_t footprint=m->frames.capacity()*sizeof(ModelFrame)+m->onsets.capacity()*sizeof(int)
                             +m->transientAtoms.capacity()*sizeof(TransientAtom);
        if(m->ridges)footprint+=m->ridges->samples.capacity()*sizeof(m->ridges->samples[0]);
        footprint+=m->activeRanges.capacity()*sizeof(ActivityRange);
        for(auto& a:m->transientAtoms)footprint+=a.pcm.capacity()*sizeof(a.pcm[0]);
        std::cout<<"120s analysis: "<<seconds<<"s, model payload "<<footprint<<" bytes, "
                 <<m->frames.size()<<" frames, "<<m->transientAtoms.size()<<" atoms\n";
        CHECK(m->detectedRoot==57&&footprint<19*1024*1024);
        return 0;
    }
    auto tone=blank(rate); add(tone,440,.6f,-.3f,.21);
    auto m=analyze(tone); checkFrames(*m);
    CHECK(m->detectedRoot==69&&m->rootConfidence>.65);
    const auto& f=m->frames[40];
    CHECK(f.pitchClass==PitchClass::monophonic&&std::abs(f.f0Hz-440)<1);
    auto peak=std::max_element(f.partial.begin(),f.partial.begin()+f.used,
                                [](auto& a,auto& b){return a.left<b.left;});
    CHECK(std::abs(peak->left-.6)<.035&&std::abs(peak->right-.3)<.025);
    CHECK(std::abs(std::abs(std::remainder(peak->phaseLeft-peak->phaseRight,tau))-std::numbers::pi)<.02);
    CHECK(f.stereoCorrelation<-.999&&residualRms(f)<.025);
    const auto id=peak->track;
    auto& next=m->frames[41]; CHECK(std::any_of(next.partial.begin(),next.partial.begin()+next.used,[id](auto p){return p.track==id;}));
    std::cout<<"A4: "<<f.f0Hz<<" Hz, confidence "<<f.pitchConfidence<<", residual RMS "<<residualRms(f)<<"\n";
    for(auto hz:{55.,110.,261.63,880.,1760.}) {
        auto a=blank(rate/2); add(a,hz,.25f,.2f); add(a,2*hz,.3f,.1f); add(a,3*hz,.12f,.1f);
        auto s=analyze(a); CHECK(s->detectedRoot==std::lround(69+12*std::log2(hz/440)));
    }
    auto implied=blank(rate/2);
    for(auto hz:{220.,330.,440.})add(implied,hz,.15f,.12f);
    CHECK(analyze(implied)->detectedRoot==45);
    auto chord=blank(rate); for(auto hz:{261.626,329.628,391.995}) add(chord,hz,.2f,.17f);
    auto c=analyze(chord); checkFrames(*c); CHECK(c->detectedRoot<0&&c->frames[30].pitchClass==PitchClass::ambiguous);
    std::mt19937 rng(37); std::uniform_real_distribution<float> dist(-.25f,.25f);
    auto noise=blank(rate);
    for(auto& side:noise.ch)for(auto& x:side)x=dist(rng);
    auto n=analyze(noise); checkFrames(*n); CHECK(n->detectedRoot<0&&n->frames[40].f0Hz==0);
    CHECK(residualRms(n->frames[40])>.10);
    auto& testNoise=n->frames[40];double oscPower=0;
    for(unsigned i=0;i<testNoise.used;++i)oscPower+=.25*(std::pow(testNoise.partial[i].left,2)+std::pow(testNoise.partial[i].right,2));
    CHECK(oscPower/std::pow(testNoise.rms,2)<.03);
    double noiseOsc=0,noiseRaw=0;
    for(unsigned t=3;t+3<n->frames.size();++t){
        const auto& g=n->frames[t];noiseRaw+=g.rms*g.rms;
        for(unsigned j=0;j<g.used;++j)noiseOsc+=.25*(g.partial[j].left*g.partial[j].left+g.partial[j].right*g.partial[j].right);
    }
    CHECK(noiseOsc/noiseRaw<.03);
    std::cout<<"broadband noise: "<<int(testNoise.used)<<" partials, partial/raw power "<<oscPower/std::pow(testNoise.rms,2)<<"\n";
    auto bell=blank(rate);for(auto hz:{217.,377.,703.,1191.})add(bell,hz,.1f,.12f);
    auto inharmonic=analyze(bell);CHECK(inharmonic->detectedRoot<0&&inharmonic->frames[40].pitchClass==PitchClass::ambiguous);
    auto pitchless=blank(rate/2);
    for(int i=0;i<pitchless.frames();++i){float x=dist(rng);pitchless.ch[0][i]=x;pitchless.ch[1][i]= -x;}
    auto wideNoise=analyze(pitchless);auto& nf=wideNoise->frames[25];
    CHECK(nf.stereoCorrelation<-.999f&&nf.noiseCorrelation[bandCount-2]<-.999f);
    auto silence=analyze(blank(1)); CHECK(silence->detectedRoot==-1&&silence->frames[0].rms==0);
    auto hits=blank(rate);
    for(int at:{4800,16800,31200})for(int i=0;i<600;++i)hits.ch[0][at+i]=hits.ch[1][at+i]=std::exp(-i/95.f)*(i==0?1.f:dist(rng));
    auto hitModel=analyze(hits); CHECK(hitModel->detectedRoot<0);
    for(int at:{4800,16800,31200}) CHECK(std::any_of(hitModel->onsets.begin(),hitModel->onsets.end(),[&](int t){return std::abs(t-at)<480;}));
    CHECK(hitModel->transientAtoms.size()==3);
    for(const auto& atom:hitModel->transientAtoms) {
        CHECK(atom.pcm.size()<=576 && !atom.pcm.empty());
        CHECK(atom.peakOffset>=0 && std::size_t(atom.peakOffset)<atom.pcm.size());
    }
    auto spike=blank(rate/2);
    spike.ch[0][9600]=.8f;spike.ch[1][9601]=-.7f;
    auto transient=analyze(spike);
    CHECK(transient->transientAtoms.size()==1);
    const auto& atom=transient->transientAtoms.front();CHECK(atom.start==9600);
    CHECK(std::abs(atom.pcm[0][0]-.8f)<1.e-5 && std::abs(atom.pcm[1][1]+.7f)<1.e-5);
    CHECK(residualRms(transient->frames[20])<1.e-5);
    auto kick=blank(rate);
    for(int i=0;i<3360;++i){
        const double t=double(i)/rate;
        kick.ch[0][i]=kick.ch[1][i]=float(.8*std::exp(-45*t)*std::cos(tau*(90*t+90./25*(1-std::exp(-25*t)))));
    }
    auto km=analyze(kick); CHECK(km->detectedRoot==-1);
    for(int j=0;j<7;++j){
        CHECK(km->frames[j].used>0);
        const auto& g=km->frames[j];
        const auto best=std::max_element(g.partial.begin(),g.partial.begin()+g.used,[](auto x,auto y){return x.left<y.left;});
        const float expect=90+90*std::exp(-25*j*.01);
        CHECK(std::abs(best->hz-expect)<9);
    }
    CHECK(km->activityKnown && km->activeRanges.size()==1 && km->activeRanges[0].begin==0 && km->activeRanges[0].end==3360);
    auto gated=blank(rate);
    for(int i=rate/2;i<31200;++i)gated.ch[0][i]=gated.ch[1][i]=float(.4*std::cos(tau*523.251*i/rate));
    auto gm=analyze(gated); CHECK(gm->activityKnown && gm->activeRanges.size()==1);
    CHECK(gm->activeRanges[0].begin==rate/2 && gm->activeRanges[0].end==31200);
    auto mixed=tone; for(int i=rate/2;i<rate;++i)for(int ch=0;ch<2;++ch)mixed.ch[ch][i]=noise.ch[ch][i];
    auto mixedModel=analyze(mixed); CHECK(mixedModel->frames[18].pitchClass==PitchClass::monophonic);
    CHECK(mixedModel->frames[78].pitchClass==PitchClass::unpitched);
    auto chirp=blank(rate); for(int i=0;i<rate;++i)chirp.ch[0][i]=chirp.ch[1][i]=float(.5*std::cos(tau*(180.*i/rate+250.*i*i/rate/rate)));
    auto contour=analyze(chirp); CHECK(contour->frames[25].f0Hz>298&&contour->frames[25].f0Hz<312);
    CHECK(contour->frames[75].f0Hz>548&&contour->frames[75].f0Hz<562&&contour->detectedRoot==-1);
    int calls=0; bool stopped=false; try{ (void)analyze(tone,[&](){return ++calls>5;}); }catch(const std::runtime_error&){stopped=true;}
    CHECK(stopped&&calls==6);
    auto invalid=blank(1);invalid.ch[1].clear(); bool rejected=false; try{(void)analyze(invalid);} catch(const std::invalid_argument&){rejected=true;} CHECK(rejected);
    auto bad=blank(48);bad.ch[0][20]=std::numeric_limits<float>::quiet_NaN();rejected=false;
    try{(void)analyze(bad);}catch(const std::invalid_argument&){rejected=true;} CHECK(rejected);
    std::cout<<"analysis: track IDs, amp/phase, F0/contours, chord ambiguity, silence/noise/percussion, stereo, cancellation, bounds pass\n";
}
