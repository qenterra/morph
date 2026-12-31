#include "contract.h"
#include "fft/factor-spectrum.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace morph::instrument {
namespace {
namespace tf = structural::factor;
constexpr double tau = 2 * std::numbers::pi;
constexpr int N = tf::fftSize, K = tf::bins;
constexpr int H = 480;  // 10 ms center-to-center at the normalized model rate.
constexpr float lowSplit = 1150;
using CC = std::array<float, 2>;
float unit(double x) { return float(std::clamp(x, 0., 1.)); }
void poll(const Cancel& cancel) {
    if (cancel && cancel()) throw std::runtime_error("Cancelled");
}
float weight(const Partial& p) { return p.left * p.left + p.right * p.right; }
float hzAt(int k, int stride) { return k * (float(rate) / (N * stride)); }

// Packed stereo, never M-only: an opposite-polarity note must have exactly the
// same chance of being detected as a center-panned one. Long low-frequency
// view adds twofold temporal support. A centered binomial prefilter before
// decimation has no phase delay; compensate its small passband droop.
struct Spectrum {
    tf::Packed z{};
    tf::Channels ch{};
    std::array<float, K> power{};
    float sumWindow = 0, sumWindowSquared = 0;
    void read(const tf::Fourier& plan, const Audio& a, int center, int step) {
        sumWindow = sumWindowSquared = 0;
        for (int j = 0; j < N; ++j) {
            const int i = center + (j - N / 2) * step;
            const float win = plan.window[j];
            if (i < 0 || i >= a.frames()) { z[j] = {}; continue; }
            float l = a.ch[0][i], r = a.ch[1][i];
            if (step == 2) {
                // Reflected/constant end extension exists only inside this prefilter.
                const int m = std::max(0, i - 1), p = std::min(a.frames() - 1, i + 1);
                const int m2 = std::max(0, i - 2), p2 = std::min(a.frames() - 1, i + 2);
                l = (a.ch[0][m2] + a.ch[0][p2] + 4*(a.ch[0][m] + a.ch[0][p]) + 6*l)/16;
                r = (a.ch[1][m2] + a.ch[1][p2] + 4*(a.ch[1][m] + a.ch[1][p]) + 6*r)/16;
            }
            if (step == 4) {
                l=r=0;
                for(int d=-3;d<=3;++d){
                    const int at=std::clamp(i+d,0,a.frames()-1);
                    const float g=(4.f-std::abs(float(d)))/16.f;
                    l+=g*a.ch[0][at];r+=g*a.ch[1][at];
                }
            }
            z[j] = tf::Complex{l * win, r * win};
            sumWindow += win; sumWindowSquared += win*win;
        }
        plan.fft(z, false);
        for (int k = 0; k < K; ++k) {
            const auto v = z[k], u = std::conj(z[(N-k)%N]);
            const float sign = (k&1) ? -.5f : .5f;
            ch[0][k] = (u+v)*sign;
            ch[1][k] = (v-u)*tf::Complex{0,-sign};
            power[k] = std::norm(ch[0][k]) + std::norm(ch[1][k]);
        }
    }
};
struct Candidate { Partial p; float rank; bool swept=false; };
using Candidates = std::vector<Candidate>;

void gather(const Spectrum& s, int step, Candidates& candidates) {
    const float low=step==4?25.f:(step==2?200.f:lowSplit);
    const float high=step==4?200.f:(step==2?lowSplit:float(rate)*.492f);
    const int first=std::max(2,int(low*N*step/rate)-2);
    const int last=std::min(K-2,int(high*N*step/rate)+2);
    const float noiseFloor = *std::max_element(s.power.begin()+first, s.power.begin()+last+1)*1.e-7f + 1.e-14f;
    for (int k=first; k<=last; ++k) {
        const float peak = s.power[k];
        if (peak < noiseFloor || peak <= s.power[k-1] || peak < s.power[k+1]) continue;
        // A random broadband maximum can fit three bins and deep adjacent
        // valleys by chance. Compare its energy with a robust local floor,
        // not an assumed global noise level, before spending an oscillator.
        std::array<float,16> floor{};
        unsigned bins=0;
        for(int d:{-25,-20,-16,-12,-9,-7,-5,-4,4,5,7,9,12,16,20,25})
            if(k+d>=0 && k+d<K)floor[bins++]=s.power[k+d];
        auto mid=floor.begin()+bins/2;
        std::nth_element(floor.begin(),mid,floor.begin()+bins);
        if(peak < 9.f*(*mid))continue;
        const double a = .5*std::log(std::max(double(s.power[k-1])/peak,1.e-20));
        const double b = .5*std::log(std::max(double(s.power[k+1])/peak,1.e-20));
        const double delta = std::clamp(.5*(a-b)/std::min(-1.e-12,a+b),-.5,.5);
        const float freq = float((k+delta)*rate/(step*N));
        if(freq<low || freq>=high)continue;
        // An isolated peak must fit the *shape* of the Gaussian main lobe,
        // not just be bigger than its neighbours (noise has maxima too).
        // Look for a resolved valley on either side. An arithmetic average
        // of the shoulders includes the *next* note of a chord and falsely
        // erases the entire chord when its notes are evenly spaced.
        float leftValley=peak,rightValley=peak;
        for(int d=2;d<=6;++d) {
            if(k>=d)leftValley=std::min(leftValley,s.power[k-d]);
            if(k+d<K)rightValley=std::min(rightValley,s.power[k+d]);
        }
        const float contrast=peak/(.5f*(leftValley+rightValley)+peak*1.e-8f);
        const double width = -(a+b);
        if (contrast < 6.5f || width<.23 || width>1.55) continue;
        const float quality = unit((contrast-5)/16)*unit((width-.21)/.35)*unit((1.6-width)/.35);
        if (quality<.085f) continue;
        const double angle=std::numbers::pi*freq/rate;
        const double drop=step==4?std::pow(std::sin(4*angle)/(4*std::sin(angle)),2.)
                                   :(step==2?std::pow(std::cos(angle),4.):1.);
        const float amplitude = float(2*std::exp(.5*std::pow(tau*delta/7.,2))/
                                      std::max(1.,s.sumWindow*drop));
        Partial p{};
        p.hz=freq; p.left=amplitude*std::abs(s.ch[0][k]); p.right=amplitude*std::abs(s.ch[1][k]);
        p.phaseLeft=std::arg(s.ch[0][k]); p.phaseRight=std::arg(s.ch[1][k]);
        candidates.push_back({p,quality});
    }
}

// One-to-one local continuation; priority goes to the strongest stable,
// spectrally isolated peak. Monotonic IDs do not alias dying and born tracks.
// Single-component damped/chirped model for very short low-frequency
// resonances. FFT main-lobe assumptions fail when a kick has only a few
// cycles and a rapidly changing frequency. Zero crossings seed a local
// nonlinear fit; the observed unfiltered stereo waveform must explain
// at least 92% of its energy. Polyphonic chords or noise cannot pass by
// choosing an arbitrary low-frequency spectral maximum.
struct SweepFit {
    Partial p;
    double quality=0, slope=0, decay=0;
};
SweepFit fitSweep(const Audio& a,int center,int lo,int hi) {
    constexpr double maximumFrequency=580;
    if(hi-lo<720) return {};
    std::array<double,32> crossings{};
    int count=0;double e[2]{};
    for(int i=lo;i<hi;++i){
        e[0]+=double(a.ch[0][i])*a.ch[0][i];
        e[1]+=double(a.ch[1][i])*a.ch[1][i];
    }
    const auto& dominant=a.ch[e[0]>=e[1]?0:1];
    if(std::max(e[0],e[1])<1.e-10)return {};
    int previousSign=dominant[lo]>=0?1:-1;
    for(int i=lo+1;i<hi;++i) {
        const float y=dominant[i];
        if(y==0)continue;
        int sign=y>0?1:-1;
        if(sign!=previousSign){
            if(count==int(crossings.size()))return {};
            // Fractional zero crossing; zero samples themselves do not cause
            // artificial alternation in a mostly silent segment.
            const double x=dominant[i-1];
            crossings[count++]=(i-1+x/(x-double(y))-center)/rate;
            previousSign=sign;
        }
    }
    if(count<3)return {};
    double sum=0,sx=0,sy=0,sxx=0,sxy=0;
    for(int i=0;i+1<count;++i){
        const double t=.5*(crossings[i]+crossings[i+1]);
        const double f=.5/(crossings[i+1]-crossings[i]);
        if(!(f>=25 && f<=maximumFrequency))return {};
        sum+=1;sx+=t;sy+=f;sxx+=t*t;sxy+=t*f;
    }
    double slope=(sum*sxy-sx*sy)/std::max(1.e-12,sum*sxx-sx*sx);
    double hz=(sy-slope*sx)/sum;
    if(hz<20 || hz>maximumFrequency || std::abs(slope)>12000)return {};

    // Variable projection: with frequency, linear chirp and logarithmic
    // amplitude slope fixed, the quadrature coefficients are linear.
    // Deterministic coordinate descent refines the zero-crossing seed.
    auto evaluate=[&](double f,double df,double d){
        SweepFit q;
        if(f<20||f>maximumFrequency||std::abs(df)>12000||std::abs(d)>180)return q;
        if(f+df*(lo-center)/rate<10||f+df*(hi-center)/rate<10)return q;
        double cc=0,ss=0,cs=0;double yc[2]{},ys[2]{},yy[2]{};
        for(int i=lo;i<hi;i+=6) {
            const double t=double(i-center)/rate;
            const double phi=tau*(f*t+.5*df*t*t);
            // Local analysis support: soft bounded window prioritizes the
            // frame center but remains one-sided at a true onset/end.
            const double w=std::exp(-.5*t*t/(.009*.009));
            const double env=std::exp(d*t), c=env*std::cos(phi),s=env*std::sin(phi);
            cc+=w*c*c;ss+=w*s*s;cs+=w*c*s;
            for(int ch=0;ch<2;++ch){
                const double y=a.ch[ch][i];
                yc[ch]+=w*y*c;ys[ch]+=w*y*s;yy[ch]+=w*y*y;
            }
        }
        const double det=cc*ss-cs*cs;if(det<1.e-14)return q;
        double explained=0;
        for(int ch=0;ch<2;++ch) {
            const double c=(yc[ch]*ss-ys[ch]*cs)/det,s=(ys[ch]*cc-yc[ch]*cs)/det;
            const double amp=std::hypot(c,s),phase=std::atan2(-s,c);
            if(amp>24)return SweepFit{};
            if(ch==0){q.p.left=float(amp);q.p.phaseLeft=float(phase);}
            else{q.p.right=float(amp);q.p.phaseRight=float(phase);}
            explained+=c*yc[ch]+s*ys[ch];
        }
        q.quality=explained/std::max(1.e-15,yy[0]+yy[1]);q.p.hz=float(f);q.slope=df;q.decay=d;return q;
    };
    auto best=evaluate(hz,slope,0);
    for(double d:{-80.,-40.,40.,80.}){
        auto q=evaluate(hz,slope,d);if(q.quality>best.quality)best=q;
    }
    for(int pass=0;pass<5;++pass) {
        const double scale=std::pow(.5,pass);
        for(int axis=0;axis<3;++axis) {
            const auto prior=best;
            for(double direction:{-1.,1.}){
                const auto q=evaluate(prior.p.hz+(axis==0?direction*8*scale:0),
                                      prior.slope+(axis==1?direction*1100*scale:0),
                                      prior.decay+(axis==2?direction*45*scale:0));
                if(q.quality>best.quality)best=q;
            }
        }
    }
    if(best.quality<.92 || weight(best.p)<1.e-12f)return {};
    return best;
}
void track(Candidates& candidates, const ModelFrame* prev, std::uint32_t& next, ModelFrame& out) {
    const auto stronger=[](const Candidate& a,const Candidate& b){
        const auto x=weight(a.p)*a.rank*a.rank,y=weight(b.p)*b.rank*b.rank;
        return x==y ? a.p.hz<b.p.hz : x>y;
    };
    const auto keep=std::min(candidates.size(),partialCount);
    std::partial_sort(candidates.begin(),candidates.begin()+keep,candidates.end(),stronger);
    candidates.resize(keep);
    std::array<bool,partialCount> claimed{};
    for(auto c:candidates) {
        auto p=c.p; float best=1; int index=-1;
        if(prev)for(unsigned j=0;j<prev->used;++j) {
            if (claimed[j]) continue;
            const auto& q=prev->partial[j];
            const float distance=std::abs(q.hz-p.hz)/(c.swept?25.f+.07f*p.hz:9.f+.035f*p.hz);
            const float cost=distance+.06f*std::abs(std::log((weight(p)+1.e-12f)/(weight(q)+1.e-12f)));
            if(cost<best){best=cost;index=int(j);}
        }
        if(index<0) {
            p.track=next++;
            if(c.rank<.7f) {p.left*=c.rank;p.right*=c.rank;}
        } else {
            const auto& q=prev->partial[index];claimed[index]=true;p.track=q.track;
            const bool right=p.right>p.left;
            const double advance=(right ? p.phaseRight-q.phaseRight : p.phaseLeft-q.phaseLeft);
            const float average=.5f*(q.hz+p.hz);
            const float correction=float(std::remainder(advance-tau*H*average/rate,tau)*rate/(tau*H));
            if(std::abs(correction)<std::min(9.f,.04f*p.hz))p.hz+=.55f*correction;
        }
        out.partial[out.used++]=p;
    }
    std::sort(out.partial.begin(),out.partial.begin()+out.used,[](auto& a,auto& b){return a.hz<b.hz;});
}

// Explicit oscillator-bank reconstruction is used to measure *what is left*.
// It is not retained as a hidden waveform and is never read by the audio callback.
// Re-anchoring two neighbouring frames through complementary windows keeps
// track births, phase discontinuities and stable sinusoids locally bounded.
void subtractTracked(Audio& residual,const ModelFrame& f,int center,const SweepFit* sweep) {
    const int lo=std::max(-H,-center),hi=std::min(H,residual.frames()-center);
    if(hi<=lo || f.used==0) return;
    std::array<float,2*H> window{};
    for(int t=lo;t<hi;++t)window[t+H]=1.f-std::abs(float(t))/H;
    for(unsigned j=0;j<f.used;++j){
        const auto& p=f.partial[j];
        const double w=tau*p.hz/rate,twice=2*std::cos(w);
        if(sweep && f.used==1) {
            for(int t=lo;t<hi;++t){
                const double seconds=double(t)/rate;
                const double phi=tau*(p.hz*seconds+.5*sweep->slope*seconds*seconds);
                const double gain=window[t+H]*std::exp(sweep->decay*seconds);
                residual.ch[0][center+t]-=float(gain*p.left*std::cos(p.phaseLeft+phi));
                residual.ch[1][center+t]-=float(gain*p.right*std::cos(p.phaseRight+phi));
            }
            continue;
        }
        for(int ch=0;ch<2;++ch) {
            const float amp=ch?p.right:p.left;
            if(amp<1.e-8f)continue;
            const double phase=(ch?p.phaseRight:p.phaseLeft)+w*lo;
            double y=amp*std::cos(phase),last=amp*std::cos(phase-w);
            for(int t=lo;t<hi;++t) {
                residual.ch[ch][center+t]-=window[t+H]*float(y);
                const double ny=twice*y-last;last=y;y=ny;
            }
        }
    }
}

float noteNumber(float hz) {return 69+12*std::log2(hz/440.f);}
void pitch(ModelFrame& f,float noisePower) {
    if(f.rms<1.e-6f){f.pitchClass=PitchClass::silent;return;}
    f.pitchClass=PitchClass::unpitched;
    if(f.used==0)return;
    const double signal=f.rms*f.rms;
    f.voicing=unit(1-noisePower/(signal+1.e-12));
    if(f.voicing<.55)return;
    float total=0,strongest=0;
    for(unsigned j=0;j<f.used;++j){float w=weight(f.partial[j]);total+=w;strongest=std::max(strongest,w);}
    struct Fit{float score=0,frequency=0,coverage=0;};
    Fit best{};
    for(unsigned j=0;j<f.used;++j){
        auto& candidate=f.partial[j];
        if(weight(candidate)<strongest*.012f)continue;
        for(int d=1;d<=3;++d){
            const float f0=candidate.hz/d;
            if(f0<30||f0>4000)continue;
            bool firstThree[3]{}; int matched=0;float fit=0,mass=0,weightedHz=0;
            for(unsigned k=0;k<f.used;++k){
                const auto& p=f.partial[k];float w=weight(p);
                const int harmonic=int(std::lround(p.hz/f0));
                if(harmonic<1||harmonic>60)continue;
                const float err=std::abs(p.hz-harmonic*f0);
                const float tolerance=std::max(2.4f, .013f*p.hz);
                if(err>tolerance*1.6f)continue;
                const float affinity=std::exp(-.65f*err*err/(tolerance*tolerance));
                fit+=w*affinity;
                if(w>strongest*.013f && affinity>.55f) {
                    if(harmonic<=3)firstThree[harmonic-1]=true;
                    ++matched;
                }
                mass+=w*affinity;weightedHz+=w*affinity*p.hz/harmonic;
            }
            if(!firstThree[0]&&(!firstThree[1]||!firstThree[2]||matched<3))continue;
            const float coverage=fit/std::max(total,1.e-18f);
            const float score=coverage*(firstThree[0]?1.f:.89f);
            if(score>best.score)best={score,weightedHz/std::max(mass,1.e-18f),coverage};
        }
    }
    if(best.coverage>=.864f){
        f.f0Hz=best.frequency;f.pitchConfidence=unit(best.score*f.voicing);
        f.pitchClass=PitchClass::monophonic;
    }else if(f.used>=2){
        f.pitchClass=PitchClass::ambiguous; // Chord or inharmonic texture; no invented root.
    }
}

std::vector<ActivityRange> activity(const Audio& a,const Cancel& cancel) {
    std::vector<ActivityRange> ranges;
    // Near digital silence only, not a noise gate for quiet recordings.
    constexpr float threshold=1.e-7f;
    constexpr int gap=144; // Keep ordinary zero crossings inside one active range.
    int first=-1,last=-1;
    for(int i=0;i<a.frames();++i){
        if((i&65535)==0)poll(cancel);
        if(std::max(std::abs(a.ch[0][i]),std::abs(a.ch[1][i]))<=threshold)continue;
        if(last>=0 && i-last>gap){ranges.push_back({first,last+1});first=-1;}
        if(first<0)first=i;
        last=i;
    }
    if(first>=0)ranges.push_back({first,last+1});
    return ranges;
}
std::vector<int> findOnsets(const Audio& a,const Cancel& cancel) {
    constexpr int stride=48;
    std::vector<int> onsets;
    float recent=0, floor=0;
    for(int base=0;base<a.frames();base+=stride) {
        if((base/stride)%256==0)poll(cancel);
        const int hi=std::min(base+stride,a.frames());
        double p=0;float peak=0;
        for(int i=base;i<hi;++i){
            const auto v=std::max(std::abs(a.ch[0][i]),std::abs(a.ch[1][i]));
            peak=std::max(peak,v);p+=v*v;
        }
        const float local=float(std::sqrt(p/(hi-base)));
        if(local>.00015f && local>2.f*std::max(recent,floor*2) &&
           (onsets.empty() || base-onsets.back()>=rate/40)) {
            int at=base;
            while(at+1<hi && std::max(std::abs(a.ch[0][at]),std::abs(a.ch[1][at]))<.12f*peak)++at;
            onsets.push_back(at);
        }
        recent=std::max(local,.96f*recent);
        floor=.992f*floor+.008f*local;
    }
    return onsets;
}
// These short attack-only residuals preserve exact interchannel event cues.
// They are neither full sources nor periodic cycle tables. The same residual
// is removed before the noise bands are measured, so an impulse is not played
// again as a broadband hiss. Tail is complementary to the remaining residual.
void extractAttackAtoms(Audio& r,SourceModel& m,const Cancel& cancel) {
    constexpr int limit=512, length=576, initial=120, lookahead=1152;
    for(std::size_t k=0;k<m.onsets.size() && m.transientAtoms.size()<limit;++k) {
        poll(cancel);
        int start=m.onsets[k];
        int stop=std::min(start+lookahead,r.frames());
        if(k+1<m.onsets.size())stop=std::min(stop,m.onsets[k+1]);
        const int n=std::min(length,stop-start);
        if(n<=0)continue;
        float firstPeak=0,laterPeak=0;double earlyEnergy=0,laterEnergy=0;
        int maximum=0;
        for(int i=0;i<stop-start;++i) {
            const float p=std::max(std::abs(r.ch[0][start+i]),std::abs(r.ch[1][start+i]));
            if(i<initial){
                if(p>firstPeak){firstPeak=p;maximum=i;}
                earlyEnergy+=double(p)*p;
            }else if(i>=length/2){
                laterEnergy+=double(p)*p;laterPeak=std::max(laterPeak,p);
            }
        }
        const float initialRms=float(std::sqrt(earlyEnergy/std::min(initial,n)));
        const float laterRms=float(std::sqrt(laterEnergy/std::max(1,stop-start-length/2)));
        if(firstPeak<.0001f || !(initialRms>1.8f*laterRms || firstPeak>3.0f*laterPeak))
            continue; // stationary/onset of sustained components is handled by oscillators
        TransientAtom atom;
        atom.start=start;atom.peakOffset=maximum;atom.pcm.resize(n);
        for(int j=0;j<n;++j) {
            // If the whole source ends during the atom, there's no next
            // residual to join. Otherwise taper the final half with a cosine.
            const float x=n<=1?0.f:float(j)/float(n-1);
            const float g=(x<.5f||(stop==r.frames()&&start+n==stop))?1.f:
                float(.5+.5*std::cos(std::numbers::pi*(2*x-1)));
            for(int ch=0;ch<2;++ch){
                auto& y=r.ch[ch][start+j];
                atom.pcm[j][ch]=y*g;y-=atom.pcm[j][ch];
            }
        }
        m.transientAtoms.push_back(std::move(atom));
    }
}
void dynamics(const Audio& a,int center,ModelFrame& f) {
    const int lo=std::max(0,center-H/2),hi=std::min(a.frames(),center+H/2);
    double l=0,r=0,dot=0;
    for(int i=lo;i<hi;++i){
        const double x=a.ch[0][i],y=a.ch[1][i];
        l+=x*x;r+=y*y;dot+=x*y;
    }
    f.rms=float(std::sqrt((l+r)/(2*std::max(1,hi-lo))));
    f.stereoCorrelation=float(std::clamp(dot/std::sqrt(std::max(1.e-24,l*r)),-1.,1.));
}
void root(SourceModel& m) {
    // Vote by actual note, not pitch class: octave errors in mapping matter.
    // Normalize by active time so a single voiced patch doesn't label a loop.
    std::array<double,128> histogram{};double tonal=0;
    int active=0,confident=0;
    for(const auto& f:m.frames) {
        if(f.pitchClass==PitchClass::silent)continue;
        ++active;
        if(f.pitchClass!=PitchClass::monophonic||f.pitchConfidence<.6f)continue;
        const double note=noteNumber(f.f0Hz);
        const int nearest=int(std::lround(note));
        if(nearest<0||nearest>127)continue;
        const double tuning=std::abs(note-nearest);
        const double w=f.pitchConfidence*std::min(1.0, std::sqrt(f.rms)*3.);
        histogram[nearest]+=w*(1.-.4*tuning);
        tonal+=w;++confident;
    }
    auto best=std::max_element(histogram.begin(),histogram.end());
    if(active==0||tonal<1.e-6)return;
    const auto dominance=*best/tonal;
    const auto coverage=double(confident)/active;
    m.rootConfidence=unit(coverage*dominance);
    if(confident>=3 && coverage>=.66 && dominance>=.68)
        m.detectedRoot=int(best-histogram.begin());
}
std::array<unsigned,K> bandMap() {
    std::array<unsigned,K> table{};
    unsigned band=0;
    for(int k=0;k<K;++k){
        while(band+1<bandCount && hzAt(k,1)>=noiseBandEdge(band+1))++band;
        table[k]=band;
    }
    return table;
}
float residualBands(const Spectrum& s,const std::array<unsigned,K>& band,ModelFrame& f) {
    std::array<double,bandCount> l{},r{},cross{};
    const double scale=1./(N*std::max(1.f,s.sumWindowSquared));
    for(int k=0;k<K;++k){
        const auto j=band[k];
        double w=((k==0||k==K-1)?1.:2.)*scale;
        auto x=s.ch[0][k], y=s.ch[1][k];
        l[j]+=w*std::norm(x);r[j]+=w*std::norm(y);
        cross[j]+=w*(double(x.real())*y.real()+double(x.imag())*y.imag());
    }
    double p=0;
    for(unsigned j=0;j<bandCount;++j){
        f.noiseLeft[j]=float(std::sqrt(l[j]));f.noiseRight[j]=float(std::sqrt(r[j]));
        f.noiseCorrelation[j]=float(std::clamp(cross[j]/std::sqrt(std::max(1.e-30,l[j]*r[j])),-1.,1.));
        p+=l[j]+r[j];
    }
    return float(.5*p);
}

// Broadband excitation erases phase even where the *residual* has stable formants or
// closely spaced partials. Retain up to 80 prominent complex bins below 7 kHz per
// window. The unselected remainder is still modeled by transported stochastic bands.
// A sparse spectral model, not a bypass: source tones and direct attacks have already
// been subtracted, and diffuse high-frequency content never enters this layer.
void extractRidges(Audio& residual, SourceModel& m, const tf::Fourier& fft, const Cancel& cancel){
    Audio carried;
    for(auto& ch:carried.ch)ch.resize(residual.frames());
    tf::Packed z{}; tf::Channels ch{}; tf::Row mag(K);
    constexpr int top=80, last=7000*N/rate, halo=12;
    std::array<std::pair<float,int>,last> score{};
    std::array<float,K> mask{},prefix{};
    for(int center=-N/2+tf::hop;center<residual.frames()+N/2;center+=tf::hop){
        poll(cancel);fft.transform(residual,center,z,ch,mag);
        prefix[0]=mag[0];for(int k=1;k<K;++k)prefix[k]=prefix[k-1]+mag[k];
        for(int k=1;k<=last;++k){
            const int a=std::max(0,k-halo),b=k+halo;
            const float floor=(prefix[b]-(a?prefix[a-1]:0))/(b-a+1);
            // Reject shallow random peaks, retain each significant ridge and its phase.
            const float prominence=std::clamp((mag[k]/(floor+1e-8f)-1.15f)*.9f,0.f,1.f);
            score[k-1]={prominence*mag[k],k};
        }
        std::partial_sort(score.begin(),score.begin()+top,score.end(),std::greater<>());
        mask.fill(0);
        for(int i=0;i<top && score[i].first>1e-5f;++i){
            const int k=score[i].second; const float gain=score[i].first/(mag[k]+1e-10f);
            for(int d=-2;d<=2;++d){int j=k+d;if(j>=1&&j<=last)
                mask[j]=std::max(mask[j],gain*(1-.18f*std::abs(d)));}
        }
        for(int k=0;k<K;++k){ch[0][k]*=mask[k];ch[1][k]*=mask[k];}
        fft.add(carried,center,ch,z);
    }
    float peak=0; for(int j=0;j<residual.frames();++j){if(!(j&65535))poll(cancel);
        for(int c=0;c<2;++c)peak=std::max(peak,std::abs(carried.ch[c][j]));}
    if(peak < 1e-6f)return;
    auto ridges=std::make_shared<ResidualRidges>(); ridges->scale=peak;
    constexpr int stride=ResidualRidges::decimation;
    ridges->samples.resize((residual.frames()+stride-1)/stride);
    for(int j=0;j<residual.frames();++j){ if(!(j&65535))poll(cancel);
        for(int c=0;c<2;++c){ const float x=carried.ch[c][j];residual.ch[c][j]-=x;
            if(j%stride==0)ridges->samples[j/stride][c]=std::int8_t(std::lround(127*std::cbrt(x/peak)));}}
    for(size_t j=0;j<m.frames.size();++j){ const int center=int(j)*H;
        const int lo=std::max(0,center-H),hi=std::min(residual.frames(),center+H);
        double energy=0,weight=0;for(int k=lo;k<hi;++k){float w=1-float(std::abs(k-center))/H;
            float l=carried.ch[0][k],r=carried.ch[1][k];energy+=w*(l*l+r*r);weight+=w;}
        m.frames[j].ridgeRms=weight>0 ? float(std::sqrt(.5*energy/weight)):0.f;
    }
    m.ridges=std::move(ridges);
}

} // namespace

