#include "morph-dsp.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace morph {
namespace {
constexpr int N = dsp::fftSize, H = dsp::hopSize, K = N / 2 + 1;
constexpr float pi = std::numbers::pi_v<float>;
constexpr float dryFloor = 3.16227766e-6f;   // -110 dBFS
constexpr float knee = 0.94f;
constexpr float safeFFTInput = 1.e12f; // bound float FFT power, even for pathological float PCM
using Complex = std::complex<float>;
using Spectrum = std::array<Complex,N>;
using Bins = std::array<float,K>;

void stopIfCancelled(const Cancel& cancel) {
    if (cancel && cancel()) throw std::runtime_error("Processing cancelled.");
}
void checkLength(int n) {
    if (n <= 0 || n > rate * maxSeconds)
        throw std::runtime_error("Invalid source length. Use a non-empty source within the duration limit.");
}
void checkStretch(int from, int to) {
    if (std::max(from,to) > static_cast<int64_t>(std::min(from,to))*4)
        throw std::runtime_error("Stretch supports durations within 4:1. Select Loop or choose samples closer in length.");
}
Audio zeros(int n) {
    Audio a;
    for (auto& ch : a.ch) ch.resize(static_cast<size_t>(n));
    return a;
}
struct Levels { double rms = 0.0; float peak = 0; };
Levels inspect(const Audio& a, const Cancel& cancel) {
    if (a.ch[0].size() != a.ch[1].size() || a.ch[0].size() > size_t(rate * maxSeconds))
        throw std::runtime_error("Invalid stereo buffer or source duration.");
    checkLength(a.frames());
    Levels l;
    double sum = 0.0;
    for (const auto& ch : a.ch) for (size_t i = 0; i < ch.size(); ++i) {
        if ((i & 8191u) == 0) stopIfCancelled(cancel);
        const float x = ch[i];
        if (!std::isfinite(x)) throw std::runtime_error("Source contains non-finite audio samples.");
        l.peak = std::max(l.peak, std::abs(x));
        sum += static_cast<double>(x)*x;
    }
    l.rms = std::sqrt(sum / (2.0*a.frames()));
    return l;
}

// Normalized stereo correlation of the previous grain's tail and a candidate head.
// Channel energies are summed, not mixed to mono; antiphase stereo remains searchable.
double correlation(const Audio& src, int tail, int cand, int hop) {
    double ab = 0.0, aa = 0.0, bb = 0.0;
    const int stride = std::max(1, hop/64);
    for (int i = 0; i < hop; i += stride) for (const auto& ch : src.ch) {
        const double a = ch[static_cast<size_t>(tail+i)], b = ch[static_cast<size_t>(cand+i)];
        ab += a*b; aa += a*a; bb += b*b;
    }
    return ab / std::sqrt(aa*bb + 1.0e-30);
}

// One complex transform encodes two real channels. All gains are real and mirror-symmetric.
struct Plan {
    std::array<int,N> rev{};
    std::array<float,N> window{};
    std::array<Complex,N/2> twiddle{};
    std::array<int,K> lo{}, hi{};
    Plan() {
        for (int i=0; i<N; ++i) {
            unsigned r=0, b=unsigned(i);
            for (int j=N; j>1; j>>=1) { r=(r<<1)|(b&1u); b>>=1; }
            rev[i]=int(r);
            window[i]=std::sin(pi*(float(i)+.5f)/N);
        }
        for (int i=0; i<N/2; ++i)
            twiddle[i]=std::polar(1.0f,-2.f*pi*float(i)/N);
        for (int k=0; k<K; ++k) {
            const int half=std::max(2, int(std::round(k*.135f)));
            lo[k]=std::max(0,k-half); hi[k]=std::min(K,k+half+1);
        }
    }
    void fft(Spectrum& x, bool inverse) const noexcept {
        for (int i=0;i<N;++i) if(i<rev[i]) std::swap(x[i],x[rev[i]]);
        for(int len=2;len<=N;len*=2) {
            int half=len/2, step=N/len;
            for(int offset=0;offset<N;offset+=len) for(int j=0;j<half;++j) {
                const auto t=twiddle[j*step];
                const auto even=x[offset+j], odd=x[offset+j+half]*(inverse?std::conj(t):t);
                x[offset+j]=even+odd; x[offset+j+half]=even-odd;
            }
        }
        if (inverse) for(auto& z:x) z*=1.f/N;
    }
};
const Plan& plan() { static const Plan p; return p; }

float peakGuard(float sample, float original) {
    // Don't shave an unaffected within-range primary peak merely because Morph is on.
    const float threshold=std::clamp(std::abs(original),knee,.99999f);
    if (std::abs(sample) <= threshold) return std::abs(sample)<1.e-30f?0.f:sample;
    const float over=std::abs(sample)-threshold, width=1.f-threshold;
    return std::copysign(threshold + width*(over/(width+over)),sample);
}
struct Frame {
    Spectrum z{};
    std::array<double,K+1> power{};
    double rms{};
    void read(const Audio& data, int offset, const Plan& p) {
        double energy=0;
        for(int j=0; j<N; ++j) {
            const int i=offset+j;
            const auto v=(i>=0 && i<data.frames()) ? Complex(data.ch[0][i],data.ch[1][i]) : Complex{};
            z[j]=v*p.window[j]; energy+=std::norm(z[j]);
        }
        rms=std::sqrt(energy/N); // window-squared sum N/2, two channels
        p.fft(z,false);
        power[0]=0;
        for(int k=0;k<K;++k) {
            const int mirror=(N-k)%N;
            const double bin=.5*(std::norm(z[k])+std::norm(z[mirror]));
            power[k+1]=power[k]+bin;
        }
    }
};

constexpr float spectralLimit = 1.38155106f; // +/-12 dB
constexpr float dynamicsLimit = 0.46051702f; // +/-4 dB
std::shared_ptr<const Audio> direction(const Audio& primary, const Audio& secondary,
                                      const Levels& pLevel,const Levels& sLevel,
                                      float amt, Timing timing,const Cancel& cancel) {
    stopIfCancelled(cancel);
    if(amt==0.f || sLevel.peak <= dryFloor || pLevel.peak <= dryFloor)
        return std::make_shared<Audio>(primary);
    const int n=primary.frames();
    Audio aligned;
    const Audio* guide=&secondary;
    if(n!=secondary.frames()) {
        aligned=dsp::alignSecondary(secondary,n,timing,cancel); guide=&aligned;
    }
    auto output=std::make_shared<Audio>(zeros(n));
    const auto& p=plan();
    Frame x,y;
    Bins prevMagnitude{}, smoothed{};
    for(int pos=H-N; pos<n; pos+=H) {
        stopIfCancelled(cancel);
        x.read(primary,pos,p); y.read(*guide,pos,p);
        const double eX=x.power.back(), eY=y.power.back();
        double flux=0, magnitude=0;
        for(int k=0;k<K;++k) {
            const float m=float(std::sqrt(std::max(0.,x.power[k+1]-x.power[k])));
            flux+=std::max(0.f,m-prevMagnitude[k]); magnitude+=m; prevMagnitude[k]=m;
        }
        const float transient=std::clamp(float(flux/(magnitude+1.e-20)-.06)*2.5f,0.f,1.f);
        // Keep quieter guide passages from exploding; gentle relative-dynamics transfer
        // is separate from energy-normalized spectral shape.
        const float activity=std::clamp(float((std::min(x.rms,y.rms)-dryFloor)/(3*dryFloor)),0.f,1.f);
        const float strength=amt*activity*(1.f-.78f*transient);
        const float dynamic=std::clamp(.27f*float(std::log((y.rms/(sLevel.rms+1.e-12)+.04)/
                                                          (x.rms/(pLevel.rms+1.e-12)+.04))),
                                       -dynamicsLimit,dynamicsLimit);
        for(int k=0;k<K;++k) {
            const int lo=p.lo[k], hi=p.hi[k];
            const double primaryShape=(x.power[hi]-x.power[lo])/((eX+1.e-24)*(hi-lo));
            const double guideShape=(y.power[hi]-y.power[lo])/((eY+1.e-24)*(hi-lo));
            constexpr double floor=1.e-6; // relative per-bin power floor
            const float colour=std::clamp(.5f*float(std::log((guideShape+floor)/(primaryShape+floor))),
                                          -spectralLimit,spectralLimit);
            const float desired=colour+dynamic;
            smoothed[k]+=.48f*(desired-smoothed[k]);
            // DC remains primary, ease transfer into audible bass. Only the original
            // primary's bin is ever synthesized: never inject secondary samples or phase.
            const float gain=std::exp(strength*smoothed[k]*std::min(1.f,k*.5f));
            x.z[k]*=gain;
            if(k!=0 && k!=N/2) x.z[N-k]*=gain;
        }
        p.fft(x.z,true);
        const int first=std::max(0,-pos), last=std::min(N,n-pos);
        for(int j=first;j<last;++j) {
            const float w=.5f*p.window[j]; // four shifted sine windows sum to 2 in squared amplitude
            output->ch[0][pos+j]+=w*x.z[j].real();
            output->ch[1][pos+j]+=w*x.z[j].imag();
        }
    }
    for (int c=0;c<2;++c) for(size_t i=0;i<output->ch[c].size();++i) {
        if((i&8191u)==0) stopIfCancelled(cancel);
        output->ch[c][i]=peakGuard(output->ch[c][i],primary.ch[c][i]);
    }
    return output;
}
} // namespace

