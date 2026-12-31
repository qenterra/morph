#include "../src/instrument/source-edit.h"
#include <cassert>
#include <limits>
#include <iostream>
using namespace morph::instrument;
int main(){
 morph::Audio a;for(auto& channel:a.ch){channel.resize(24000);for(int i=0;i<24000;++i)channel[i]=.3f*std::sin(float(2*std::numbers::pi_v<double>*220*i/48000));}
 auto m=analyze(a);assert(m&&editModel(m,{}).get()==m.get());
 auto f=sourceProfile(*m);std::cout<<"Input midpoint: MIDI "<<f.pitchMidi[20]<<", level "<<f.levelDb[20]<<" dBFS\n"<<std::flush;assert(f.pitchMidi[20]>56.8f&&f.pitchMidi[20]<57.2f&&f.levelDb[20]<-5.f);
 SourceEdit e;e.pitch.value.fill(12);e.dynamics.value.fill(-6.0206f);auto edited=editModel(m,e);
 assert(edited.get()!=m.get()&&edited->detectedRoot==m->detectedRoot);
 const auto& original=m->frames[15];const auto& changed=edited->frames[15];assert(original.used>0);
 assert(std::abs(changed.partial[0].hz/original.partial[0].hz-2)<1e-5f&&std::abs(changed.rms/original.rms-.5f)<1e-4);
 // Use real model pairing and oscillator: edits must sound like an octave, not merely change metadata.
 auto listen=[&](ModelPtr src){HybridVoice v;v.prepare(48000);v.reset(100);auto pair=makePair(src,{});Settings s;s.roots[0]={RootMode::manual,60};std::array<float,256> l{},r{};
   int crossings=0;float prev=0;double sum=0;for(int at=0;at<24064;at+=256){NoteControl ctrl;ctrl.ageSeconds=float(at/48000.);v.render(pair,s,ctrl,{l.data(),r.data(),256});
       for(int j=0;j<256;j++){if(at+j>=2400&&at+j<21600){if(prev<=0&&l[j]>0)++crossings;sum+=l[j]*l[j];}prev=l[j];}}
   return std::pair{crossings,std::sqrt(sum/19200.)};};
 auto dry=listen(m),shift=listen(edited);assert(std::abs(shift.first-2*dry.first)<=2);assert(shift.second/dry.second>.47&&shift.second/dry.second<.53);
 auto impulse=std::make_shared<SourceModel>();impulse->sampleCount=12000;impulse->transientAtoms.push_back({240,0,{{.6f,-.2f}}});e={};e.attackDb=-6.0206f;e.fadeInMs=10;
 auto atten=editModel(impulse,e);assert(std::abs(atten->transientAtoms[0].pcm[0][0]-.15f)<.0001f&&std::abs(atten->transientAtoms[0].pcm[0][1]+.05f)<.0001f);
 SourceEdit invalid;invalid.pitch.time={0,.95f,.02f,8,1};invalid.pitch.value={30,-40,1,std::numeric_limits<float>::quiet_NaN(),0};auto valid=sanitizeEdit(invalid);
 assert(valid.pitch.value[0]==12&&valid.pitch.value[1]==-12&&valid.pitch.value[3]==0);
 for(size_t i=1;i<5;++i)assert(valid.pitch.time[i]>valid.pitch.time[i-1]);
 std::cout<<"Endpoint correction: crossings="<<dry.first<<" / "<<shift.first<<", amplitude ratio="<<shift.second/dry.second<<", source identity, onset trim and profile OK\n";
}