ModelPtr analyze(const Audio& input,const Cancel& cancel) {
    poll(cancel);
    const auto size=input.ch[0].size();
    if(size==0 || size!=input.ch[1].size() || size>std::size_t(rate)*maxSeconds)
        throw std::invalid_argument("Invalid instrument source length");
    for(std::size_t i=0;i<size;++i){
        if((i&65535)==0)poll(cancel);
        if(!(std::abs(input.ch[0][i])<=16.f) || !(std::abs(input.ch[1][i])<=16.f))
            throw std::invalid_argument("Invalid instrument sample level");
    }
    auto out=std::make_shared<SourceModel>();
    out->sampleCount=input.frames();out->hop=H;out->sampleRate=rate;
    out->onsets=findOnsets(input,cancel);
    out->activeRanges=activity(input,cancel);out->activityKnown=true;
    const auto centers=1+(out->sampleCount-1+H-1)/H;
    out->frames.resize(centers);
    tf::Fourier fft;
    Spectrum spectrum;
    Candidates candidates;candidates.reserve(128);
    std::uint32_t next=1;
    Audio residual=input; // One bounded worker scratch; never retain source PCM in the model.
    std::size_t event=0,region=0;
    for(int i=0;i<centers;++i){
        poll(cancel);
        const int center=i*H;
        auto& f=out->frames[i];dynamics(input,center,f);
        while(event<out->onsets.size() && out->onsets[event]<center-H/2)++event;
        if(event<out->onsets.size() && out->onsets[event]<center+H/2)f.onset=1;
        if(f.rms<1.e-7f)continue;
        candidates.clear();
        spectrum.read(fft,input,center,1);gather(spectrum,1,candidates);
        spectrum.read(fft,input,center,2);gather(spectrum,2,candidates);
        spectrum.read(fft,input,center,4);gather(spectrum,4,candidates);
        // The narrowest new path triggers only when the spectral model
        // misses most source energy and a local low-frequency trajectory
        // can be proved by the physical signal itself.
        double candidatePower=0;
        for(const auto& c:candidates)candidatePower+=.25*weight(c.p);
        SweepFit swept;
        while(region<out->activeRanges.size() && out->activeRanges[region].end<=center-H/2)++region;
        if(candidatePower<.65*f.rms*f.rms && region<out->activeRanges.size()){
            const auto bounds=out->activeRanges[region];
            const int lo=std::max(center-864,bounds.begin),hi=std::min(center+864,bounds.end);
            swept=fitSweep(input,center,lo,hi);
            if(swept.quality>0){candidates.clear();candidates.push_back({swept.p,1,true});}
        }
        track(candidates,i?&out->frames[i-1]:nullptr,next,f);
        subtractTracked(residual,f,center,swept.quality>0?&swept:nullptr);
    }
    // The pair renderer gates these measured digital-silence spans. Do
    // not model negative oscillator predictions outside active support as
    // new noise. Keep the actual silent input residual there.
    int first=0;
    for(const auto& active:out->activeRanges) {
        for(int ch=0;ch<2;++ch)
            std::copy(input.ch[ch].begin()+first,input.ch[ch].begin()+active.begin,residual.ch[ch].begin()+first);
        first=active.end;
    }
    for(int ch=0;ch<2;++ch)
        std::copy(input.ch[ch].begin()+first,input.ch[ch].end(),residual.ch[ch].begin()+first);
    extractAttackAtoms(residual,*out,cancel);
    const auto band=bandMap();
    for(int i=0;i<centers;++i){
        poll(cancel);
        auto& f=out->frames[i];
        spectrum.read(fft,residual,i*H,1);
        pitch(f,residualBands(spectrum,band,f));
    }
    // Estimate pitch from the complete measured residual, not the quieter diffuse
    // remainder (otherwise a chord might silently become an "identified" root).
    root(*out);
    extractRidges(residual,*out,fft,cancel);
    if(out->ridges) for(int i=0;i<centers;++i){ poll(cancel);
        spectrum.read(fft,residual,i*H,1);residualBands(spectrum,band,out->frames[i]);
    }
    return out;
}
} // namespace morph::instrument