Audio dsp::alignSecondary(const Audio& source, int targetFrames, Timing timing, const Cancel& cancel) {
    const int n=source.frames();
    checkLength(n); checkLength(targetFrames);
    stopIfCancelled(cancel);
    if (n == targetFrames) return source;
    if (timing==Timing::stretch) checkStretch(n,targetFrames);
    Audio out=zeros(targetFrames);
    if(timing==Timing::loop) {
        const int fade=std::min(loopFade,n/4), period=n-fade;
        for(int i=0;i<targetFrames;++i) {
            if ((i&4095)==0) stopIfCancelled(cancel);
            int k=i<n?i:fade+(i-n)%period;
            bool seam=targetFrames>n && fade>1 && k>=period;
            float a=0;
            if (seam) { float t=float(k-period)/float(fade-1); a=t*t*(3.f-2.f*t); }
            for(int c=0;c<2;++c) {
                const auto& ch=source.ch[c];
                out.ch[c][i]=seam?std::lerp(ch[k],ch[k-period],a):ch[k];
            }
        }
        return out;
    }
    // WSOLA: fixed-time source grains, successive analysis positions anchored to
    // unwarped time; do not integrate correlation offsets into the tempo ratio.
    int grain=1024;
    while(grain>2 && grain>std::min(n,targetFrames)) grain/=2;
    if(n==1 || targetFrames==1) {
        for(int c=0;c<2;++c) std::fill(out.ch[c].begin(),out.ch[c].end(),source.ch[c][0]);
        return out;
    }
    const int hop=grain/2, radius=std::min(216,hop/2);
    int prev=0;
    std::copy_n(source.ch[0].begin(),grain,out.ch[0].begin());
    std::copy_n(source.ch[1].begin(),grain,out.ch[1].begin());
    for(int dest=hop;dest<targetFrames;dest+=hop) {
        stopIfCancelled(cancel);
        const int nominal=std::clamp(int(std::lround(double(dest)*n/targetFrames)),0,n-grain);
        const int lo=std::max(0,nominal-radius), hi=std::min(n-grain,nominal+radius);
        int start=nominal;
        auto score=[&](int at) {
            return correlation(source,prev+hop,at,hop)-.004*double(std::abs(at-nominal))/std::max(1,radius);
        };
        double best=score(nominal);
        const int stride=std::max(1,std::min(6,radius/8));
        for(int s=lo;s<=hi;s+=stride) {
            double q=score(s); if(q>best) { best=q; start=s; }
        }
        int refined=start;
        for(int s=std::max(lo,start-stride+1);s<=std::min(hi,start+stride-1);++s) {
            double q=score(s); if(q>best) { best=q; refined=s; }
        }
        start=refined;
        for(int j=0; j<std::min(grain,targetFrames-dest); ++j) {
            float t=std::min(1.f,float(j)/std::max(1,hop-1));
            const float a=t*t*(3.f-2.f*t);
            for(int c=0;c<2;++c) {
                auto& v=out.ch[c][dest+j]; const float s=source.ch[c][start+j];
                v=j<hop ? std::lerp(v,s,a) : s;
            }
        }
        prev=start;
    }
    return out;
}

Pair render(const Audio& a,const Audio& b,float amount,Timing timing,const Cancel& cancel) {
    stopIfCancelled(cancel);
    if(!std::isfinite(amount) || amount<0 || amount>1)
        throw std::runtime_error("Morph amount must be between 0 and 100%.");
    auto la=inspect(a,cancel), lb=inspect(b,cancel);
    if(amount>0.f && std::max(la.peak,lb.peak)>safeFFTInput)
        throw std::runtime_error("Source level exceeds the safe processing range. Lower the source level before importing.");
    // At 0% both primaries pass through unchanged; nothing needs time alignment.
    if(amount>0.f && timing==Timing::stretch) checkStretch(a.frames(),b.frames());
    auto ab=direction(a,b,la,lb,amount,timing,cancel);
    auto ba=direction(b,a,lb,la,amount,timing,cancel);
    stopIfCancelled(cancel);
    return {std::move(ab),std::move(ba)};
}
} // namespace morph
