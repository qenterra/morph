#include "contract.h"
#include <algorithm>
#include <atomic>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace morph::instrument {
namespace {
constexpr int N = static_cast<int>(partialCount), B = static_cast<int>(bandCount), Q = 64;
constexpr float tau = 2 * std::numbers::pi_v<float>, eps = 1.e-8f;
using LaneMap = std::array<std::int8_t, N>;
float blend(float a, float b, float t) noexcept { return t <= 0 ? a : t >= 1 ? b : (1.f - t) * a + t * b; }
float unit(float a) noexcept { return std::isfinite(a) ? std::clamp(a, 0.f, 1.f) : 0.f; }
float angle(float a, float b, float t) noexcept {
    return t <= 0 ? a : t >= 1 ? b : a + t * std::remainder(b - a, tau);
}
float magnitude(const Partial& p) noexcept { return std::sqrt(.5f * (p.left * p.left + p.right * p.right)); }
bool valid(const SourceModel* m) noexcept {
    return m && m->sampleCount > 0 && m->sampleRate > 0 && m->hop > 0 && !m->frames.empty();
}
void check(const Cancel& c) {
    if (c && c())
        throw std::runtime_error("Cancelled");
}
struct Descriptor {
    double weight = 0, logHz = 0, peak = 0;
    std::array<double, 8> activity{};
};
struct FrameSummary {
    float tonal = 0, noise = 0, level = 0, body = 0;
    float pan = .78539816f, corr = 1;
};
struct AttackShape {
    float energy = 0, pan = 0, sign = 1;
};
struct SourceShape {
    std::vector<AttackShape> impulses;
    std::vector<LaneMap> lanes;
    std::vector<std::array<float, N>> corrections;
    std::vector<FrameSummary> summary;
    std::array<Descriptor, N> descriptors{};
    // Actual decoded coherent-residual RMS on a dense source-local lattice.
    // Measured once off the audio thread, before pairing/warping.
    static constexpr int ridgeSupportStride=16;
    std::vector<float> ridgeSupport;
    float ridgeSupportMax=0;
    double registerHz = 0;
    bool anyNoise = false, byRole = false, singleDecay = false;
    float decayPeak=0;
    double roleScale = 1;
};
FrameSummary summarize(const ModelFrame& f) noexcept {
    double t = 0, n = 0;
    for (unsigned i = 0; i < std::min<unsigned>(f.used, N); ++i) {
        auto& p = f.partial[i];
        t += .25 * (p.left * p.left + p.right * p.right);
    }
    for (int k = 0; k < B; ++k)
        n += .5 * (f.noiseLeft[k] * f.noiseLeft[k] + f.noiseRight[k] * f.noiseRight[k]);
    n+=double(f.ridgeRms)*f.ridgeRms;
    FrameSummary r{float(std::sqrt(t)), float(std::sqrt(n)), float(std::sqrt(n + t)), 0};
    r.body = r.level;
    double left=0,right=0;
    for(unsigned i=0;i<f.used;++i){const auto& p=f.partial[i];left+=p.left*p.left*.5;right+=p.right*p.right*.5;}
    for(int k=0;k<B;++k){left+=f.noiseLeft[k]*f.noiseLeft[k];right+=f.noiseRight[k]*f.noiseRight[k];}
    if(left+right>1e-14){r.pan=float(std::atan2(std::sqrt(right),std::sqrt(left)));
                          r.corr=std::min(left,right)<1e-7*std::max(left,right)?1.f:f.stereoCorrelation;}
    return r;
}
// Colour each time-varying track graph with a bounded bank of oscillator lanes. Track numbers
// are source-local, can exceed the lane count and are never array indices. An occupied lane
// follows its track across pitch crossings; re-used empty lanes prefer neighbouring register.
// Keep lane identity meaningful across silences. With a trusted root the coordinate is
// harmonic role (1st, 2nd, 3rd...). Without one it is local register: no invented F0.
// The ordered minimum-cost projection never clones/reorders the source peaks. Strong
// continuing tracks retain their lanes; only births compete for the remaining anchors.
void assignRoles(const ModelFrame& f, LaneMap& row, std::array<std::uint32_t,N>& ids,
                 float roleScale) {
    constexpr std::array<float,N> centres{.25f,.354f,.5f,.63f,.75f,.88f,1,1.125f,1.25f,1.5f,
        1.75f,2,2.25f,2.5f,2.75f,3,3.5f,4,4.5f,5,6,7,8,9,10,11,12,14,16,18,20,24,28,32,40,48,64,80,100,128};
    static const auto anchors=[](auto c){ for(auto& x:c)x=std::log2(x); return c; }(centres);
    std::array<std::array<unsigned char,N+1>,N+1> pick{};
    std::array<double,N+1> prev{}, next{};
    row.fill(-1);
    const int count=std::min<int>(f.used,N);
    float loud=eps;
    for(int j=0;j<count;++j) loud=std::max(loud,magnitude(f.partial[j]));
    // Existing tracks own their lanes, including true crossings. Re-ranking
    // all partials every 10 ms forced the entire bank to jump one slot when a
    // weak low partial appeared in a dense chord. Only assign *new* tracks.
    std::array<int,N> incoming{}, available{}; int births=0,free=0;
    for(int j=0;j<count;++j){
        const auto id=f.partial[j].track;int old=-1;
        if(id)for(int k=0;k<N;++k)if(row[k]<0 && ids[k]==id){old=k;break;}
        if(old>=0)row[old]=std::int8_t(j);else incoming[births++]=j;
    }
    for(int k=0;k<N;++k)if(row[k]<0)available[free++]=k;
    for(int j=0;j<births;++j){
        const auto& p=f.partial[incoming[j]];
        const float at=std::log2(std::max(eps,p.hz*roleScale/110.f));
        const double wt=.2+std::sqrt(magnitude(p)/loud);
        next.fill(1e30);
        for(int k=j+1;k<=free;++k){
            const double delta=at-anchors[available[k-1]];
            const double cost=prev[k-1]+wt*delta*delta;
            const bool take=cost<next[k-1];
            next[k]=take?cost:next[k-1];pick[j+1][k]=take;
        }
        prev=next;
    }
    for(int j=births,k=free;j>0&&k>0;--k) if(pick[j][k]){
        const int lane=available[k-1],peak=incoming[j-1];
        row[lane]=std::int8_t(peak);ids[lane]=f.partial[peak].track;--j;
    }
}
void describeRidgeSupport(const SourceModel& m,SourceShape& shape,const Cancel& cancel) {
    if(!m.ridges||m.ridges->samples.empty())return;
    const auto& pcm=m.ridges->samples;
    const int n=int(pcm.size()), hop=SourceShape::ridgeSupportStride;
    // 8 ms centered support, always wide enough to enclose the 32-tap FIR.
    const int radius=std::max(32,int(.004*m.sampleRate/ResidualRidges::decimation));
    shape.ridgeSupport.resize(1+(n+hop-1)/hop);
    auto energy=[&](int i){
        const auto q=pcm[size_t(i)];
        const double l=ResidualRidges::decode(q[0]),r=ResidualRidges::decode(q[1]);
        return .5*(l*l+r*r);
    };
    double sum=0;int lo=0,hi=0;
    for(size_t k=0;k<shape.ridgeSupport.size();++k){
        if((k&1023)==0)check(cancel);
        const int center=int(k)*hop;
        const int start=std::min(n,std::max(0,center-radius)),end=std::min(n,center+radius+1);
        while(hi<end)sum+=energy(hi++);
        while(lo<start)sum-=energy(lo++);
        const float rms=end>start?float(std::sqrt(std::max(0.,sum)/double(end-start))):0.f;
        shape.ridgeSupport[k]=rms;shape.ridgeSupportMax=std::max(shape.ridgeSupportMax,rms);
    }
}
float decodedSupport(const SourceShape& s,double sourceSample) noexcept {
    if(s.ridgeSupport.empty()||!std::isfinite(sourceSample))return 0;
    // The FIR phase rounds to the nearest tap; even a tiny negative read can
    // land at sample zero. Its normalization must still use that edge's energy.
    const double x=std::clamp(sourceSample/(ResidualRidges::decimation*SourceShape::ridgeSupportStride),
                              0.,double(s.ridgeSupport.size()-1));
    const auto i=size_t(x),j=std::min(i+1,s.ridgeSupport.size()-1);
    return blend(s.ridgeSupport[i],s.ridgeSupport[j],float(x-i));
}
SourceShape describe(const SourceModel& m, const Cancel& cancel) {
    SourceShape s;
    describeRidgeSupport(m,s,cancel);
    for (const auto& atom : m.transientAtoms) {
        check(cancel);
        double el = 0, er = 0;
        float hottest = 0;
        for (auto sample : atom.pcm) {
            el += double(sample[0]) * sample[0];
            er += double(sample[1]) * sample[1];
            for (float value : sample)
                if (std::abs(value) > std::abs(hottest))
                    hottest = value;
        }
        // Per-event norm preserves strength for a narrow impulse as well as a wider hit.
        s.impulses.push_back({float(std::sqrt(el + er)), float(std::atan2(std::sqrt(er), std::sqrt(el))),
                              std::copysign(1.f, hottest)});
    }
    s.byRole=m.activityKnown;
    if(m.detectedRoot>=0 && m.rootConfidence>=.55f)
        s.roleScale=110./(440.*std::exp2((m.detectedRoot-69)/12.));
    s.lanes.resize(m.frames.size());
    s.summary.resize(m.frames.size());
    std::array<std::uint32_t, N> ids{};
    std::array<float, N> lastHz{};
    for (std::size_t i = 0; i < m.frames.size(); ++i) {
        if ((i & 63) == 0)
            check(cancel);
        auto& f = m.frames[i];
        auto& row = s.lanes[i];
        row.fill(-1);
        std::array<bool, N> taken{};
        const int count = std::min<int>(f.used, N);
        if(s.byRole){
            const bool voiced=m.detectedRoot>=0 && m.rootConfidence>=.55f &&
                f.pitchClass==PitchClass::monophonic && f.pitchConfidence>=.60f && f.f0Hz>0;
            assignRoles(f,row,ids,voiced?110.f/f.f0Hz:float(s.roleScale));
        } else {
        for (int j = 0; j < count; ++j) {
            const auto& p = f.partial[j];
            if (!p.track || !(p.hz > 0))
                continue;
            for (int q = 0; q < N; ++q)
                if (ids[q] == p.track && row[q] < 0) {
                    row[q] = std::int8_t(j);
                    taken[j] = true;
                    break;
                }
        }
        for (int j = 0; j < count; ++j)
            if (!taken[j] && f.partial[j].hz > 0) {
                int best = -1;
                float minCost = 1.e20f;
                for (int q = 0; q < N; ++q)
                    if (row[q] < 0) {
                        const float d =
                            lastHz[q] > 0 ? std::abs(std::log2(lastHz[q] / f.partial[j].hz)) : 0.8f;
                        if (d < minCost) {
                            best = q;
                            minCost = d;
                        }
                    }
                if (best >= 0)
                    row[best] = std::int8_t(j);
            }
        }
        for (int q = 0; q < N; ++q)
            if (row[q] >= 0) {
                const auto& p = f.partial[row[q]];
                ids[q] = p.track;
                lastHz[q] = p.hz;
                auto& d = s.descriptors[q];
                const double w = magnitude(p);
                d.weight += w;
                d.logHz += w * std::log2(p.hz);
                d.peak = std::max(d.peak, w);
                d.activity[std::min<std::size_t>(7, 8 * i / m.frames.size())] += w;
            }
        s.summary[i] = summarize(f);
        // Derive the coherent layer's own image, not the original recording's
        // image: a centered partial may coexist with a hard-panned residual.
        if(m.ridges&&f.ridgeRms>eps){
            const auto& pcm=m.ridges->samples;const int step=ResidualRidges::decimation,center=int(i)*m.hop/step;
            const int a=std::max(0,center-m.hop/step),b=std::min(int(pcm.size()),center+m.hop/step);
            double ll=0,rr=0,lr=0;for(int j=a;j<b;++j){
                const float l=ResidualRidges::decode(pcm[j][0]),r=ResidualRidges::decode(pcm[j][1]);
                const float w=1-float(std::abs(j-center))*step/m.hop;
                ll+=w*l*l;rr+=w*r*r;lr+=w*l*r;
            }
            if(ll+rr>1e-14){s.summary[i].pan=float(std::atan2(std::sqrt(rr),std::sqrt(ll)));
                s.summary[i].corr=std::min(ll,rr)<1e-7*std::max(ll,rr)?1.f:float(std::clamp(lr/std::sqrt(ll*rr),-1.,1.));}
        }
        s.anyNoise |= s.summary[i].noise > 0;
    }
    // Estimate phase-coherent frequency correction at frame centers. A correction
    // formerly belonged to the following frame interval, which made it jump when a
    // time warp moved a cursor a tiny fraction to the other side of a frame edge.
    // The local average of adjacent measured slopes has a single value at each
    // center and is continuously interpolated across that edge at playback.
    s.corrections.resize(m.frames.size());
    const float dt = float(m.hop) / m.sampleRate;
    auto slope = [&](size_t i, int lane) -> std::optional<float> {
        const int x = s.lanes[i][lane], y = s.lanes[i + 1][lane];
        if (x < 0 || y < 0)
            return {};
        const auto& a = m.frames[i].partial[x];
        const auto& b = m.frames[i + 1].partial[y];
        if (a.track != b.track || (a.left >= eps) != (b.left >= eps))
            return {};
        const float phA = a.left >= eps ? a.phaseLeft : a.phaseRight,
                    phB = b.left >= eps ? b.phaseLeft : b.phaseRight;
        const float hz = .5f * (a.hz + b.hz);
        const float correction = std::remainder(phB - phA - hz * tau * dt, tau) / (tau * dt);
        if (std::abs(correction) >= .15f * hz)
            return {};
        return correction;
    };
    for (size_t i = 0; i < m.frames.size(); ++i) {
        if ((i & 63) == 0)
            check(cancel);
        for (int q = 0; q < N; ++q) {
            const auto prior = i ? slope(i - 1, q) : std::optional<float>{};
            const auto next = i + 1 < m.frames.size() ? slope(i, q) : std::optional<float>{};
            s.corrections[i][q] = prior && next ? .5f * (*prior + *next)
                                  : prior       ? *prior
                                  : next        ? *next
                                                : 0.f;
        }
    }
    double l = 0, w = 0;
    for (auto& x : s.descriptors)
        if (x.weight > 0) {
            l += x.logHz;
            w += x.weight;
            x.logHz /= x.weight;
            for (auto& bin : x.activity)
                bin /= x.weight;
        }
    s.registerHz = w ? l / w : 0;
    // A short, one-shot decay is a measured articulation, not a resampling
    // duration. Distinguish it from a progression or multi-hit source.
    const bool singleOnset=m.onsets.empty() || (m.onsets.size()<=2 &&
        m.onsets.back()-m.onsets.front()<=m.sampleRate*.06);
    if(m.activityKnown&&m.activeRanges.size()==1&&singleOnset&&s.summary.size()>=12&&
       m.sampleCount<=2*m.sampleRate){
        size_t peak=0;float level=0;for(size_t k=0;k<s.summary.size();++k)if(s.summary[k].level>level){level=s.summary[k].level;peak=k;}
        float tail=0;const size_t start=s.summary.size()*3/4;
        for(size_t k=start;k<s.summary.size();++k)tail+=s.summary[k].level/float(s.summary.size()-start);
        // A short pad or a smooth swell may have only one detected onset.
        // Look for a material new rise AFTER the initial attack using a 50 ms
        // locally averaged envelope; avoid interpreting fine amplitude ripple
        // or digital-silence fluctuations as a second musical event.
        const int radius=std::max(1,int(std::lround(.025*m.sampleRate/m.hop)));
        const int after=std::max(1,int(std::lround(.060*m.sampleRate/m.hop)));
        float trough=level;bool secondary=false;
        for(int k=int(peak)+after;k<int(s.summary.size());++k){
            const int a=std::max(0,k-radius),b=std::min(k+radius+1,int(s.summary.size()));
            float local=0;for(int j=a;j<b;++j)local+=s.summary[j].level/float(b-a);
            if(local>1.6f*trough&&local-trough>.10f*level&&local>.16f*level){secondary=true;break;}
            trough=std::min(trough,local);
        }
        s.singleDecay=level>eps&&peak<=std::min<size_t>(25,s.summary.size()/5)&&tail<.48f*level&&!secondary;
        s.decayPeak=s.singleDecay?level:0;
    }
    // At onsets, separate the fast excursion from the robust local body envelope. Gain is
    // factored back out at rendering, so one endpoint remains exactly the same model.
    for (std::size_t i = 0; i < m.frames.size(); ++i) {
        auto& r = s.summary[i];
        float body = 0;
        for (int k = -3; k <= 3; ++k)
            body += s.summary[std::clamp<long long>(static_cast<long long>(i) + k, 0, m.frames.size() - 1)]
                        .level /
                    7.f;
        r.body = std::max(.25f * r.level, blend(r.level, body, unit(m.frames[i].onset)));
    }
    return s;
}
double distance(const Descriptor& a, const Descriptor& b, double ra, double rb) {
    if (a.weight <= 0 && b.weight <= 0)
        return 0;
    if (a.weight <= 0 || b.weight <= 0)
        return 4.0 + .8 * std::log1p(std::max(a.weight, b.weight));
    double shape = 0;
    for (int i = 0; i < 8; ++i)
        shape += std::abs(a.activity[i] - b.activity[i]);
    return 1.65 * std::abs((a.logHz - ra) - (b.logHz - rb)) + .28 * std::abs(a.logHz - b.logHz) +
           .28 * std::abs(std::log((a.peak + eps) / (b.peak + eps))) + .72 * shape;
}
// Minimum-cost one-to-one pairing with explicit silent lanes. Unlike independent nearest
// neighbours, a loud donor trajectory cannot be cloned into every output oscillator.
LaneMap match(const SourceShape& a, const SourceShape& b, std::optional<double> semitones={}) {
    double sumA=eps,sumB=eps;for(auto& x:a.descriptors)sumA+=x.weight;for(auto& x:b.descriptors)sumB+=x.weight;
    std::array<double, N + 1> u{}, v{};
    std::array<int, N + 1> p{}, way{};
    std::array<std::array<double, N>, N> c{};
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j)
            if(semitones){
                const auto& x=a.descriptors[i];const auto& y=b.descriptors[j];
                const double wa=x.weight/sumA, wb=y.weight/sumB;
                const double dist=std::abs(x.logHz-y.logHz+*semitones/12);
                c[i][j]=(wa+wb+.001)*(x.weight>0&&y.weight>0?dist*dist:1.);
            }else if(a.byRole && b.byRole && a.descriptors[i].weight>0 && b.descriptors[j].weight>0){
                const double octaves = a.descriptors[i].logHz + std::log2(a.roleScale)
                                   - b.descriptors[j].logHz - std::log2(b.roleScale);
                c[i][j]=4*std::abs(octaves)+.10*std::abs(i-j);
            } else c[i][j] = distance(a.descriptors[i], b.descriptors[j], a.registerHz, b.registerHz);
    for (int i = 1; i <= N; ++i) {
        p[0] = i;
        int j0 = 0;
        std::array<double, N + 1> slack;
        slack.fill(1e40);
        std::array<bool, N + 1> visited{};
        do {
            visited[j0] = true;
            const int i0 = p[j0];
            double delta = 1e40;
            int j1 = 0;
            for (int j = 1; j <= N; ++j)
                if (!visited[j]) {
                    const double cur = c[i0 - 1][j - 1] - u[i0] - v[j];
                    if (cur < slack[j]) {
                        slack[j] = cur;
                        way[j] = j0;
                    }
                    if (slack[j] < delta) {
                        delta = slack[j];
                        j1 = j;
                    }
                }
            for (int j = 0; j <= N; ++j) {
                if (visited[j]) {
                    u[p[j]] += delta;
                    v[j] -= delta;
                } else
                    slack[j] -= delta;
            }
            j0 = j1;
        } while (p[j0] != 0);
        do {
            int j1 = way[j0];
            p[j0] = p[j1];
            j0 = j1;
        } while (j0);
    }
    LaneMap out{};
    for (int j = 1; j <= N; ++j)
        out[p[j] - 1] = std::int8_t(j - 1);
    return out;
}
} // namespace
struct AttackLink {
    int a = -1, b = -1;
    double ua = 0, ub = 0;
    float opposed = 0;
};
struct PairGeometry {
    std::uint64_t cacheToken=0;
    bool flipped = false;
    std::array<SourceShape, 2> shapes;
    LaneMap bLane{};
    // Each map is an immutable function of the selected roots' *relative*
    // resampling ratio, including manual root selection after import.
    static constexpr int limit=192;
    std::array<LaneMap,limit*2+1> rootMap{};
    bool relativeRoles=false;
    std::vector<AttackLink> attacks;
    std::array<std::vector<std::size_t>, 2> attackIndex;
    std::array<double, 2> attackBefore{}, attackAfter{};
};
PairModel makePair(ModelPtr a, ModelPtr b, const Cancel& cancel) {
    check(cancel);
    auto geo = std::make_shared<PairGeometry>();
    // Generation identity is assigned on the analysis worker. Never recycle
    // a token, even in the theoretical counter-exhaustion case: token zero
    // disables cross-callback reuse and keeps the uncached path safe.
    static std::atomic<std::uint64_t> nextToken{1};
    auto token=nextToken.load(std::memory_order_relaxed);
    while(token!=std::numeric_limits<std::uint64_t>::max() &&
          !nextToken.compare_exchange_weak(token,token+1,std::memory_order_relaxed)) {}
    geo->cacheToken=token==std::numeric_limits<std::uint64_t>::max()?0:token;
    std::array<ModelPtr, 2> inputs{std::move(a), std::move(b)};
    for (int i = 0; i < 2; ++i)
        if (valid(inputs[i].get()))
            geo->shapes[i] = describe(*inputs[i], cancel);
    auto earlier = [](const SourceShape& a, const SourceShape& b) {
        if (a.registerHz != b.registerHz)
            return a.registerHz < b.registerHz;
        for (int i = 0; i < N; ++i) {
            auto& x = a.descriptors[i];
            auto& y = b.descriptors[i];
            if (x.logHz != y.logHz)
                return x.logHz < y.logHz;
            if (x.weight != y.weight)
                return x.weight < y.weight;
            if (x.activity != y.activity)
                return x.activity < y.activity;
        }
        return false;
    };
    geo->flipped = earlier(geo->shapes[1], geo->shapes[0]);
    const int first = geo->flipped ? 1 : 0;
    geo->bLane = match(geo->shapes[first], geo->shapes[1 - first]);
    const bool realPair=valid(inputs[0].get())&&valid(inputs[1].get())&&inputs[0]->activityKnown&&inputs[1]->activityKnown;
    // Keep the continuous legacy oscillator path for proven compatible mono pairs.
    // Unknown/ambiguous material cannot define a single common harmonic ladder.
    const auto hasTones=[](const SourceShape& s){return std::any_of(s.descriptors.begin(),s.descriptors.end(),[](const auto& d){return d.weight>0;});};
    geo->relativeRoles=realPair&&hasTones(geo->shapes[0])&&hasTones(geo->shapes[1])&&
        (inputs[0]->detectedRoot<0||inputs[1]->detectedRoot<0);
    if(geo->relativeRoles)for(int offset=-PairGeometry::limit;offset<=PairGeometry::limit;++offset){
        check(cancel);
        geo->rootMap[size_t(offset+PairGeometry::limit)]=match(geo->shapes[first],geo->shapes[1-first],double(offset));
    }
    // Match monotone onset peaks in normalized time without making a second attack
    // when the same gesture appears slightly later in the other recording.
    const auto* l = inputs[0].get();
    const auto* r = inputs[1].get();
    if (valid(l) && valid(r)) {
        size_t i = 0, j = 0;
        auto peak = [](const SourceModel& m, size_t k) {
            const auto& atom = m.transientAtoms[k];
            return double(atom.start + atom.peakOffset) / m.sampleCount;
        };
        while (i < l->transientAtoms.size() || j < r->transientAtoms.size()) {
            check(cancel);
            double x = i < l->transientAtoms.size() ? peak(*l, i) : 2.;
            double y = j < r->transientAtoms.size() ? peak(*r, j) : 2.;
            const bool compatible =
                x < 2 && y < 2 &&
                (std::abs(x - y) <= .1 || (l->transientAtoms.size() == 1 && r->transientAtoms.size() == 1));
            const bool anotherA =
                i + 1 < l->transientAtoms.size() && std::abs(peak(*l, i + 1) - y) < std::abs(x - y);
            const bool anotherB =
                j + 1 < r->transientAtoms.size() && std::abs(peak(*r, j + 1) - x) < std::abs(x - y);
            if (compatible && !anotherA && !anotherB) {
                const auto& a = l->transientAtoms[i];
                const auto& b = r->transientAtoms[j];
                double dot = 0;
                for (int k = 0; k < int(a.pcm.size()); ++k) {
                    const int h = k - a.peakOffset + b.peakOffset;
                    if (h >= 0 && h < int(b.pcm.size()))
                        dot += a.pcm[k][0] * b.pcm[h][0] + a.pcm[k][1] * b.pcm[h][1];
                }
                const float norm = geo->shapes[0].impulses[i].energy * geo->shapes[1].impulses[j].energy;
                const float opposed = norm > eps ? unit(float((-dot / norm - .4) / .6)) : 0.f;
                geo->attacks.push_back({int(i++), int(j++), x, y, opposed});
            } else if (x <= y) {
                geo->attacks.push_back({int(i++), -1, x, x});
            } else {
                geo->attacks.push_back({-1, int(j++), y, y});
            }
        }
        // Unmatched peaks retain independent event times under Free/Loop; Stretch
        // safely falls back to native event cursors if insertion made ranks cross.
        for (size_t k = 1; k < geo->attacks.size(); ++k)
            if (geo->attacks[k].ua < geo->attacks[k - 1].ua || geo->attacks[k].ub < geo->attacks[k - 1].ub) {
                geo->attacks.clear();
                break;
            }
    }
    for (size_t k = 0; k < geo->attacks.size(); ++k)
        for (int side = 0; side < 2; ++side) {
            const auto& link = geo->attacks[k];
            const int ix = side ? link.b : link.a;
            if (ix < 0)
                continue;
            const auto& m = *inputs[side];
            const auto& a = m.transientAtoms[size_t(ix)];
            geo->attackIndex[side].push_back(k);
            // Include extrapolated single-sample interpolation and the optional short
            // quadrature stencil for opposite-polarity hits.
            geo->attackBefore[side] =
                std::max(geo->attackBefore[side], double(a.peakOffset + 6) / m.sampleCount);
            geo->attackAfter[side] =
                std::max(geo->attackAfter[side], double(a.pcm.size() + 5 - a.peakOffset) / m.sampleCount);
        }
    check(cancel);
    return {std::move(inputs), std::move(geo)};
}
namespace {
struct Cursor {
    const ModelFrame *a = nullptr, *b = nullptr;
    const LaneMap *la = nullptr, *lb = nullptr;
    const std::array<float, N>*ca = nullptr, *cb = nullptr;
    float k = 0;
    FrameSummary levels{};
    float seconds = 0, frameSeconds = 0;
};
Cursor cursor(const SourceModel* m, const SourceShape* s, double time) noexcept {
    Cursor r;
    if (!valid(m) || time < 0 || time * m->sampleRate >= m->sampleCount)
        return r;
    // Control-rate model measurements live on the source sample lattice.
    // Fractional event positions remain available to transient interpolation, but
    // choosing a descriptor uses the nearest source sample just as the FFT did.
    const double pos = std::round(time * m->sampleRate) / m->hop;
    const auto i = std::min<std::size_t>(static_cast<std::size_t>(pos), m->frames.size() - 1);
    const auto j = std::min(i + 1, m->frames.size() - 1);
    r.a = &m->frames[i];
    r.b = &m->frames[j];
    r.k = unit(float(pos - i));
    r.seconds = float(time);
    r.frameSeconds = i == j ? 0.f : float(m->hop) / m->sampleRate;
    FrameSummary a, b;
    if (s && s->lanes.size() == m->frames.size()) {
        r.la = &s->lanes[i];
        r.lb = &s->lanes[j];
        r.ca = &s->corrections[i];
        r.cb = &s->corrections[j];
        a = s->summary[i];
        b = s->summary[j];
    } else {
        a = summarize(*r.a);
        b = summarize(*r.b);
    }
    r.levels = {blend(a.tonal, b.tonal, r.k), blend(a.noise, b.noise, r.k), blend(a.level, b.level, r.k),
                blend(a.body, b.body, r.k),blend(a.pan,b.pan,r.k),blend(a.corr,b.corr,r.k)};
    return r;
}
const Partial* get(const ModelFrame* f, const LaneMap* map, int lane) noexcept {
    if (!f)
        return nullptr;
    int i = map ? (*map)[lane] : lane;
    return i >= 0 && i < std::min<int>(N, f->used) && f->partial[i].hz > 0 ? &f->partial[i] : nullptr;
}
struct Point {
    float hz = 0, left = 0, right = 0, phase = 0, delta = 0;
    std::uint32_t track = 0;
};
Point point(const Cursor& c, int lane) noexcept {
    auto* a = get(c.a, c.la, lane);
    auto* b = get(c.b, c.lb, lane);
    float k = c.k, scale = 1;
    if (!a && !b)
        return {};
    float relative = 0;
    float corrA = c.ca ? (*c.ca)[lane] : 0, corrB = c.cb ? (*c.cb)[lane] : 0;
    if (a && b && a->track != b->track) {
        if (k < .5f) {
            b = a;
            scale = 1 - 2 * k;
            relative = k * c.frameSeconds;
            corrB = corrA;
        } else {
            a = b;
            scale = 2 * k - 1;
            relative = (k - 1) * c.frameSeconds;
            corrA = corrB;
        }
    } else if (!a) {
        a = b;
        scale = k;
        relative = (k - 1) * c.frameSeconds;
        corrA = corrB;
    } else if (!b) {
        b = a;
        scale = 1 - k;
        relative = k * c.frameSeconds;
        corrB = corrA;
    }
    const float refA = a->left >= eps ? a->phaseLeft : a->phaseRight,
                refB = b->left >= eps ? b->phaseLeft : b->phaseRight;
    const float dlA =
        a->left >= eps && a->right >= eps ? std::remainder(a->phaseRight - a->phaseLeft, tau) : 0;
    const float dlB =
        b->left >= eps && b->right >= eps ? std::remainder(b->phaseRight - b->phaseLeft, tau) : 0;
    float hz = blend(a->hz, b->hz, k) + blend(corrA, corrB, k);
    float phase = std::remainder(refA + tau * hz * relative, tau);
    // Unwrap analysis phases against the measured track frequency, not the
    // smallest arc between frame centers (that would alias above half the frame rate).
    if (a != b && c.frameSeconds > 0 && a->track == b->track) {
        const float expected = .5f * (a->hz + b->hz) * tau * c.frameSeconds;
        const float error = std::remainder(refB - refA - expected, tau);
        // Keep exact center phase, using corrected endpoint tangents. Cubic phase
        // interpolation gives the same unwrapped phase from either neighboring frame.
        const float m0 = (a->hz + corrA) * tau * c.frameSeconds, m1 = (b->hz + corrB) * tau * c.frameSeconds;
        const float p1 = expected + error, u = k * k;
        phase = std::remainder(refA + (3 * u - 2 * u * k) * p1 + (u * k - 2 * u + k) * m0 + (u * k - u) * m1,
                               tau);
    }
    return {hz,
            scale * blend(a->left, b->left, k),
            scale * blend(a->right, b->right, k),
            phase,
            angle(dlA, dlB, k),
            a->track};
}
float ratio(const Root& root, const SourceModel* m, float midi, int fallback) noexcept {
    if (!m || root.mode == RootMode::unpitched)
        return 1;
    int base = fallback;
    if (root.mode == RootMode::manual)
        base = root.midi;
    else if (m->detectedRoot >= 0 && m->rootConfidence >= .55f)
        base = m->detectedRoot;
    return std::exp2(std::clamp((midi - float(base)) / 12.f, -8.f, 8.f));
}
struct Clock {
    double total = 0, time = 0, age = 0;
    std::array<double, 2> cursor{-1., -1.};
    std::array<std::int64_t,2> sourceLap{};
    bool alive = false;
    double loopPeriod = 0;
    std::int64_t cycle = 0;
};
// One source-independent clock description for a render span. A known moving
// Time sweep gets the longer of its two reachable clip lengths, never an
// unbounded sustain or an artificial extension to the modulation knob's time.
struct ClockSpan {
    std::array<double,2> len{};
    double total=0;
    double duration(Alignment align,float t) const noexcept {
        if(len[0]<=0 || len[1]<=0) return std::max(len[0],len[1]);
        if(t<=0) return len[0];
        if(t>=1) return len[1];
        if(align==Alignment::free) return std::max(len[0],len[1]);
        return (1.-double(t))*len[0]+double(t)*len[1];
    }
};
float controlWeight(float x) noexcept {
    x=unit(x);
    const bool upper=x>=.5f;
    float d=1.f-(1.f-std::min(x,1-x));
    constexpr float k=.02f;
    if(d>0 && d<k){const float u=d/k;d=k*u*u*(2-u);}
    d=1.f-(1.f-d);
    return upper?1.f-d:d;
}
ClockSpan clockSpan(const PairModel& pair,const Settings& s,float timing) noexcept {
    ClockSpan span;
    for(int i=0;i<2;++i)if(const auto* m=pair.inputs[i].get();valid(m))
        span.len[i]=double(m->sampleCount)/m->sampleRate;
    span.total=span.duration(s.alignment,timing);
    if(s.modulation.source==ModSource::time && s.detail[size_t(Dimension::timing)].linked &&
       s.modulation.low!=s.modulation.high && span.len[0]>0 && span.len[1]>0){
        const auto lo=controlWeight(s.modulation.low),hi=controlWeight(s.modulation.high);
        if(lo!=hi)span.total=std::max(span.duration(s.alignment,lo),span.duration(s.alignment,hi));
    }
    return span;
}
// A change of traversal speed cannot retrospectively remap elapsed note age.
// Anchor at parameter changes (not callback boundaries): a constant clock has
// exactly the original sample-index arithmetic, however the host partitions it.
struct Trajectory {
    double span=0, offset=0, attackSpan=0;
    float attackLayout=0;
    void bind(double length,double age,float timing,bool restart) noexcept {
        if(restart || span<=0){
            offset=0; attackSpan=length; attackLayout=timing;
        }else if(span!=length){
            offset=(age+offset)*(length/span)-age;
        }
        span=length;
    }
};
Clock clocks(const ClockSpan& span,const Settings& s,double age,double offset) noexcept {
    Clock c;
    const auto& len=span.len;
    if(span.total<=0) return c;
    c.total=span.total;
    c.age=std::max(0.,age);
    c.time=std::max(0.,age+offset);
    if (s.playback == Playback::sustainLoop) {
        const double lo = std::min(.99, double(unit(s.loopStart))),
                     hi = std::clamp(double(unit(s.loopEnd)), lo + .001, 1.);
        const auto start = lo * c.total, end = hi * c.total;
        c.loopPeriod = end - start;
        if (c.time >= end) {
            c.cycle = std::int64_t(std::floor((c.time - start) / c.loopPeriod));
            c.time = start + std::fmod(c.time - start, c.loopPeriod);
        }
    }
    if (c.time >= c.total)
        return c;
    c.alive = true;
    for (int i = 0; i < 2; ++i)
        if (len[i] > 0) {
            if (s.alignment == Alignment::stretch)
                c.cursor[i] = len[i] == c.total ? c.time : c.time * len[i] / c.total;
            else if (s.alignment == Alignment::loop) {
                // Bias only floating-point roundoff at an exact source seam.
                const double lap=c.time/len[i],nearest=std::round(lap);
                c.sourceLap[i]=std::int64_t(std::abs(lap-nearest)<8*std::numeric_limits<double>::epsilon()*std::max(1.,lap)
                                           ?nearest:std::floor(lap));
                c.cursor[i]=std::max(0.,c.time-double(c.sourceLap[i])*len[i]);
            }
            else if (c.time < len[i])
                c.cursor[i] = c.time;
        }
    return c;
}
// Do not reinterpret small clock changes or pure endpoints as a different
// envelope algorithm. Only significant lengthening of a proven single decay
// invokes the event articulation clock.
float eventWeight(const PairModel& pair,int side,const Clock& c,Alignment alignment) noexcept {
    const auto* m=pair.inputs[side].get();const auto* g=pair.geometry.get();
    if(alignment!=Alignment::stretch||!valid(m)||!g||!g->shapes[side].singleDecay||c.total<=0)return 0;
    // Without an ordered event link, the native fallback still uses the
    // regular source clock. Keep such attacks and amplitude coupled.
    if(!m->transientAtoms.empty()&&g->attacks.empty())return 0;
    const double ratio=double(m->sampleCount)/m->sampleRate/c.total;
    float f=unit(float((1-ratio)/.35));return f*f*(3-2*f);
}
FrameSummary absoluteDecay(const SourceModel& m,const SourceShape& s,double total,double age) noexcept {
    const double length=double(m.sampleCount)/m.sampleRate, ratio=length/total;
    const double start=double(m.activeRanges.front().begin)/m.sampleRate;
    const double elapsed=std::max(0.,age-start/ratio);
    if(age<start/ratio)return {};
    const double speed=std::sqrt(ratio),attackWindow=.025;
    const double t=start+elapsed*speed+(1-speed)*attackWindow*(1-std::exp(-elapsed/attackWindow));
    auto dyn=cursor(&m,&s,std::min(t,std::max(0.,length-1./m.sampleRate))).levels;
    if(t>length-.01){const float tail=unit(float((length-t)/.01));dyn.level*=tail;dyn.body*=tail;}
    return dyn;
}
struct Osc {
    float l = 0, r = 0, dl = 0, dr = 0, spatial = 0, ds = 0;
    double phase = 0, increment = 0;
    bool live = false;
};
struct Filter {
    float b = 0, a1 = 0, a2 = 0, norm = 0;
};
struct Residual {
    std::uint32_t seed = 1;
    std::array<float, 2> x1{}, x2{}, y1{}, y2{};
    float l = 0, r = 0, s = 0, dl = 0, dr = 0, ds = 0;
    float white() noexcept {
        auto x = seed;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        seed = x;
        return float(x) * (2.f / 4294967296.f) - 1.f;
    }
    float sample(int j, float x, const Filter& c) noexcept {
        const float y = c.b * (x - x2[j]) - c.a1 * y1[j] - c.a2 * y2[j];
        x2[j] = x1[j];
        x1[j] = x;
        y2[j] = y1[j];
        y1[j] = y;
        return y;
    }
};
constexpr int tableN = 4096;
// A 16 kHz decoded residual needs a reconstruction filter, even though its
// nominal spectrum ends at 7 kHz. A cubic interpolator creates a strong image
// at 16 kHz - f. Tables are immutable and built only in non-RT prepare().
struct RidgeFilter {
    static constexpr int taps=32, phases=192, banks=15;
    using Kernel=std::array<float,taps>;
    std::array<std::array<Kernel,phases>,banks> kernels{};
    std::array<float,256> levels{};
    RidgeFilter(){
        for(int i=0;i<256;++i)levels[i]=ResidualRidges::decode(static_cast<std::int8_t>(i));
        for(int b=0;b<banks;++b){
            const double cut=std::exp2(-b*.5);
            for(int p=0;p<phases;++p){
                auto& w=kernels[b][p];double sum=0;
                for(int k=0;k<taps;++k){
                    const double x=k-(taps/2-1)-double(p)/phases,u=x/(taps/2);
                    const double h=std::abs(x)<1e-12?cut:std::sin(std::numbers::pi*x*cut)/(std::numbers::pi*x);
                    w[k]=float(h*(.42+.5*std::cos(std::numbers::pi*u)+.08*std::cos(2*std::numbers::pi*u)));sum+=w[k];
                }
                for(auto& q:w)q/=float(sum);
            }
        }
    }
    static const RidgeFilter& shared(){static const RidgeFilter f;return f;}
    using Frame=std::array<float,2>;
    struct Window {
        static constexpr int count=96;
        int begin=std::numeric_limits<int>::min()/2;
        alignas(16) std::array<float,count> left{},right{};
    };
    Frame at(const ResidualRidges& r,Window& cache,double pos,int bank,float bankMix) const noexcept {
        pos/=ResidualRidges::decimation;
        int ix=int(std::floor(pos));
        int phase=int(std::lround((pos-ix)*phases));
        if(phase==phases){phase=0;++ix;}
        const int n=int(r.samples.size());
        if(ix<0||ix>=n)return {};
        if(phase==0&&bank==0){const auto& q=r.samples[ix];if(bankMix==0)return {levels[std::uint8_t(q[0])],levels[std::uint8_t(q[1])]};}
        const auto& w=kernels[bank][phase];const int base=ix-(taps/2-1);
        // Adjacent filtered samples share almost their entire FIR support.
        // Decode the companded samples once into a bounded voice-local window,
        // not twice per tap per channel. No model pointer is kept in the cache.
        if(base<cache.begin || base+taps>cache.begin+Window::count){
            cache.begin=base;
            for(int i=0;i<Window::count;++i){const int j=base+i;
                if(j>=0&&j<n){const auto& f=r.samples[j];cache.left[i]=levels[std::uint8_t(f[0])];cache.right[i]=levels[std::uint8_t(f[1])];}
                else cache.left[i]=cache.right[i]=0;
            }
        }
        const float* l=cache.left.data()+(base-cache.begin);
        const float* rch=cache.right.data()+(base-cache.begin);
        Frame out{};
        // Zero-padded support already resides in the window. Four fixed lanes
        // remove the serial floating-point dot-product chain; the full filter
        // and interpolated cutoffs remain unchanged.
#if defined(__aarch64__) && defined(__ARM_NEON)
        float32x4_t al=vdupq_n_f32(0),ar=vdupq_n_f32(0);
        if(bankMix>0){
            const auto& v=kernels[bank+1][phase];const auto m=vdupq_n_f32(bankMix);
            for(int k=0;k<taps;k+=4){auto g=vld1q_f32(w.data()+k);
                g=vmlaq_f32(g,m,vsubq_f32(vld1q_f32(v.data()+k),g));
                al=vmlaq_f32(al,vld1q_f32(l+k),g);ar=vmlaq_f32(ar,vld1q_f32(rch+k),g);
            }
        }else for(int k=0;k<taps;k+=4){auto g=vld1q_f32(w.data()+k);
            al=vmlaq_f32(al,vld1q_f32(l+k),g);ar=vmlaq_f32(ar,vld1q_f32(rch+k),g);}
        out={vaddvq_f32(al),vaddvq_f32(ar)};
#else
        if(bankMix>0){
            const auto& v=kernels[bank+1][phase];
            for(int k=0;k<taps;++k){const float g=w[k]+bankMix*(v[k]-w[k]);
                out[0]+=g*l[k];out[1]+=g*rch[k];}
        }else for(int k=0;k<taps;++k){out[0]+=w[k]*l[k];out[1]+=w[k]*rch[k];}
#endif
        return out;
    }
};
// Apply a measured stereo covariance. Anchor on the stronger input channel
// and synthesize the missing channel from that anchor when a source is panned
// all the way to one side. Bound amplification of tiny decorrelated remainders.
struct RidgeImage{
    float ll=1,lr=0,rl=0,rr=1;
};
RidgeImage imageTransfer(float srcPan,float srcCorr,float dstPan,float dstCorr){
    if(std::abs(srcPan-dstPan)<1e-6f&&std::abs(srcCorr-dstCorr)<1e-5f)return {};
    const std::array<float,2> src{std::cos(srcPan),std::sin(srcPan)},dst{std::cos(dstPan),std::sin(dstPan)};
    const bool pivot=src[1]>src[0];
    const int p=pivot?1:0,q=1-p;
    const float minor=src[q]*std::sqrt(std::max(0.f,1-srcCorr*srcCorr));
    const float residual=std::min(3.f,dst[q]*std::sqrt(std::max(0.f,1-dstCorr*dstCorr))/std::max(1e-5f,minor));
    const float same=dst[p]/src[p];
    // If the source has no second excitation, use its coherent projection;
    // do not invent decorrelated hiss. Width is limited by the actual source.
    const float corr=minor<1e-5f?(dstCorr<0?-1.f:1.f):dstCorr;
    const float cross=(dst[q]*corr-residual*src[q]*srcCorr)/src[p];
    return pivot?RidgeImage{residual,cross,0,same}:RidgeImage{same,0,cross,residual};
}
struct CosineTable {
    std::array<float, tableN + 1> lut{};
    CosineTable() {
        for (int i = 0; i <= tableN; ++i)
            lut[i] = std::cos(double(i) * 2 * std::numbers::pi / tableN);
    }
    float at(double x) const noexcept {
        if (x < 0)
            x += tableN;
        else if (x >= tableN)
            x -= tableN;
        int i = int(x);
        return blend(lut[i], lut[i + 1], float(x - i));
    }
};
} // namespace
namespace {
// Only proven source-local silence is gated. A quiet interval in A never mutes B.
struct ActivityWindow {
    const SourceModel* m = nullptr;
    size_t index = 0;
    double start = 0, increment = 0;
    bool varies = false;
    float constant = 1;
    float at(int i) noexcept {
        if (!varies)
            return constant;
        const double t = start + i * increment;
        while (index < m->activeRanges.size() && m->activeRanges[index].end <= t)
            ++index;
        if (index == m->activeRanges.size())
            return 0;
        const auto range = m->activeRanges[index];
        if (t < range.begin || t >= range.end)
            return 0;
        // Taper only INSIDE a proven active interval, never before a real attack.
        // Narrow measured impulses are rendered separately, with original polarity.
        const double fade = std::min(.0006 * m->sampleRate, (range.end - range.begin) * .2);
        return unit(float(std::min(
            {(t - range.begin + 1) / std::max(1., fade), (range.end - t) / std::max(1., fade), 1.})));
    }
};
ActivityWindow activity(const SourceModel* m, double seconds, double dt, int count) {
    ActivityWindow out;
    if (!valid(m) || seconds < 0) {
        out.constant = 0;
        return out;
    }
    if (!m->activityKnown)
        return out;
    out.m = m;
    out.start = seconds * m->sampleRate;
    out.increment = dt * m->sampleRate;
    auto it = std::lower_bound(m->activeRanges.begin(), m->activeRanges.end(), out.start,
                               [](const ActivityRange& z, double t) { return z.end <= t; });
    if (it == m->activeRanges.end() || it->begin > out.start + (count - 1) * out.increment) {
        out.constant = 0;
        return out;
    }
    const double fade = .0006 * m->sampleRate;
    if (out.start >= it->begin + fade && out.start + (count - 1) * out.increment <= it->end - fade)
        return out;
    out.varies = true;
    out.index = size_t(it - m->activeRanges.begin());
    return out;
}
struct AtomWindow {
    const TransientAtom* atom = nullptr;
    double at = 0, step = 0;
    AttackShape shape{};
    float opposed = 0, repetition=1;
};
std::array<float, 2> atom(const AtomWindow& e, int j, int displacement = 0) noexcept {
    if (!e.atom)
        return {};
    const double idx = e.at + j * e.step + displacement;
    if (idx <= -1 || idx >= e.atom->pcm.size())
        return {};
    const int i = static_cast<int>(std::floor(idx));
    const float k = float(idx - i);
    const auto sample = [&](int at) {
        return at >= 0 && size_t(at) < e.atom->pcm.size() ? e.atom->pcm[size_t(at)] : std::array<float, 2>{};
    };
    const auto a = sample(i), b = sample(i + 1);
    return {e.repetition*blend(a[0], b[0], k), e.repetition*blend(a[1], b[1], k)};
}
std::array<float, 2> blendAttack(const AtomWindow& a, const AtomWindow& b, int j,
                                 const std::array<float, dimensionCount>& w, float gain, float rotSin,
                                 float rotCos, float correction) noexcept {
    const auto x = atom(a, j), y = atom(b, j);
    float l = blend(x[0], y[0], w[2]), r = blend(x[1], y[1], w[2]);
    // Signed anti-correlated recordings of the SAME hit must not disappear
    // halfway. An odd-symmetric short quadrature moves through a bipolar
    // transient. Endpoint samples and inter-channel arrival remain untouched.
    if (correction > 1.e-5f) {
        for (int offset = 1; offset <= 5; offset += 2) {
            const auto ax = atom(a, j, -offset), ay = atom(a, j, offset), bx = atom(b, j, -offset),
                       by = atom(b, j, offset);
            const float k = correction * (2.f / (float(std::numbers::pi) * offset)) *
                            (.5f + .5f * std::cos(float(std::numbers::pi) * offset / 6));
            l += k * blend(a.shape.sign * (ax[0] - ay[0]), b.shape.sign * (bx[0] - by[0]), w[2]);
            r += k * blend(a.shape.sign * (ax[1] - ay[1]), b.shape.sign * (bx[1] - by[1]), w[2]);
        }
    }
    return {gain * (rotCos * l - rotSin * r), gain * (rotSin * l + rotCos * r)};
}
struct AttackControls {
    float gain = 1, sn = 0, cs = 1, correction = 0;
};
AttackControls attackControls(const AtomWindow& a, const AtomWindow& b,
                              const std::array<float, dimensionCount>& w) noexcept {
    const float ea = a.shape.energy, eb = b.shape.energy;
    const float native = blend(ea, eb, w[2]), target = blend(ea, eb, w[3]);
    // Linked defaults are identity. When unlinked, retain the attack selected
    // by Attack, use Dynamics' event strength and rotate to Stereo's energy angle.
    const float gain = w[2] == w[3] ? 1.f : native > eps ? std::min(16.f, target / native) : 0.f;
    const float rotation = ea > eps && eb > eps ? (w[6] - w[2]) * (b.shape.pan - a.shape.pan) : 0;
    const float opposed = std::max(a.opposed, b.opposed);
    const float corr = w[2] > 0 && w[2] < 1 ? std::sin(float(std::numbers::pi) * w[2]) * opposed : 0;
    return {gain, std::sin(rotation), std::cos(rotation), corr};
}
bool overlaps(const AtomWindow& a, int count, int radius) noexcept {
    return a.atom && a.at + a.step * (count - 1) > -1 - radius && a.at < double(a.atom->pcm.size()) + radius;
}
void addAttack(StereoOut out, int offset, int count, const std::array<AtomWindow, 2>& w,
               const std::array<float, dimensionCount>& detail) noexcept {
    const auto g = attackControls(w[0], w[1], detail);
    for (int j = 0; j < count; ++j) {
        const auto x = blendAttack(w[0], w[1], j, detail, g.gain, g.sn, g.cs, g.correction);
        out.left[offset + j] += x[0];
        out.right[offset + j] += x[1];
    }
}
struct NativeAttackCursor {
    const SourceModel* m = nullptr;
    const SourceShape* shape = nullptr;
    size_t index = 0;
    double base = 0, step = 0;
    NativeAttackCursor(const SourceModel* model, const SourceShape* s, double seconds, double dt) : shape(s) {
        if (!valid(model) || seconds < 0 || model->transientAtoms.empty())
            return;
        m = model;
        base = seconds * m->sampleRate;
        step = dt * m->sampleRate;
        auto it = std::lower_bound(
            m->transientAtoms.begin(), m->transientAtoms.end(), base,
            [](const TransientAtom& e, double t) { return e.start + double(e.pcm.size()) <= t; });
        index = size_t(it - m->transientAtoms.begin());
    }
    std::array<AtomWindow, 2> at(int j) noexcept {
        std::array<AtomWindow, 2> result{};
        if (!m)
            return result;
        const double pos = base + j * step;
        while (index < m->transientAtoms.size() &&
               m->transientAtoms[index].start + double(m->transientAtoms[index].pcm.size()) <= pos)
            ++index;
        const auto make = [&](size_t k) -> AtomWindow {
            if (k >= m->transientAtoms.size())
                return {};
            const auto& a = m->transientAtoms[k];
            if (a.start - 1 >= pos)
                return {};
            const auto desc = shape && k < shape->impulses.size() ? shape->impulses[k] : AttackShape{1, 0, 1};
            return {&a, pos - a.start, step, desc, 0};
        };
        result[0] = make(index);
        // Adjacent source atom intervals can share a fractional resampling point.
        // Include both interpolation lobes there, just as a stretched link does.
        if (result[0].atom)
            result[1] = make(index + 1);
        return result;
    }
    bool touches(int count) const noexcept {
        return m && index < m->transientAtoms.size() &&
               m->transientAtoms[index].start - 1 < base + (count - 1) * step;
    }
};
// Enumerate EVERY overlapping interval, rather than the nearest peak. At one endpoint
// an unused input must neither mask a selected source's long tail nor alter which hit
// plays when a host splits an audio block. Each matched pair is visited exactly once.
// Per-side indices and maximal extents make the search bounded even when source lengths
// differ dramatically (the short file's broad hit cannot force a scan of all long-file hits).
void renderAttacks(const PairModel& pair, const Clock& c, Alignment align,
                   const std::array<float, dimensionCount>& w, double period, StereoOut out, int offset,
                   int count) noexcept {
    const auto* geo = pair.geometry.get();
    if (align == Alignment::stretch && geo && !geo->attacks.empty()) {
        const auto& links = geo->attacks;
        const double t = w[5];
        const std::array<float,2> nativeWidth{eventWeight(pair,0,c,align),eventWeight(pair,1,c,align)};
        // Keep the existing linked peak schedule and ordering. The
        // independently selected event may change width, but never changes
        // which event Timing aligned or when its peak occurs.
        auto peak = [&](size_t k) {
            const auto& e=links[k];
            return ((1-t)*e.ua+t*e.ub)*c.total;
        };
        auto windows = [&](size_t k, double p) {
            std::array<AtomWindow, 2> result{};
            const auto& e = links[k];
            for (int i = 0; i < 2; ++i) {
                const int ix = i ? e.b : e.a;
                if (ix < 0)
                    continue;
                const auto& m = *pair.inputs[i];
                const auto& a = m.transientAtoms[size_t(ix)];
                const double speed = std::lerp(double(m.sampleCount) / c.total,
                                               double(m.sampleRate),double(nativeWidth[i]));
                float repetition=1;
                // An explicitly selected onset-containing sustain region still
                // repeats the conventional Stretch share. The independently
                // decaying one-shot share follows its remaining note envelope:
                // otherwise raw late clicks reappear after its body is silent.
                // Evaluate at the absolute linked PEAK, not callback start.
                if(c.cycle>0&&nativeWidth[i]>0){
                    const auto& shape=geo->shapes[i];
                    const double peakAge=c.age+(p-c.time);
                    const auto dyn=absoluteDecay(m,shape,c.total,peakAge);
                    repetition=blend(1.f,unit(dyn.level/std::max(eps,shape.decayPeak)),nativeWidth[i]);
                }
                result[i] = {&a, a.peakOffset + (c.time - p) * speed, speed * period,
                             geo->shapes[i].impulses[size_t(ix)], e.opposed,repetition};
            }
            return result;
        };
        // Select the canonical source order for link visits, yielding symmetric
        // addition order under A/B swap for otherwise identical geometry.
        for (int pass = 0; pass < 2; ++pass) {
            const int side = geo->flipped ? 1 - pass : pass, other = 1 - side;
            const auto& index = geo->attackIndex[side];
            auto it = std::lower_bound(index.begin(), index.end(), c.time - geo->attackAfter[side] * c.total,
                                       [&](size_t i, double x) { return peak(i) < x; });
            const double last = c.time + (count - 1) * period + geo->attackBefore[side] * c.total;
            for (; it != index.end(); ++it) {
                const size_t k = *it;
                const double p = peak(k);
                if (p > last)
                    break;
                auto win = windows(k, p);
                const int radius = links[k].opposed > 0 && w[2] > 0 && w[2] < 1 ? 5 : 0;
                if (!overlaps(win[side], count, radius))
                    continue;
                if (pass && overlaps(win[other], count, radius))
                    continue;
                addAttack(out, offset, count, win, w);
            }
        }
        return;
    }
    auto native = [&](int i) {
        const auto* m = pair.inputs[i].get();
        const double dt = valid(m) && align == Alignment::stretch
                              ? (double(m->sampleCount) / m->sampleRate / c.total) * period
                              : period;
        return NativeAttackCursor(m, geo ? &geo->shapes[i] : nullptr, c.cursor[i], dt);
    };
    auto a = native(0), b = native(1);
    if (!a.touches(count) && !b.touches(count))
        return;
    // Unlinked or absent geometry: actual local time, not one atom chosen per
    // audio block. A second nonoverlapping impulse inside a block still plays.
    for (int j = 0; j < count; ++j) {
        const auto x = a.at(j), y = b.at(j);
        for (int k = 0; k < 2; ++k)
            if (x[k].atom || y[k].atom) {
                const auto g = attackControls(x[k], y[k], w);
                const auto v = blendAttack(x[k], y[k], 0, w, g.gain, g.sn, g.cs, g.correction);
                out.left[offset + j] += v[0];
                out.right[offset + j] += v[1];
            }
    }
}

} // namespace

