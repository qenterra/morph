#pragma once
#include "contract.h"
#include <numbers>
#include <stdexcept>
#include <unordered_map>
namespace morph::instrument {
inline SourceEdit sanitizeEdit(SourceEdit e) noexcept {
 auto safe=[](float x,float a,float b,float fallback){return std::isfinite(x)?std::clamp(x,a,b):fallback;};
 e.attackDb=safe(e.attackDb,-24,12,0);e.fadeInMs=safe(e.fadeInMs,0,500,0);
 auto curve=[&](SourceCurve& c,float range){c.time.front()=0;c.time.back()=1;
  for(size_t i=1;i<4;i++)c.time[i]=safe(c.time[i],c.time[i-1]+.005f,1-float(4-i)*.005f,float(i)*.25f);
  for(auto& n:c.value)n=safe(n,-range,range,0);
 };curve(e.pitch,12);curve(e.dynamics,18);return e;
}
inline float curveValue(const SourceCurve& c,float t)noexcept{
 for(size_t i=1;i<c.time.size();++i) if(t<=c.time[i])return std::lerp(c.value[i-1],c.value[i],std::clamp((t-c.time[i-1])/(c.time[i]-c.time[i-1]),0.f,1.f));
 return c.value.back();
}
inline SourceProfile sourceProfile(const SourceModel& m) {
 SourceProfile p;const auto n=m.frames.size();if(!n)return p;
 for(size_t b=0;b<64;b++){size_t lo=b*n/64,hi=std::min(n,std::max(lo+1,(b+1)*n/64));double square=0,pitch=0,weight=0;
   for(size_t j=lo;j<hi;++j){const auto& f=m.frames[j];square+=f.rms*f.rms;p.onset[b]=std::max(p.onset[b],f.onset);
    if(f.pitchClass==PitchClass::monophonic&&f.f0Hz>0&&f.pitchConfidence>0){const double w=f.pitchConfidence*std::max(f.rms,.00001f);pitch+=w*(69.+12.*std::log2(f.f0Hz/440.));weight+=w;}}
   p.levelDb[b]=std::max(-120.f,float(10.*std::log10(std::max(1e-12,square/(hi-lo)))));if(weight>0)p.pitchMidi[b]=float(pitch/weight);}
 return p;
}
inline ModelPtr editModel(const ModelPtr& source,SourceEdit e,const Cancel& stop={}) {
 if(!source)return {};e=sanitizeEdit(e);
 const bool pitch=std::any_of(e.pitch.value.begin(),e.pitch.value.end(),[](float f){return f!=0;});
 const bool dyn=std::any_of(e.dynamics.value.begin(),e.dynamics.value.end(),[](float f){return f!=0;});
 if(!pitch&&!dyn&&e.attackDb==0&&e.fadeInMs==0)return source;
 auto m=std::make_shared<SourceModel>(*source);const float duration=float(std::max(m->sampleCount-1,1));const float fade=e.fadeInMs*.001f*m->sampleRate;
 auto timing=[&](int sample){return std::clamp(sample/duration,0.f,1.f);};
 auto gain=[&](int sample){const float d=dyn?std::pow(10.f,curveValue(e.dynamics,timing(sample))*.05f):1.f;return d*(fade>0?std::clamp(sample/fade,0.f,1.f):1.f);};
 const float attackGain=std::pow(10.f,e.attackDb*.05f);constexpr double tau=2*std::numbers::pi_v<double>;
 struct Phase {double rotation=0,shift=0;int sample=-1;};std::unordered_map<std::uint32_t,Phase> phase;
 for(size_t j=0;j<m->frames.size();++j){if((j&127)==0&&stop&&stop())throw std::runtime_error("Cancelled");
   auto& f=m->frames[j];const int time=int(j)*m->hop;const float a=gain(time)*std::lerp(1.f,attackGain,std::clamp(f.onset,0.f,1.f));
   const float ratio=pitch?std::exp2(curveValue(e.pitch,timing(time))/12.f):1.f;
   f.ridgeRms*=a;f.ridgeGain*=a;f.ridgePitch*=ratio;
   f.rms*=a;f.f0Hz*=ratio;for(size_t k=0;k<bandCount;k++){f.noiseLeft[k]*=a;f.noiseRight[k]*=a;}
   for(int k=0;k<f.used;++k){auto& h=f.partial[k];h.left*=a;h.right*=a;
     if(!pitch)continue;double delta=(ratio-1)*h.hz;auto& state=phase[h.track];
     if(state.sample>=0){state.rotation=std::remainder(state.rotation+tau*(state.shift+delta)*.5*(time-state.sample)/m->sampleRate,tau);}
     state.sample=time;state.shift=delta;h.phaseLeft=float(std::remainder(h.phaseLeft+state.rotation,tau));h.phaseRight=float(std::remainder(h.phaseRight+state.rotation,tau));h.hz*=ratio;
     if(h.hz>=.49f*m->sampleRate)h.left=h.right=0;
   }
 }
 for(auto& atom:m->transientAtoms){if(stop&&stop())throw std::runtime_error("Cancelled");for(size_t i=0;i<atom.pcm.size();++i){auto a=gain(atom.start+int(i))*attackGain;atom.pcm[i][0]*=a;atom.pcm[i][1]*=a;}}
 return m;
}
}
