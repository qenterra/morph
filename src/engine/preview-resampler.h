#pragma once
#include "../model.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace morph::detail {
// Prepared outside processBlock. The stereo-linked table is read-only while
// playing. File output always remains at 48 kHz; this sampler is audition only.
class PreviewResampler {
    static constexpr int taps=64, phases=256;
    std::array<std::array<float,taps>,phases+1> kernel{};
    bool direct=true;
public:
    void prepare(double host) noexcept{
        direct=host==rate;if(direct)return;
        // Allow a transition below the destination Nyquist when decimating.
        const double cut=host<rate?std::max(.000001,host/double(rate)*.945):1.;
        constexpr double pi=std::numbers::pi_v<double>;
        for(int p=0;p<=phases;++p){
            const double frac=double(p)/phases;double sum=0;
            for(int j=0;j<taps;++j){
                const double t=j-(taps/2-1)-frac,u=t/(taps/2);
                const double w=std::abs(u)>=1?0.:.42+.5*std::cos(pi*u)+.08*std::cos(2*pi*u);
                const double h=w*(std::abs(t)<1e-15?cut:std::sin(pi*cut*t)/(pi*t));
                kernel[p][j]=float(h);sum+=h;
            }
            if(sum!=0)for(auto& gain:kernel[p])gain=float(gain/sum);
        }
    }
    void stereo(const Audio& a,int i,float fraction,float& left,float& right) const noexcept{
        if(direct){left=a.ch[0][i];right=a.ch[1][i];return;}
        const float u=fraction*phases;const int p=std::clamp(int(u),0,phases-1);
        const float f=u-p;const int start=i-(taps/2-1);
        const int lo=std::max(0,-start),hi=std::min(taps,a.frames()-start);
        float l=0,r=0;for(int j=lo;j<hi;++j){
            const float h=kernel[p][j]+f*(kernel[p+1][j]-kernel[p][j]);
            l+=h*a.ch[0][j+start];r+=h*a.ch[1][j+start];}
        left=l;right=r;
    }
};
}