struct HybridVoice::Impl {
    CosineTable cosine;
    double rate = 48000;
    std::array<Filter, B> coeff{};
    std::array<Residual, B> noise{};
    std::array<Osc, 4*N> oscill{};
    struct PhaseRef {
        double phase = 0, inc = 0;
        bool active = false;
    };
    std::array<std::array<PhaseRef, N>, 2> refs{};
    float excitationBlend=0;
    std::array<float,2> measuredRoot{};
    std::uint64_t excitationToken=0;
    struct Harmonic {
        float mass=0,ll=0,rr=0,phase=0,delta=0,best=0,detune=0;
        int lane=-1;
    };
    struct Excitation {
        std::array<std::array<Harmonic,N>,2> order{};
        std::array<float,2> total{},represented{},globalPan{.78539816f,.78539816f},
            globalDelta{},rootPhase{};
        std::array<bool,2> known{};
        float carrier=0,desired=0;
    };
    static float soft(float x) noexcept {x=unit(x);return x*x*(3-2*x);}
    static float localConfidence(const Cursor& z) noexcept {
        auto measured=[](const ModelFrame* f){
            return f&&f->pitchClass==PitchClass::monophonic&&f->f0Hz>0
                ?soft((f->pitchConfidence-.45f)/.15f):0.f;
        };
        return blend(measured(z.a),measured(z.b),z.k);
    }
    // F0 is measured locally. A globally trusted mono root only supplies a
    // prior when the frame measurement is absent. Never invent a chord key.
    float localRoot(const Cursor& z,const SourceModel& m,int side) noexcept {
        auto frequency=[](const ModelFrame* f){return f&&f->pitchClass==PitchClass::monophonic&&f->pitchConfidence>.45f?f->f0Hz:0.f;};
        const float a=frequency(z.a),b=frequency(z.b);
        float measured=a>0&&b>0?blend(a,b,z.k):std::max(a,b);
        if(measured<=0){
            const float anchor=measuredRoot[side]>0?measuredRoot[side]:440.f*std::exp2((m.detectedRoot-69)/12.f);
            double sum=0,power=0;
            for(int j=0;j<N;++j){auto q=point(z,j);if(q.hz<=0)continue;
                const int h=int(std::lround(q.hz/anchor));if(h<1||h>N||std::abs(q.hz/h-anchor)>anchor*.035f)continue;
                const float weight=.5f*(q.left*q.left+q.right*q.right);
                sum+=weight*q.hz/h;power+=weight;}
            measured=power>1.e-12?float(sum/power):anchor;
        }
        // Measurements are on the analysis clock. This light continuity
        // does not smooth the MIDI ratio, bend or note-glide itself.
        auto& root=measuredRoot[side];
        root=root>0?blend(root,measured,.65f):measured;return root;
    }
    Excitation excitation(const PairModel& pair,const Settings& s,
                          const Cursor (&c)[2],const std::array<float,2>& tune,
                          int first,float pitch,float tone) noexcept {
        Excitation e;
        const auto token=pair.geometry?pair.geometry->cacheToken:0;
        if(!token || token!=excitationToken){excitationToken=token;measuredRoot={};}
        const float depth=soft(std::min(std::max(pitch,tone),std::max(1-pitch,1-tone))/.08f);
        if(depth<=0||!valid(pair.inputs[first].get())||!valid(pair.inputs[1-first].get()))return e;
        for(int side=0;side<2;++side){
            const int ix=side?1-first:first;const auto& m=*pair.inputs[ix];
            e.known[side]=m.activityKnown&&m.detectedRoot>=0&&m.rootConfidence>=.55f&&s.roots[ix].mode!=RootMode::unpitched;
        }
        if(!e.known[0]&&!e.known[1])return e;
        const bool monoPair=e.known[0]&&e.known[1];const int mono=e.known[0]?0:1;
        // An unknown/polyphonic carrier has no unique harmonic ladder.
        // Transfer its spectrum only as the Pitch control deliberately
        // selects the proven mono family. Fade back to the existing
        // polyphonic scaffold in the center instead of guessing its F0.
        const float preference=monoPair?1.f:soft(((mono?pitch:1-pitch)-.70f)/.30f);
        if(preference<=0)return e;
        std::array<float,2> roots{};
        for(int side=0;side<2;++side)if(e.known[side])roots[side]=localRoot(c[side],*pair.inputs[side?1-first:first],side);
        const float rootA=roots[0]*tune[0],rootB=roots[1]*tune[1];
        e.carrier=monoPair?std::exp2(blend(std::log2(rootA),std::log2(rootB),pitch)):(mono?rootB:rootA);
        if(!(e.carrier>0))return e;
        float reliability=1;
        for(int side=0;side<2;++side){
            const auto& z=c[side];double left=0,right=0;float best=0;
            auto add=[&](int h,const Point& q,int lane,float fraction,float detune){
                if(h<0||h>=N||fraction<=0)return;
                auto& v=e.order[side][h];const float mass=.5f*(q.left*q.left+q.right*q.right)*fraction;
                v.mass+=mass;v.ll+=q.left*q.left*fraction;v.rr+=q.right*q.right*fraction;
                v.detune+=mass*detune;
                if(mass>v.best){v.best=mass;v.phase=q.phase;v.delta=q.delta;v.lane=lane;}
            };
            for(int j=0;j<N;++j){
                const auto q=point(z,j);if(q.hz<=0)continue;
                const float mass=.5f*(q.left*q.left+q.right*q.right);e.total[side]+=mass;
                left+=q.left*q.left;right+=q.right*q.right;
                if(mass>best){best=mass;e.globalDelta[side]=q.delta;}
                const float harmonic=e.known[side]?q.hz/roots[side]:q.hz*tune[side]/e.carrier;
                if(e.known[side]){
                    const int h=int(std::lround(harmonic));
                    if(h<1||h>N||std::abs(harmonic-h)>.028f*h)continue;
                    add(h-1,q,j,1,std::log2(harmonic/h));
                }else if(harmonic<=N+1){
                    // Project measured donor energy, never donor frequencies,
                    // into the selected ladder. Out-of-model highs do not pile
                    // up at its last harmonic.
                    const float k=std::max(0.f,harmonic-1);const int h=int(k);
                    add(h,q,j,1-(k-h),0);add(h+1,q,j,k-h,0);
                }
            }
            if(left+right>eps)e.globalPan[side]=float(std::atan2(std::sqrt(right),std::sqrt(left)));
            float crowded=0;int hot=0;
            for(int h=0;h<N;++h){
                const auto& v=e.order[side][h];e.represented[side]+=v.mass;crowded+=v.mass-v.best;
                if(v.mass>e.order[side][hot].mass)hot=h;
            }
            const auto& h=e.order[side][0].mass>eps?e.order[side][0]:e.order[side][hot];
            if(h.mass>eps)e.rootPhase[side]=h.phase/float(e.order[side][0].mass>eps?1:hot+1);
            // Do not collapse poorly explained, noisy, detuned/unison or
            // locally polyphonic material into a falsely single oscillator.
            const float coverage=e.total[side]>eps?unit(e.represented[side]/e.total[side]):0;
            reliability=std::min(reliability,soft((coverage-.62f)/.27f));
            if(e.known[side]){
                // A global root is not permission to collapse a local chord.
                // Even high harmonic coverage can hide a second audible
                // family. Preserve measured native trajectories when the
                // selected carrier is locally uncertain; a nonselected
                // donor may still contribute its measured spectral mass.
                const float selected=soft((side?pitch:1-pitch)/.25f);
                reliability=std::min(reliability,1-selected*(1-localConfidence(z)));
            }
            if(e.known[side]&&e.represented[side]>eps)
                reliability=std::min(reliability,1-soft((crowded/e.represented[side]-.12f)/.38f));
        }
        e.desired=depth*preference*reliability;
        return e;
    }
    static void updateRef(PhaseRef& r, const Point& v, float amplitude, float hz, double rate, float native=0) {
        const bool active = amplitude > 1.e-9f && hz > 0 && hz < rate * .498;
        if (active && !r.active)
            r.phase = std::fmod(double(v.phase) * tableN / tau + 2 * tableN, tableN);
        if (active) {
            r.inc = hz * tableN / rate;
            // A native-speed root note still has measured phase information. Follow
            // it with a short, bounded PLL, rather than let tiny hop errors drift
            // for the length of the note. Never pin a transposed or stretched note.
            if(native && r.active){
                const double err=std::remainder(v.phase*tableN/tau-r.phase,double(tableN));
                r.inc=std::clamp(r.inc+native*err*std::min(.65,1.-std::exp(-Q/(.002*rate)))/Q,0.,.498*tableN);
            }
        }
        r.active = active;
    }
    struct RidgeCursor {
        int source = -1;
        double pos=0, step=1, pitch=1, phase=0, phaseStep=0;
        std::array<RidgeFilter::Window,2> windows{};
        float gain=0, bankMix=0; int bank=0; RidgeImage image{};
        // The shared control quantum fixes the requested noise level. The
        // source-local normalization and readhead must be rebound together.
        float targetNoise=0,textureWeight=0,tune=1;
        float modelNoise=0,decodedScale=0;
        std::array<float,2> last{},beforeWrap{};
        int wrapLeft=0,wrapSize=0;
    };
    std::array<RidgeCursor,2> ridge{};
    std::array<std::int64_t,2> sourceLap{-1,-1};
    void bindRidge(RidgeCursor& h,const SourceModel* m,const Cursor& z,int ix,
                   double localTime,double speed,double time,float dstPan,float dstCorr) noexcept {
        h.source=-1;
        if(!m||!z.a||!m->ridges||m->ridges->samples.empty()){
            return;
        }
        h.pos=localTime*m->sampleRate; h.step=speed*m->sampleRate/rate;
        h.pitch=h.tune*blend(z.a->ridgePitch,z.b->ridgePitch,z.k);
        // Limit bandwidth, not the whole selected residual layer.
        const double cut=std::min(1.,rate*.94/(h.pitch*(m->sampleRate/double(ResidualRidges::decimation))));
        const double bank=std::clamp(-2*std::log2(std::max(.0001,cut)),0.,double(RidgeFilter::banks-1));
        h.bank=int(bank);h.bankMix=float(bank-h.bank);
        const float sourceGain=blend(z.a->ridgeGain,z.b->ridgeGain,z.k);
        h.modelNoise=z.levels.noise;
        h.decodedScale=std::abs(sourceGain*m->ridges->scale);
        h.gain=h.modelNoise>eps?h.targetNoise/h.modelNoise*h.textureWeight*
                                 sourceGain*m->ridges->scale:0;
        h.image=imageTransfer(z.levels.pan,z.levels.corr,dstPan,dstCorr);
        h.source=h.gain!=0?ix:-1;
        h.pitch*=double(m->sampleRate)/rate;
        h.phaseStep=1./(.032*rate);
        h.phase=std::fmod(std::round(time*rate)*h.phaseStep,1.);
    }
    void wrapRidges(const PairModel& pair,const Clock& c,AuditionLayer layer,
                    const std::array<float,dimensionCount>& w) noexcept {
        if(sourceLap==c.sourceLap)return;
        // Correct only the residual readhead whose source wrapped. Never
        // reset the shared Q cell or change the other source's oscillators.
        const auto* g=pair.geometry.get();
        const int first=g&&g->flipped?1:0;
        std::array<Cursor,2> local;
        for(int ix=0;ix<2;++ix)local[ix]=cursor(pair.inputs[ix].get(),g?&g->shapes[ix]:nullptr,c.cursor[ix]);
        for(int side=0;side<2;++side){
            const int ix=side?1-first:first;
            auto& h=ridge[side];
            if(sourceLap[ix]>=0 && c.sourceLap[ix]>sourceLap[ix] && valid(pair.inputs[ix].get())){
                const auto& m=*pair.inputs[ix];
                h.beforeWrap=h.last;
                // A quiet end can have an enormous normalization coefficient.
                // Applying it to a new loud beginning amplifies the first Q
                // samples of each wrap. Rebind source level, gain, filter and
                // image to the SAME local frame as the reset sample readhead.
                const auto& z=local[ix];
                const bool both=local[0].a&&local[1].a;
                const float stereo=first?1.f-w[6]:w[6];
                const float pan=both?blend(local[first].levels.pan,local[1-first].levels.pan,stereo):z.levels.pan;
                const float corr=both?blend(local[first].levels.corr,local[1-first].levels.corr,stereo):z.levels.corr;
                bindRidge(h,&m,z,ix,c.cursor[ix],1.,c.time,pan,corr);
                h.wrapSize=std::max(1,int(std::min(.0025*rate,.125*m.sampleCount*rate/m.sampleRate)));
                h.wrapLeft=(layer==AuditionLayer::all || layer==AuditionLayer::noise)?h.wrapSize:0;
            }
        }
        sourceLap=c.sourceLap;
    }
    const RidgeFilter* ridgeFilter=nullptr;
    std::uint64_t cacheToken=0;
    std::array<int, 4*N> occupied{};
    std::array<int, B> noisy{};
    int tones = 0, bands = 0, remaining = 0;
    std::array<float, 2> endWeight{};
    bool started = false;
    double nextSample = -1;
    Trajectory trajectory, events;
    Alignment lastAlignment=Alignment::stretch;
    std::int64_t previousCycle = -1;
    std::array<float, 2> last{}, seamBias{};
    int seamLeft = 0, seamLength = 0;
    AuditionLayer lastLayer = AuditionLayer::all;
    void prepare(double r) {
        ridgeFilter=&RidgeFilter::shared();
        rate = std::isfinite(r) ? std::clamp(r, 1000., 768000.) : 48000.;
        for (int i = 0; i < B; ++i) {
            const double lo = std::max(3., double(noiseBandEdge(i))),
                         hi = std::min(rate * .499, double(noiseBandEdge(i + 1)));
            if (hi <= lo) {
                coeff[i] = {};
                continue;
            }
            // Bilinear prewarping of both band edges. For a TDF bandpass driven by
            // white noise the integral of the squared impulse response is b0.
            const double x = std::tan(std::numbers::pi * lo / rate),
                         y = std::tan(std::numbers::pi * hi / rate);
            const double prod = x * y, width = y - x, den = 1 + width + prod, b = width / den;
            coeff[i] = {float(b), float(2 * (prod - 1) / den), float((1 - width + prod) / den),
                        float(std::sqrt(3. / b))};
        }
        reset(1);
    }
    void reset(std::uint32_t seed) noexcept {
        remaining = 0;
        started = false;
        nextSample = -1;
        trajectory={}; events={};
        sourceLap={-1,-1};
        previousCycle = -1;
        seamLeft = seamLength = 0;
        last = {};
        seamBias = {};
        lastLayer = AuditionLayer::all;
        tones = bands = 0;
        oscill = {};
        refs = {};
        excitationBlend=0;measuredRoot={};excitationToken=0;
        ridge = {};
        cacheToken=0;
        noise = {};
        for (int i = 0; i < B; ++i) {
            auto s = seed + 0x9e3779b9u * unsigned(i + 1);
            s ^= s >> 16;
            s *= 0x85ebca6bu;
            s ^= s >> 13;
            noise[i].seed = s ? s : 1;
        }
    }
    static std::array<float, dimensionCount> weights(const PairModel& pair, const Settings& s) noexcept {
        std::array<float, dimensionCount> w{};
        for (std::size_t j = 0; j < w.size(); ++j)
            w[j] = valid(pair.inputs[0].get()) && valid(pair.inputs[1].get())
                       ? unit(s.detail[j].linked ? s.morph : s.detail[j].value)
                   : valid(pair.inputs[1].get()) ? 1.f
                                                 : 0.f;
        // Zero derivative at pure models, with unit slope by 2%. This removes
        // control hypersensitivity where a new partial first enters silence.
        for(auto& x:w)x=controlWeight(x);
        return w;
    }
    void targets(const PairModel& pair, const Settings& s, float note, const Clock& clock,
                 const std::array<float, dimensionCount>& w) noexcept {
        const auto& g = pair.geometry;
        Cursor c[2];
        const int first = g && g->flipped ? 1 : 0, second = 1 - first;
        for (int i = 0; i < 2; ++i) {
            const int ix = i ? second : first;
            c[i] = cursor(pair.inputs[ix].get(), g ? &g->shapes[ix] : nullptr, clock.cursor[ix]);
        }
        auto weight = [&](int dim) { return first ? 1.f - w[dim] : w[dim]; };
        for (int i = 0; i < 2; ++i) {
            const int ix = i ? second : first;
            const auto* m = pair.inputs[ix].get();
            if (valid(m) && m->activityKnown) {
                const double dt = s.alignment == Alignment::stretch
                                      ? double(m->sampleCount) / m->sampleRate / clock.total / rate
                                      : 1. / rate;
                const double local =
                    clock.cursor[ix] >= 0 ? std::round(clock.cursor[ix] * m->sampleRate) / m->sampleRate : -1;
                auto support = activity(m, local, dt, Q);
                if (!support.varies && support.constant == 0)
                    c[i] = {};
            }
        }
        const float tone = weight(0), pitch = weight(1), attack = weight(2), dynamics = weight(3),
                    texture = weight(4), stereo = weight(6);
        auto l = c[0].levels, r = c[1].levels;
        auto dynL=l,dynR=r;
        auto articulationClock=[&](int side,FrameSummary raw){
            int ix=side?second:first;
            const auto* m=pair.inputs[ix].get();const float amt=eventWeight(pair,ix,clock,s.alignment);
            if(!amt||!c[side].a)return raw;
            const double length=double(m->sampleCount)/m->sampleRate,ratio=length/clock.total;
            const double start=double(m->activeRanges.front().begin)/m->sampleRate;
            if(clock.age<start/ratio)return raw;
            // Keep the near-onset slope at source speed. Interpolate the
            // decay timescale logarithmically rather than dragging it over
            // the long donor. A sustained spectral loop need not re-attack
            // an independently selected one-shot dynamics shape.
            const auto dyn=absoluteDecay(*m,g->shapes[ix],clock.total,clock.age);
            raw.level=blend(raw.level,dyn.level,amt);raw.body=blend(raw.body,dyn.body,amt);
            return raw;
        };
        dynL=articulationClock(0,l);dynR=articulationClock(1,r);
        endWeight[first] = (1 - dynamics) * (dynL.body + 1.e-6f);
        endWeight[second] = dynamics * (dynR.body + 1.e-6f);
        // A silent side supplies zero energy, not a division-by-zero spectral shape.
        const float ca = dynL.body > eps ? dynL.level / dynL.body : dynR.body > eps ? dynR.level / dynR.body : 1;
        const float cb = dynR.body > eps ? dynR.level / dynR.body : ca;
        const float level = blend(dynL.body, dynR.body, dynamics) * blend(ca, cb, attack);
        const auto fraction = [](const FrameSummary& q) {
            return q.level > eps ? q.noise * q.noise / (q.level * q.level) : 0.f;
        };
        const float fa = l.level > eps ? fraction(l) : fraction(r), fb = r.level > eps ? fraction(r) : fa;
        const float nfrac = unit(blend(fa, fb, texture));
        const float tonalTarget = level * std::sqrt(1 - nfrac), noiseTarget = level * std::sqrt(nfrac);
        const float pitchA = ratio(s.roots[first], pair.inputs[first].get(), note, s.rootReference);
        const float pitchB = ratio(s.roots[second], pair.inputs[second].get(), note, s.rootReference);
        std::array<float,2> nativeClock{};
        const std::array<float,2> tune{pitchA,pitchB};
        std::array<float,2> coherent{};
        for(int side=0;side<2;++side){
            const int ix=side?second:first;
            const auto* m=pair.inputs[ix].get();auto& out=ridge[side];out.source=-1;
            out.targetNoise=noiseTarget;out.textureWeight=side?texture:1-texture;out.tune=tune[side];
            if(!m || !c[side].a)continue;
            const auto& z=c[side];
            const double speed=s.alignment==Alignment::stretch?
                (double(m->sampleCount)/m->sampleRate)/clock.total:1.;
            // Two clocks whose rates agree within a few cents can share
            // measured phase. Fade the correction; no hidden mode boundary
            // near either pure endpoint of a time warp.
            nativeClock[side]=m->activityKnown?unit(1.f-100.f*float(std::abs(std::log2(speed/tune[side])))):0.f;
            if(!m->ridges||m->ridges->samples.empty())continue;
            const float rms=blend(z.a->ridgeRms,z.b->ridgeRms,z.k);
            coherent[side]=z.levels.noise>eps?unit(rms*rms/(z.levels.noise*z.levels.noise)):0;
            const float dstPan=(!c[0].a||!c[1].a)?z.levels.pan:blend(l.pan,r.pan,stereo);
            const float dstCorr=(!c[0].a||!c[1].a)?z.levels.corr:blend(l.corr,r.corr,stereo);
            bindRidge(out,m,z,ix,clock.cursor[ix],speed,clock.time,dstPan,dstCorr);
        }
        const float diffuseGain=std::sqrt(std::max(0.f,1.f-blend(coherent[0],coherent[1],texture)));
        const bool uncertainPitch=s.detail[unsigned(Dimension::pitch)].linked &&
            pair.inputs[0]&&pair.inputs[1]&&pair.inputs[0]->activityKnown&&pair.inputs[1]->activityKnown&&
            pair.inputs[0]->detectedRoot<0&&pair.inputs[1]->detectedRoot<0;
        // A pitch-family scaffold is mandatory when no common F0 is available.
        // Transfer timbral energy between aligned frequency bands on the true
        // source trajectories rather than invent a misleading intermediate note.
        const bool scaffold=g&&g->relativeRoles;
        const LaneMap* map=g?&g->bLane:nullptr;
        if(scaffold){
            const int interval=std::clamp(int(std::lround(12*std::log2(pitchA/pitchB))),
                -PairGeometry::limit,PairGeometry::limit);
            map=&g->rootMap[size_t(interval+PairGeometry::limit)];
        }
        struct TonePoint {Point p{};float hz=0,magnitude=0,weight=0;};
        std::array<std::array<TonePoint,N>,2> local{};
        constexpr int limits=20;
        std::array<std::array<float,limits>,2> envelope{};
        auto bandCoord=[](float hz){return std::clamp(2.f*std::log2(std::max(20.f,hz)/40.f),0.f,float(limits-1));};
        auto envelopeAt=[](const auto& v,float k){int i=int(k);return blend(v[i],v[std::min(i+1,limits-1)],k-i);};
        if(scaffold){
            for(int side=0;side<2;++side){
                for(int j=0;j<N;++j){auto& x=local[side][j];x.p=point(c[side],j);
                    x.hz=x.p.hz*tune[side];x.magnitude=std::hypot(x.p.left,x.p.right)*.70710678f;
                    x.weight=c[side].levels.tonal>eps?x.magnitude/c[side].levels.tonal:0;
                    if(x.hz<=0||x.weight<=0)continue;
                    const float k=bandCoord(x.hz);const int b=int(k);const float power=x.weight*x.weight;
                    envelope[side][b]+=power*(1-(k-b));envelope[side][std::min(b+1,limits-1)]+=power*(k-b);
                }
                auto raw=envelope[side];for(int j=0;j<limits;++j)
                    envelope[side][j]=.50f*raw[j]+.23f*(raw[std::max(0,j-1)]+raw[std::min(limits-1,j+1)])+
                        .02f*(raw[std::max(0,j-2)]+raw[std::min(limits-1,j+2)]);
            }
        }
        // Per-source spectral shape, driven toward the shared envelope. Zero
        // influence is exactly identity; finite floor avoids amplifying weak
        // tails into new piercing peaks.
        auto recolor=[&](int side,const TonePoint& x){
            if(x.hz<=0)return 0.f;
            const float k=bandCoord(x.hz),a=envelopeAt(envelope[side],k),b=envelopeAt(envelope[1-side],k);
            const float amt=side?1-tone:tone;
            if(amt<=0 || c[1-side].levels.tonal<=eps)return 1.f;
            return std::sqrt(std::clamp(blend(a,b,amt)/(a+.025f)+.025f/(a+.025f),.10f,4.f));
        };
        const auto harmonic=excitation(pair,s,c,tune,first,pitch,tone);
        const float transition=std::min(1.f,float(Q/(.008*rate)));
        excitationBlend=started?blend(excitationBlend,harmonic.desired,transition):harmonic.desired;
        if(harmonic.desired<=0&&excitationBlend<1.e-5f)excitationBlend=0;
        if(harmonic.desired>=1&&excitationBlend>1-1.e-5f)excitationBlend=1;
        // If both local source clocks are silent, neither old nor new
        // representation can provide an excitation. Let their amplitudes
        // reach zero; never reuse an obsolete carrier.
        const float newShare=harmonic.carrier>0?excitationBlend:0.f, oldShare=1-newShare;
        std::array<bool,4*N> liveScaffold{};
        auto move=[&](int index,float hz,float amp,float gl,float gr,float phase,float delta,const PhaseRef& ref,float edge){
            auto& o=oscill[index];
            const bool sounding=amp>1e-9f&&hz>0;
            if(!o.live&&!sounding)return;
            if(!o.live){o.phase=std::fmod(double(phase)*tableN/tau+2*tableN,tableN);
                if(!started){o.l=gl;o.r=gr;}}
            if(ref.active&&edge>0){edge=edge*edge*(3-2*edge);
                const double error=std::remainder(o.phase-ref.phase,double(tableN));
                o.phase=std::fmod(ref.phase+(1-edge)*error+tableN,tableN);}
            const float space=std::remainder(delta,tau)*tableN/tau;
            o.spatial=std::remainder(o.spatial,float(tableN));
            if(!o.live)o.spatial=space;
            o.ds=sounding?std::remainder(space-o.spatial,float(tableN))/Q:0;
            o.dl=(gl-o.l)/Q;o.dr=(gr-o.r)/Q;
            const bool quietTail=(!ref.active&&edge>.9f&&std::abs(o.l)+std::abs(o.r)>16*(gl+gr+eps));
            if(sounding&&!quietTail)o.increment=std::min(double(hz)*tableN/rate,tableN*.499);
            o.live=sounding;liveScaffold[index]=true;
        };
        tones = 0;
        for (int j = 0; j < N; ++j) {
            auto& o = oscill[j];
            const int k=map?(*map)[j]:j;
            auto a = scaffold?local[0][j].p:point(c[0], j),
                 b = scaffold?local[1][k].p:point(c[1], k);

            const float aa = std::hypot(a.left, a.right) * .70710678f,
                        ba = std::hypot(b.left, b.right) * .70710678f;
            auto& refA = refs[0][j];
            auto& refB = refs[1][k];
            updateRef(refA, a, aa, a.hz * pitchA, rate,nativeClock[0]);
            updateRef(refB, b, ba, b.hz * pitchB, rate,nativeClock[1]);
            if (a.hz <= 0 && b.hz <= 0 && !o.live && (!scaffold||(!oscill[j+N].live&&!oscill[k+2*N].live)))
                continue;
            float na = l.tonal > eps ? aa / l.tonal : 0, nb = r.tonal > eps ? ba / r.tonal : 0;
            if (l.tonal <= eps)
                na = nb;
            if (r.tonal <= eps)
                nb = na;
            float sa = a.hz > 0   ? std::atan2(a.right, a.left)
                       : b.hz > 0 ? std::atan2(b.right, b.left)
                                  : .78539816f;
            float sb = b.hz > 0 ? std::atan2(b.right, b.left) : sa;
            const float pan = blend(sa, sb, stereo);
            float ga = tonalTarget * blend(na, nb, tone) * 1.41421356f;
            const float ha = a.hz * pitchA, hb = b.hz * pitchB;
            if(scaffold){
                // Common frequencies may phase-coherently fuse. Incompatible
                // harmonics/chord notes keep their original pitch trajectories.
                const float dist=ha>0&&hb>0?12*std::abs(std::log2(ha/hb)):100;
                float lock=unit((1.1f-dist)/.8f);lock=lock*lock*(3-2*lock);
                float wa=1-pitch,wb=pitch;
                if(l.tonal<=eps&&r.tonal>eps){wa=0;wb=1;}
                if(r.tonal<=eps&&l.tonal>eps){wa=1;wb=0;}
                // Pair root note phase-identity at 0/100, and no abrupt family
                // substitution just because another source gained a faint peak.
                const float massA=na*recolor(0,local[0][j])*std::sqrt(wa);
                const float massB=nb*recolor(1,local[1][k])*std::sqrt(wb);
                const float merged=blend(na,nb,tone);
                const float total=tonalTarget*1.41421356f;
                const float panA=pan,panB=pan;
                const float shift=a.hz<=0?b.delta:b.hz<=0?a.delta:angle(a.delta,b.delta,stereo);
                const float edge=unit(1.f-20.f*std::min(pitch,1-pitch));
                const float fuse=std::min(lock,4*pitch*(1-pitch));
                const float gaA=oldShare*total*massA*std::sqrt(1-fuse)*unit(float((rate*.498-ha)/(rate*.035)));
                const float gaB=oldShare*total*massB*std::sqrt(1-fuse)*unit(float((rate*.498-hb)/(rate*.035)));
                move(j+N,ha,gaA,gaA*std::cos(panA),gaA*std::sin(panA),a.phase,shift,refA,edge*(pitch<=.5f));
                move(k+2*N,hb,gaB,gaB*std::cos(panB),gaB*std::sin(panB),b.phase,shift,refB,edge*(pitch>=.5f));
                const float hz=ha>0&&hb>0?std::exp2(blend(std::log2(ha),std::log2(hb),pitch)):0;
                const float g=oldShare*total*merged*std::sqrt(fuse)*unit(float((rate*.498-hz)/(rate*.035)));
                move(j,hz,g,g*std::cos(pan),g*std::sin(pan),angle(a.phase,b.phase,tone),angle(a.delta,b.delta,stereo),refA,0);
                continue;
            }
            // There is no common F0 to interpolate in ambiguous/polyphonic
            // material. A tiny neighboring peak should not detune a strong
            // trajectory by half their separation. Use relative spectral mass
            // *within each source*, symmetrically; no tuning grid or default
            // preference for A. An explicit independent Pitch setting overrides.
            float travel=pitch;
            if(uncertainPitch && pitch>0 && pitch<1 && aa>eps && ba>eps){
                const float relative=std::clamp((nb+.005f)/(na+.005f),1.f/12.f,12.f);
                travel=pitch*relative/(1-pitch+pitch*relative);
            }
            const float hz = ha > 0 && hb > 0
                                 ? (pitch <= 0   ? ha
                                    : pitch >= 1 ? hb
                                                 : std::exp2(blend(std::log2(ha), std::log2(hb), travel)))
                                 : std::max(ha, hb);
            ga *= unit(float((rate * .498 - hz) / (rate * .035))) * oldShare;
            const float gl = ga * std::cos(pan), gr = ga * std::sin(pan);
            const bool sounding = ga > 1.e-9f && hz > 0;
            if (!o.live && !sounding)
                continue;
            if (!o.live) {
                const float phase = aa <= eps ? b.phase : ba <= eps ? a.phase : angle(a.phase, b.phase, tone);
                o.phase = std::fmod(double(phase) * tableN / tau + 2 * tableN, tableN);
                if (!started) {
                    o.l = gl;
                    o.r = gr;
                }
            }
            // Keep each model's independent pitch clock, not a second mixed signal.
            // At a nearly pure endpoint align the single output oscillator to that
            // source's phase even if the donor filled a gap between its two attacks.
            // The correction eases continuously to zero before the interior morph.
            const auto& ref = pitch < .5f ? refA : refB;
            float edge = unit(1.f - 20.f * std::min(pitch, 1 - pitch));
            if (ref.active && edge > 0) {
                edge = edge * edge * (3 - 2 * edge);
                double delta = std::remainder(o.phase - ref.phase, double(tableN));
                o.phase = std::fmod(ref.phase + (1 - edge) * delta + tableN, tableN);
            }
            // Phase is defined by a tracked point, not by an amplitude threshold.
            // A just-released loud stereo oscillator can still be fading for Q
            // samples: do not rotate that tail to an inaudible donor's phase.
            const float carry=float(o.spatial*tau/tableN);
            const float da=a.hz>0?a.delta:(o.live?carry:b.delta);
            const float db=b.hz>0?b.delta:(o.live?carry:a.delta);
            const float shift=angle(da,db,stereo);
            const float targetSpace = std::remainder(shift, tau) * tableN / tau;
            o.spatial = std::remainder(o.spatial, float(tableN));
            if (!o.live)
                o.spatial = targetSpace;
            o.ds = sounding ? std::remainder(targetSpace - o.spatial, float(tableN)) / Q : 0;
            o.dl = (gl - o.l) / Q;
            o.dr = (gr - o.r) / Q;
            const bool quietTail =
                (!(ref.active) && edge > .9f && std::abs(o.l) + std::abs(o.r) > 16 * (gl + gr + eps));
            if (sounding && !quietTail)
                o.increment = std::min(double(hz) * tableN / rate, tableN * .499);
            o.live = sounding;
            occupied[tones++] = j;
        }
        // A separate bank means harmonic order and native lane identities
        // cannot exchange phases when automated across a representation edge.
        // Complementary amplitude ramps keep the transition continuous.
        std::array<float,N> mixture{},carrierAnchor{};float energy=0,carrierAnchorSum=0;
        // With a projected polyphonic donor the user preferred the gentler
        // existing carrier color. Keep most of that known harmonic shape,
        // introduce a measured minority of newly excited donor orders, and
        // normalize within the one selected ladder. This is spectral-energy
        // regularization, never mixing raw outputs or foreign pitches.
        constexpr float projectedExcitation=.30f;
        const int mono=harmonic.known[0]!=harmonic.known[1]?(harmonic.known[0]?0:1):-1;
        if(newShare>0)for(int h=0;h<N;++h){
            const float aa=harmonic.represented[0]>eps?harmonic.order[0][h].mass/harmonic.represented[0]:
                           harmonic.represented[1]>eps?harmonic.order[1][h].mass/harmonic.represented[1]:0,
                        bb=harmonic.represented[1]>eps?harmonic.order[1][h].mass/harmonic.represented[1]:aa;
            mixture[h]=blend(aa,bb,tone);energy+=mixture[h];
            if(mono>=0){
                const auto& src=harmonic.order[mono][h];
                const float color=scaffold&&src.lane>=0?recolor(mono,local[mono][src.lane]):1.f;
                carrierAnchor[h]=src.mass*color*color;carrierAnchorSum+=carrierAnchor[h];
            }
        }
        if(mono>=0&&carrierAnchorSum>eps&&energy>eps){
            for(int h=0;h<N;++h)
                mixture[h]=blend(carrierAnchor[h]/carrierAnchorSum,mixture[h]/energy,projectedExcitation);
            energy=1;
        }
        for(int h=0;h<N;++h){
            const int slot=3*N+h;
            if(newShare<=0&&!oscill[slot].live)continue;
            const auto& a=harmonic.order[0][h];const auto& b=harmonic.order[1][h];
            const float da=a.mass>eps?a.detune/a.mass:0,db=b.mass>eps?b.detune/b.mass:0;
            const float hz=harmonic.carrier*(h+1)*std::exp2(blend(da,db,pitch));
            const float amp=energy>eps?newShare*2*tonalTarget*std::sqrt(mixture[h]/energy)*
                                        unit(float((rate*.498-hz)/(rate*.035))):0;
            const float pa=a.mass>eps?std::atan2(std::sqrt(a.rr),std::sqrt(a.ll)):harmonic.globalPan[0],
                        pb=b.mass>eps?std::atan2(std::sqrt(b.rr),std::sqrt(b.ll)):harmonic.globalPan[1];
            const float pan=blend(pa,pb,stereo);
            // A missing destination harmonic inherits donor *relative*
            // harmonic phase on the selected carrier, not the donor's note
            // frequency or absolute phase clock.
            const float phA=a.mass>eps?a.phase:std::remainder(harmonic.rootPhase[0]*(h+1)+
                (b.mass>eps?b.phase-harmonic.rootPhase[1]*(h+1):0),tau),
                        phB=b.mass>eps?b.phase:std::remainder(harmonic.rootPhase[1]*(h+1)+
                (a.mass>eps?a.phase-harmonic.rootPhase[0]*(h+1):0),tau);
            const float delta=angle(a.mass>eps?a.delta:harmonic.globalDelta[0],
                                    b.mass>eps?b.delta:harmonic.globalDelta[1],stereo);
            const int selected=pitch<.5f?0:1, lane=harmonic.order[selected][h].lane;
            PhaseRef none;
            const auto& ref=lane>=0&&harmonic.known[selected]?refs[selected][lane]:none;
            move(slot,hz,amp,amp*std::cos(pan),amp*std::sin(pan),angle(phA,phB,tone),delta,ref,
                 (1-newShare)*(1-2*std::min(pitch,1-pitch)));
        }
        if(scaffold){for(int j=0;j<4*N;++j)if(liveScaffold[j])occupied[tones++]=j;}
        else{for(int j=3*N;j<4*N;++j)if(liveScaffold[j])occupied[tones++]=j;}
        bands = 0;
        if (g && !g->shapes[0].anyNoise && !g->shapes[1].anyNoise) {
            remaining = Q;
            started = true;
            return;
        }
        // Transport residual-band mass, not band amplitudes. Narrow noise at 400 Hz
        // and 7 kHz moves to an intermediate band instead of leaving two fixed peaks.
        struct Bin {
            float mass = 0, pan = 0, corr = 0;
        };
        std::array<std::array<Bin, B>, 2> src{};
        std::array<float, 2> sums{};
        for (int side = 0; side < 2; ++side) {
            const auto& z = c[side];
            if (!z.a)
                continue;
            for (int i = 0; i < B; ++i) {
                const float ll = blend(z.a->noiseLeft[i], z.b->noiseLeft[i], z.k);
                const float rr = blend(z.a->noiseRight[i], z.b->noiseRight[i], z.k);
                auto& bin = src[side][i];
                bin.mass = ll * ll + rr * rr;
                sums[side] += bin.mass;
                if (bin.mass > 0)
                    bin.pan = std::atan2(rr, ll);
                bin.corr =
                    std::clamp(blend(z.a->noiseCorrelation[i], z.b->noiseCorrelation[i], z.k), -1.f, 1.f);
            }
            if (sums[side] > 1.e-16f)
                for (auto& x : src[side])
                    x.mass /= sums[side];
        }
        if (sums[0] <= 1.e-16f)
            src[0] = src[1];
        if (sums[1] <= 1.e-16f)
            src[1] = src[0];
        struct Cov {
            float ll = 0, rr = 0, lr = 0;
        };
        std::array<Cov, B> dest{};
        // Endpoint covariance is known directly. Near an endpoint regularize the
        // mass sweep against it: rounding tiny CDF segments must not create spurious
        // cross-channel decorrelation in an otherwise perfectly stereo-locked source.
        auto anchor = [&](int side) {
            float u = unit(1 - std::max(side ? 1 - texture : texture, side ? 1 - stereo : stereo) / .025f);
            return u * u * (3 - 2 * u);
        };
        float aCov = anchor(0), bCov = anchor(1), covWeight = std::max(aCov, bCov);
        std::array<Cov, B> native{};
        if (covWeight > 0) {
            const auto& bank = src[aCov > bCov ? 0 : 1];
            for (int i = 0; i < B; ++i) {
                const auto& v = bank[i];
                const float a = std::cos(v.pan), b = std::sin(v.pan);
                native[i] = {2 * v.mass * a * a, 2 * v.mass * b * b, 2 * v.mass * a * b * v.corr};
            }
        }

        int ia = 0, ib = 0;
        while (ia < B && ib < B) {
            auto& x = src[0][ia];
            auto& y = src[1][ib];
            if (x.mass <= 1.e-9f) {
                ++ia;
                continue;
            }
            if (y.mass <= 1.e-9f) {
                ++ib;
                continue;
            }
            const float dw = std::min(x.mass, y.mass);
            x.mass -= dw;
            y.mass -= dw;
            const float at = blend(float(ia), float(ib), texture);
            const int lower = std::clamp(int(at), 0, B - 1), upper = std::min(lower + 1, B - 1);
            const float pan = blend(x.pan, y.pan, stereo), pl = std::cos(pan), pr = std::sin(pan);
            const float rho = blend(x.corr, y.corr, stereo);
            auto scatter = [&](int i, float wt) {
                auto& dst = dest[i];
                wt *= 2 * dw;
                dst.ll += wt * pl * pl;
                dst.rr += wt * pr * pr;
                dst.lr += wt * pl * pr * rho;
            };
            scatter(lower, 1 - (at - lower));
            scatter(upper, at - lower);
        }
        for (int i = 0; i < B; ++i) {
            auto& n = noise[i];
            auto& d = dest[i];
            if (covWeight > 0) {
                d.ll = blend(d.ll, native[i].ll, covWeight);
                d.rr = blend(d.rr, native[i].rr, covWeight);
                d.lr = blend(d.lr, native[i].lr, covWeight);
            }
            // Run the independent noise excitations on sample time: an inaudible
            // donor band must never advance (or pause) another band's noise phase.
            const float mag = noiseTarget * diffuseGain * coeff[i].norm;
            const float gl = mag * std::sqrt(d.ll), gr = mag * std::sqrt(d.rr);
            const float rho =
                d.ll * d.rr > 1.e-24f ? std::clamp(d.lr / std::sqrt(d.ll * d.rr), -1.f, 1.f) : 0.f;
            const float nr = gr * rho, ns = gr * std::sqrt(std::max(0.f, 1 - rho * rho));
            if (!started) {
                n.l = gl;
                n.r = nr;
                n.s = ns;
            }
            n.dl = (gl - n.l) / Q;
            n.dr = (nr - n.r) / Q;
            n.ds = (ns - n.s) / Q;
            noisy[bands++] = i;
        }
        remaining = Q;
        started = true;
    }
    void run(const PairModel& pair,StereoOut out, int offset, int size, AuditionLayer layer) noexcept {
        const bool hearTonal = layer == AuditionLayer::all || layer == AuditionLayer::body;
        const bool hearNoise = layer == AuditionLayer::all || layer == AuditionLayer::noise;
        // Lane-major buffers vectorize the mix, and a silent lane runs no oscillators.
        for (int j = 0; j < tones; ++j) {
            auto& o = oscill[occupied[j]];
            for (int h = offset; h < offset + size; ++h) {
                if (hearTonal) {
                    out.left[h] += o.l * cosine.at(o.phase);
                    out.right[h] += o.r * cosine.at(o.phase + o.spatial);
                }
                o.spatial += o.ds;
                o.l += o.dl;
                o.r += o.dr;
                o.phase += o.increment;
                if (o.phase >= tableN)
                    o.phase -= tableN;
            }
        }
        for (int j = 0; j < bands; ++j) {
            int k = noisy[j];
            auto& n = noise[k];
            auto& f = coeff[k];
            for (int h = offset; h < offset + size; ++h) {
                const auto x = n.white(), y = n.white();
                const float p = n.sample(0, x, f), q = n.sample(1, y, f);
                if (hearNoise) {
                    out.left[h] += n.l * p;
                    out.right[h] += n.r * p + n.s * q;
                }
                n.l += n.dl;
                n.r += n.dr;
                n.s += n.ds;
            }
        }
        for(auto& h:ridge){
            // Even when a newly wrapped frame is silent, drain only this
            // layer’s tiny correction. A fresh target must not discard the
            // last actually emitted sample at an exact Q boundary.
            auto mixRidge=[&](int j,float l,float r){
                if(h.wrapLeft){
                    const float u=float(h.wrapLeft)/h.wrapSize, old=u*u*(3-2*u);
                    l=std::lerp(l,h.beforeWrap[0],old); r=std::lerp(r,h.beforeWrap[1],old); --h.wrapLeft;
                }
                h.last={l,r};out.left[j]+=l;out.right[j]+=r;
            };
            if(h.source<0){
                if(hearNoise&&h.wrapLeft)for(int j=offset;j<offset+size&&h.wrapLeft;++j)mixRidge(j,0,0);
                if(!h.wrapLeft||!hearNoise)h.last={};
                if(!hearNoise)h.wrapLeft=0;
                continue;
            }
            const auto* model=pair.inputs[h.source].get();
            if(!model || !model->ridges)continue;
            const auto& ridges=*model->ridges;
            auto add=[&](int j,const RidgeFilter::Frame& x){
                mixRidge(j,h.gain*(h.image.ll*x[0]+h.image.lr*x[1]),
                          h.gain*(h.image.rl*x[0]+h.image.rr*x[1]));
            };
            const double slip=(h.pitch-h.step)/h.phaseStep;
            const auto* shape=pair.geometry?&pair.geometry->shapes[h.source]:nullptr;
            const bool supportNeeded=shape&&!shape->ridgeSupport.empty()
                ?h.decodedScale*shape->ridgeSupportMax>h.modelNoise:true;
            // Keep the exact native read path unless a transferred level
            // amplifies a carrier whose support outgrows its Q-held frame.
            // Under a pitch/time warp, the
            // two grain readheads may be several ms on either side of the
            // nominal model frame. Normalize *each* carrier against its
            // actual decoded energy support before windowing, in the same
            // units as the source model noise. The note’s requested level,
            // Texture weight, stereo matrix and continuous phase are unchanged.
            const auto normalize=[&](RidgeFilter::Frame x,double position) noexcept {
                if(!supportNeeded)return x;
                float support=0;
                if(shape&&!shape->ridgeSupport.empty())
                    support=decodedSupport(*shape,position);
                else {
                    // Geometry-less direct DSP callers are unusual; give them
                    // the same bounded support estimate without allocation.
                    const int center=int(std::floor(position/ResidualRidges::decimation));
                    const int radius=std::max(32,int(.004*model->sampleRate/ResidualRidges::decimation));
                    const int lo=std::max(0,center-radius),hi=std::min(int(ridges.samples.size()),center+radius+1);
                    double sum=0;
                    for(int i=lo;i<hi;++i){
                        const auto q=ridges.samples[size_t(i)];
                        const double l=ridgeFilter->levels[std::uint8_t(q[0])],r=ridgeFilter->levels[std::uint8_t(q[1])];
                        sum+=.5*(l*l+r*r);
                    }
                    if(hi>lo)support=float(std::sqrt(sum/(hi-lo)));
                }
                const float energy=support*h.decodedScale;
                if(energy>h.modelNoise){
                    const float correction=h.modelNoise/energy;
                    x[0]*=correction;x[1]*=correction;
                }
                return x;
            };
            if(hearNoise && std::abs(slip)<.0001){
                const bool normalizing=supportNeeded && std::abs(h.gain)>h.decodedScale;
                for(int j=offset;j<offset+size;++j){
                    auto x=ridgeFilter->at(ridges,h.windows[0],h.pos,h.bank,h.bankMix);
                    if(normalizing)x=normalize(x,h.pos);
                    add(j,x); h.pos+=h.step;
                }
            }else if(hearNoise)
                for(int j=offset;j<offset+size;++j){
                    const double a=h.phase,b=a<.5?a+.5:a-.5;
                    const float u=float(1-2*std::abs(a-.5)),v=u*u*(3-2*u);
                    const double px=h.pos+(a-.5)*slip,py=h.pos+(b-.5)*slip;
                    const auto x=normalize(ridgeFilter->at(ridges,h.windows[0],px,h.bank,h.bankMix),px);
                    const auto y=normalize(ridgeFilter->at(ridges,h.windows[1],py,h.bank,h.bankMix),py);
                    add(j,{blend(y[0],x[0],v),blend(y[1],x[1],v)});
                    h.pos+=h.step;h.phase+=h.phaseStep;if(h.phase>=1)h.phase-=1;
                }
            else {h.pos+=size*h.step;h.last={};h.wrapLeft=0;}
        }
        for (auto& side : refs)
            for (auto& r : side)
                if (r.active)
                    r.phase = std::fmod(r.phase + size * r.inc, tableN);
        remaining -= size;
    }
};
HybridVoice::HybridVoice() : p(std::make_unique<Impl>()) { p->prepare(48000); }
HybridVoice::~HybridVoice() = default;
void HybridVoice::prepare(double rate) { p->prepare(rate); }
void HybridVoice::reset(std::uint32_t seed) noexcept { p->reset(seed); }
bool HybridVoice::render(const PairModel& pair, const Settings& s, const NoteControl& note,
                         StereoOut out) noexcept {
    if (!out.left || !out.right || out.count < 0)
        return false;
    std::fill_n(out.left, out.count, 0.f);
    std::fill_n(out.right, out.count, 0.f);
    // Pair/model ownership ends when render returns, even if a control quantum
    // spans two callbacks. Rebind every cached residual window to this call.
    const auto token=pair.geometry?pair.geometry->cacheToken:0;
    const bool rebound=token!=p->cacheToken;
    if(!token || rebound){
        for(auto& side:p->ridge)for(auto& window:side.windows)window.begin=std::numeric_limits<int>::min()/2;
        p->cacheToken=token;
    }
    auto w = Impl::weights(pair, s);
    int done = 0;
    const double request =
        std::isfinite(note.ageSeconds) ? std::max(0., double(note.ageSeconds) * p->rate) : 0;
    const double epsilon = std::max(1., std::numeric_limits<float>::epsilon() * request);
    const double first = p->nextSample >= 0 && std::abs(request - p->nextSample) <= epsilon
                             ? p->nextSample
                             : std::round(request);
    const bool reposition=first!=p->nextSample || rebound || s.alignment!=p->lastAlignment;
    if (reposition){
        p->remaining=0; p->sourceLap={-1,-1};
        for(auto& h:p->ridge)h.wrapLeft=0;
    }
    p->nextSample = first + out.count;
    const double age = first / p->rate;
    const double period = 1. / p->rate;
    const auto span=clockSpan(pair,s,w[5]);
    p->trajectory.bind(span.total,age,w[5],reposition);
    // A long planned Time lifetime must not postpone the short model's
    // selected attack beyond the user's Gate. The event playhead advances at
    // the instantaneous Timing rate, causally integrated; sustained body and
    // retirement continue following the bounded planned duration. Explicit
    // regions repeat their shared timeline and must not get an extra clock.
    ClockSpan eventSpan=span;
    if(s.alignment==Alignment::stretch && s.playback!=Playback::sustainLoop)
        eventSpan.total=span.duration(s.alignment,w[5]);
    p->events.bind(eventSpan.total,age,w[5],reposition);
    p->lastAlignment=s.alignment;
    // Free and input Loop retain their native time axis, irrespective of how
    // Timing weights select the note lifetime. Only Stretch rescales cursors.
    const double offset=s.alignment==Alignment::stretch?p->trajectory.offset:0;

    while (done < out.count) {
        auto clock = clocks(span,s,age+done*period,offset);
        if (!clock.alive)
            return false;
        if (!p->remaining)
            p->targets(pair, s, note.midi, clock, w);
        int step = std::min(p->remaining, out.count - done);
        const auto samplesTo = [&](double t) {
            return int(std::min(double(step), std::max(1., std::ceil(t * p->rate - 1.e-6))));
        };
        if (s.playback != Playback::sustainLoop)
            step = samplesTo(clock.total - clock.time);
        else {
            auto lo = std::min(.99, double(unit(s.loopStart))),
                 hi = std::clamp(double(unit(s.loopEnd)), lo + .001, 1.);
            step = samplesTo(hi * clock.total - clock.time);
        }
        if (s.alignment == Alignment::loop)
            for (int i = 0; i < 2; ++i)
                if (valid(pair.inputs[i].get())) {
                    auto& m = *pair.inputs[i];
                    step = samplesTo(double(m.sampleCount) / m.sampleRate - clock.cursor[i]);
                }
        if(s.alignment==Alignment::loop)p->wrapRidges(pair,clock,note.layer,w);
        p->run(pair,out, done, step, note.layer);
        // The same absolute-time taper applies in solo/pair and in every block partition.
        // Never allow the discontinuity of truncating a nonzero model at its natural end.
        if (s.playback != Playback::sustainLoop) {
            auto fade = [](double length, double t, double period) {
                return length > .003 ? unit(float((length - t - period) / .0015)) : (t < length ? 1.f : 0.f);
            };
            double lengths[2]{};
            for (int i = 0; i < 2; ++i)
                if (valid(pair.inputs[i].get()))
                    lengths[i] = double(pair.inputs[i]->sampleCount) / pair.inputs[i]->sampleRate;
            bool tails = clock.total - clock.time < .0015 + step * period;
            if (s.alignment == Alignment::free)
                for (int i = 0; i < 2; ++i)
                    tails |= lengths[i] - clock.time < .0015 + step * period;
            if (tails)
                for (int j = 0; j < step; ++j) {
                    const double t = clock.time + j * period;
                    float gain = fade(clock.total, t, period);
                    if (s.alignment == Alignment::free) {
                        const float norm = p->endWeight[0] + p->endWeight[1];
                        if (norm > 0)
                            gain = std::min(gain, (p->endWeight[0] * fade(lengths[0], t, period) +
                                                   p->endWeight[1] * fade(lengths[1], t, period)) /
                                                      norm);
                    }
                    out.left[done + j] *= gain;
                    out.right[done + j] *= gain;
                }
        }
        std::array<ActivityWindow, 2> activityGate{};
        for (int i = 0; i < 2; ++i) {
            const auto* m = pair.inputs[i].get();
            if (!valid(m)) {
                activityGate[i].constant = 0;
                continue;
            }
            const double dt = s.alignment == Alignment::stretch
                                  ? double(m->sampleCount) / m->sampleRate / clock.total * period
                                  : period;
            activityGate[i] = activity(m, clock.cursor[i], dt, step);
        }
        if (activityGate[0].varies || activityGate[1].varies || activityGate[0].constant != 1 ||
            activityGate[1].constant != 1) {
            const float norm = p->endWeight[0] + p->endWeight[1];
            if (norm > 0)
                for (int j = 0; j < step; ++j) {
                    const float gain =
                        (p->endWeight[0] * activityGate[0].at(j) + p->endWeight[1] * activityGate[1].at(j)) /
                        norm;
                    out.left[done + j] *= gain;
                    out.right[done + j] *= gain;
                }
        }
        if (note.layer == AuditionLayer::all || note.layer == AuditionLayer::attack)
        {
            // Keep a single ordered schedule at note onset. Its continuous
            // progress may accelerate or slow, but neither a later target
            // length nor a moving landmark can replay/drop a traversed hit.
            const bool separate=s.alignment==Alignment::stretch && s.playback!=Playback::sustainLoop;
            const bool different=separate &&
                (eventSpan.total!=clock.total || p->events.offset!=offset);
            auto ac=different?clocks(eventSpan,s,age+done*period,p->events.offset):clock;
            const auto& tr=separate?p->events:p->trajectory;
            if(ac.alive){
                if(s.alignment==Alignment::stretch && pair.geometry && !pair.geometry->attacks.empty() &&
                   (w[5]!=tr.attackLayout || ac.total!=tr.attackSpan)){
                    auto aw=w; aw[5]=tr.attackLayout;
                    const double scale=tr.attackSpan/ac.total;
                    ac.total=tr.attackSpan; ac.time*=scale;
                    renderAttacks(pair,ac,s.alignment,aw,period*scale,out,done,step);
                }else renderAttacks(pair,ac,s.alignment,w,period,out,done,step);
            }
        }
        // A loop may cut directly through a measured attack. Cancel only the wrap's
        // sample discontinuity and release the correction with zero end slopes.
        // Region markers, period, first traversal, natural attacks and oscillator phase
        // are unchanged; the correction cannot overlap more than a quarter of a loop.
        if (s.playback == Playback::sustainLoop) {
            if (p->previousCycle >= 0 && clock.cycle != p->previousCycle && p->lastLayer == note.layer) {
                p->seamLength = std::max(1, int(std::min(.0025 * p->rate, .25 * clock.loopPeriod * p->rate)));
                p->seamLeft = p->seamLength;
                p->seamBias = {p->last[0] - out.left[done], p->last[1] - out.right[done]};
            }
            p->previousCycle = clock.cycle;
            p->lastLayer = note.layer;
            for (int j = 0; j < step && p->seamLeft > 0; ++j) {
                const float u = float(p->seamLeft) / p->seamLength, k = u * u * (3 - 2 * u);
                out.left[done + j] += k * p->seamBias[0];
                out.right[done + j] += k * p->seamBias[1];
                --p->seamLeft;
            }
            p->last = {out.left[done + step - 1], out.right[done + step - 1]};
        } else {
            p->previousCycle = -1;
            p->seamLeft = 0;
        }
        done += step;
    }
    return clocks(span,s,age+done*period,offset).alive;
}
} // namespace morph::instrument
