#pragma once
#include "../../model.h"
#include <vector>
#include "fourier-table.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>

namespace morph::structural::factor {
using Row = std::vector<float>;
inline constexpr int fftSize=2048,hop=512,bins=fftSize/2+1;
inline constexpr float sigma=float(fftSize)/7.f;
using Complex=std::complex<float>;
using Packed=std::array<Complex,fftSize>;
using Channels=std::array<std::array<Complex,bins>,2>;
inline constexpr float pi=std::numbers::pi_v<float>,tau=2*pi;
inline float energyBin(Complex l,Complex r){return std::sqrt(std::norm(l)+std::norm(r));}
struct Fourier {
    std::array<int,fftSize> reverse{};
    std::array<float,fftSize> window{}, synthesis{};
    std::array<Complex,fftSize/2> rot{};
    Fourier(){
        for(int i=1;i<fftSize;++i)reverse[i]=(reverse[i>>1]>>1)|((i&1)*(fftSize/2));
        static_assert(fftSize==2048);
        for(int k=0;k<fftSize/2;++k)rot[k]={fourier_tables::value(fourier_tables::twiddleBits[2*k]),fourier_tables::value(fourier_tables::twiddleBits[2*k+1])};
        // Exact dual of this truncated Gaussian for fourfold overlap; required
        // even at the edges, where reads are padded with silence.
        for(int i=0;i<fftSize;++i)window[i]=fourier_tables::value(fourier_tables::windowHalfBits[std::min(i,fftSize-i)]);
        for(int i=0;i<hop;++i){float sum=0;for(int j=i;j<fftSize;j+=hop)sum+=window[j]*window[j];
            for(int j=i;j<fftSize;j+=hop)synthesis[j]=window[j]/(fftSize*sum); }
    }
    void fft(Packed&z,bool inverse)const{
        for(int i=0;i<fftSize;++i)if(reverse[i]>i)std::swap(z[i],z[reverse[i]]);
        for(int len=2;len<=fftSize;len*=2){int half=len/2,stride=fftSize/len;
            for(int j=0;j<half;++j){Complex w=inverse?std::conj(rot[j*stride]):rot[j*stride];
                for(int k=j;k<fftSize;k+=len){auto u=z[k],v=w*z[k+half];z[k]=u+v;z[k+half]=u-v;}}}
    }
    void read(const Audio& a,int center,Packed& z)const{
        const int base=center-fftSize/2;
        for(int i=0;i<fftSize;++i){int k=base+i;z[i]=k>=0&&k<a.frames()?Complex{a.ch[0][k]*window[i],a.ch[1][k]*window[i]}:Complex{};}
        fft(z,false);
    }
    void transform(const Audio& a,int center,Packed& z,Channels& ch,Row& mag)const{
        read(a,center,z);
        for(int k=0;k<bins;++k){
            const auto v=z[k],u=std::conj(z[(fftSize-k)%fftSize]);
            const auto sign=(k&1)?-.5f:.5f; // frequency phase now refers to the window center
            ch[0][k]=(v+u)*sign; ch[1][k]=(v-u)*Complex(0,-sign);
            mag[k]=energyBin(ch[0][k],ch[1][k]);
        }
    }
    void add(Audio& out,int center,const Channels& ch,Packed& z) const {
        for(int k=0;k<bins;++k){const float sign=(k&1)?-1.f:1.f;
            const auto l=ch[0][k]*sign,r=ch[1][k]*sign;
            if(k==0||k==fftSize/2){z[k]={l.real(),r.real()};continue;}
            const Complex ir(-r.imag(),r.real());z[k]=l+ir;z[fftSize-k]=std::conj(l-ir);
        }
        fft(z,true);const int offset=center-fftSize/2;
        for(int i=std::max(0,-offset),j=std::min(fftSize,out.frames()-offset);i<j;++i){
            const float g=synthesis[i];out.ch[0][offset+i]+=g*z[i].real();out.ch[1][offset+i]+=g*z[i].imag();
        }
    }
};
}
