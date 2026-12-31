#pragma once
#include "editor-host.h"
#include "phrase-render.h"
namespace morph::instrument {
inline Wave makeWave(const Audio& a) {
    Wave w;int n=a.frames();if(n<=0)return w;w.valid=true;
    for(size_t k=0;k<w.bins;++k){const auto i=int(k*size_t(n)/w.bins),j=std::min(n,std::max(i+1,int((k+1)*size_t(n)/w.bins)));
        float lo=1e20f,hi=-1e20f;for(int z=i;z<j;++z){lo=std::min({lo,a.ch[0][z],a.ch[1][z]});hi=std::max({hi,a.ch[0][z],a.ch[1][z]});}w.lo[k]=lo;w.hi[k]=hi;}
    return w;
}
}
