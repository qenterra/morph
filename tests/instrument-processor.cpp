#include "../src/instrument/processor.h"
#include "../src/instrument/parameters.h"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <thread>
#include <stdexcept>
#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#endif
using namespace morph::instrument;
namespace {
void require(bool v,const char* s){if(!v)throw std::runtime_error(s);}
template<class F> void wait(F fn,const char* s){for(int i=0;i<600;++i){if(fn())return;std::this_thread::sleep_for(std::chrono::milliseconds(20));}throw std::runtime_error(s);}
struct Scratch {juce::File dir=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("morph-instrument-contract",{},false);
 Scratch(){require(dir.createDirectory().wasOk(),"temp directory");} ~Scratch(){dir.deleteRecursively();}};
void editedParameterOwnership(){
 InstrumentProcessor p;auto& ps=p.getParameters();
 auto* output=dynamic_cast<juce::AudioParameterFloat*>(ps[1]);require(output,"Output host parameter");
 const auto before=p.readUI().settings;auto after=before;after.morph=.75f;
 // DAW changes Output between a UI read and the Morph edit. A full snapshot
 // would restore the stale -9 dB value, even though no Output control moved.
 output->setValueNotifyingHost(output->convertTo0to1(-17));
 p.editSettings(before,after);
 require(std::abs(output->get()+17)<.011f && std::abs(p.readUI().settings.morph-.75f)<.0002f,"UI delta stomped DAW automation");
 // DAW updates a later parameter synchronously while Morph notifies host.
 struct DuringMorph:juce::AudioProcessorParameter::Listener{
     juce::AudioParameterFloat& out;explicit DuringMorph(juce::AudioParameterFloat& x):out(x){}
     void parameterValueChanged(int,float)override{out.setValueNotifyingHost(out.convertTo0to1(-23));}
     void parameterGestureChanged(int,bool)override{}
 } callback(*output);
 auto snapshot=p.readUI().settings,edit=snapshot; edit.morph=.27f;
 ps[0]->addListener(&callback);p.editSettings(snapshot,edit);ps[0]->removeListener(&callback);
 require(std::abs(output->get()+23)<.011f && std::abs(p.readUI().settings.morph-.27f)<.0002f,"UI wrote an unrelated host parameter inside notification");
 // Explicit state/preset clients still have the existing full snapshot API.
 p.changeSettings(after);require(std::abs(output->get()-after.outputDb)<.011f,"full settings recall changed");
}
morph::Audio tone(float hz,int n){morph::Audio a;for(auto& channel:a.ch){channel.resize(size_t(n));for(int i=0;i<n;++i)channel[i]=.3f*std::sin(float(2*juce::MathConstants<double>::pi*hz*i/48000));}return a;}
void commit(InstrumentProcessor& p,preset::Document doc){
 const auto n=p.loadPreset(std::move(doc));
 wait([&]{return !p.presetState().loading;},"preset load timed out");
 require(p.presetState().completed==n,"preset transaction rejected");
}
// Host transport panic and device restarts must clear both sounding and
// queued input, without unloading the instrument or swallowing the next note.
void hostPlaybackReset(){
 InstrumentProcessor p;
 p.prepareToPlay(48000,128);
 preset::Document doc;doc.metadata.id=juce::Uuid{}.toString();doc.metadata.name="Reset fixture";
 Settings settings;settings.envelope.attack=0;settings.envelope.sustain=1;settings.envelope.release=2;
 doc.values=pack(settings);doc.slots[0]={"Test tone",std::make_shared<morph::Audio>(tone(220,24000))};
 commit(p,doc);
 juce::AudioBuffer<float> out(2,128);juce::MidiBuffer midi;
 auto block=[&](){p.processBlock(out,midi);return out.getMagnitude(0,out.getNumSamples());};
 auto note=[&](){midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(110)),0);float peak=0;for(int n=0;n<8;++n)peak=std::max(peak,block());require(peak>.005f,"reset fixture must play");};
 note();p.keyboard(67,true,.9f);
 static_cast<juce::AudioProcessor&>(p).reset();
 require(block()==0 && !p.readUI().held[60] && !p.readUI().held[67],"host reset left a voice or queued key sounding");
 note();p.keyboard(72,true,.9f);p.releaseResources();p.prepareToPlay(44100,128);
 require(block()==0 && !p.readUI().held[72],"device restart replayed a stale queued note");
 note();p.audition(Audition::originalA);p.reset();require(block()==0,"host reset replayed a queued source audition");
 p.previewPreset(doc,0);wait([&]{return p.presetState().previewTarget==0;},"prepare browser audition for reset");
 require(block()>.005f,"browser reset fixture must play");p.reset();
 require(block()==0 && p.presetState().previewTarget==-1,"preset audition continued after host reset");
 note();
}
// A host can cache the tail before the user loads a patch. An early key-up
// cannot shorten One Shot; a late transient must survive that cached bound.
void oneShotHostTail(){
 InstrumentProcessor p;
 const double cached=p.getTailLengthSeconds();
 auto source=std::make_shared<morph::Audio>();constexpr int seconds=32;
 for(auto& channel:source->ch){
    channel.resize(seconds*morph::rate);
    for(int start:{0,31*morph::rate})for(int i=0;i<morph::rate/3;++i)
       channel[size_t(start+i)]=.25f*std::sin(float(2*juce::MathConstants<double>::pi*220*i/morph::rate));
 }
 preset::Document doc;doc.metadata.id=juce::Uuid{}.toString();doc.metadata.name="Late hit";
 Settings s;s.playback=Playback::oneShot;s.outputDb=0;s.envelope.sustain=1;doc.values=pack(s);
 doc.slots[0]={"Synthetic late hit",std::move(source)};commit(p,std::move(doc));
 constexpr int sr=16000,block=512;p.prepareToPlay(sr,block);
 juce::AudioBuffer<float> out(2,block);juce::MidiBuffer midi;
 midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(110)),0);
 midi.addEvent(juce::MidiMessage::noteOff(1,60),32);
 float latePeak=0;for(int f=0;f<seconds*sr;f+=block){
    p.processBlock(out,midi);
    if(f>=31*sr)latePeak=std::max(latePeak,out.getMagnitude(0,block));
 }
 require(latePeak>.005f,"one-shot fixture must still sound beyond 31 seconds after key-up");
 require(cached>=seconds && std::isfinite(cached) && cached<=morph::maxSeconds+.003,
         "cached host tail truncates the long one-shot after key-up or is unbounded");
}
std::vector<float> phrase(InstrumentProcessor& p){
 p.prepareToPlay(48000,64);std::vector<float> out;juce::AudioBuffer<float> block(2,64);juce::MidiBuffer midi;
 midi.addEvent(juce::MidiMessage::noteOn(1,63,juce::uint8(103)),0);
 for(int i=0;i<120;++i){if(i==72)midi.addEvent(juce::MidiMessage::noteOff(1,63),0);
    p.processBlock(block,midi);
    for(int f=0;f<64;++f)for(int c=0;c<2;++c)out.push_back(block.getSample(c,f));}
 return out;
}
#include "pending-source-state-checks.h"
#include "nonparameter-state-checks.h"
#include "instrument-export-checks.h"
void presetTransactions(const juce::File& dir){
 InstrumentProcessor p;auto a=dir.getChildFile("portable-a.wav"),b=dir.getChildFile("portable-b.wav");
 morph::writeWav(a.getFullPathName().toStdString(),tone(441,8000));morph::writeWav(b.getFullPathName().toStdString(),tone(709,9000));
 p.openSource(0,a);p.openSource(1,b);Settings s;s.morph=.31f;s.outputDb=-6;p.changeSettings(s);
 SourceEdit e;e.pitch.value[2]=2;e.attackDb=-2;p.editSource(1,e);p.exportSettings(63,.77f,.3f);
 wait([&]{return p.readUI().ready&&!p.readUI().previewDirty;},"source import timed out");
 auto playback=phrase(p);require(*std::max_element(playback.begin(),playback.end())>.002f,"preset parity reference is silent");
 require(a.deleteFile()&&b.deleteFile(),"could not remove fixture inputs");
 preset::Document original;require(p.capturePreset(original).wasOk()&&original.slots[0].audio&&original.slots[1].audio,"capture after source deletion");
 original.metadata.name="Cable Test";original.metadata.author="Integration";original.metadata.category="Test";
 auto patch=dir.getChildFile("portable.morphpreset");require(preset::writeAtomic(patch,original).wasOk(),"portable save failed");
 p.presetSaved(original);require(!p.presetState().dirty,"freshly saved patch marked dirty");
 preset::Document fromFile;require(preset::read(patch,fromFile).wasOk(),"portable read failed");
 require(patch.deleteFile(),"could not remove portable fixture");
 InstrumentProcessor restored;commit(restored,fromFile);require(phrase(restored)==playback,"portable patch changed MIDI output");
 preset::Document got;require(restored.capturePreset(got).wasOk()&&got.edits==original.edits&&got.phrase==original.phrase&&got.values==original.values,"portable edit/parameter/phrase recall");
 for(int i=0;i<2;++i)require(got.slots[i].audio->ch==original.slots[i].audio->ch,"portable PCM differs");
 auto bad=fromFile;bad.values[0]=std::numeric_limits<float>::quiet_NaN();auto old=restored.presetState().completed;
 restored.loadPreset(bad);wait([&]{return !restored.presetState().loading;},"invalid patch did not resolve");
 require(restored.presetState().completed==old&&restored.presetState().error.isNotEmpty()&&restored.presetState().active.name=="Cable Test","invalid patch changed active sound");
 auto second=original;second.metadata.id=juce::Uuid{}.toString();second.metadata.name="B Only";second.slots[0]={};
 auto third=original;third.metadata.id=juce::Uuid{}.toString();third.metadata.name="Last";third.slots[1]={};
 for(int i=0;i<8;++i){restored.loadPreset(second);restored.loadPreset(third);}
 commit(restored,third);require(restored.capturePreset(got).wasOk()&&got.slots[0].audio&&!got.slots[1].audio&&got.metadata.name=="Last","mixed sources after rapid loads");
 // A delayed Save As completion cannot rename the new active patch.
 restored.presetSaved(original);require(restored.presetState().active.name=="Last","stale save changed a later patch");
 // Auditioning another document must not load it, even for the same slot index.
 for(int target:{0,1,2}){restored.previewPreset(original,target);
   wait([&]{return restored.presetState().previewTarget==target;},"browser audition not prepared");
   juce::AudioBuffer<float> buf(2,256);juce::MidiBuffer m;float peak=0;for(int z=0;z<12;++z){restored.processBlock(buf,m);peak=std::max(peak,buf.getMagnitude(0,256));}
   require(peak>.001f,"empty explicit browser audition");
   require(restored.capturePreset(got).wasOk()&&got.metadata.name=="Last"&&!got.slots[1].audio&&!restored.presetState().dirty,"browser audition mutated active patch");
   restored.stopPresetPreview();require(restored.presetState().previewTarget==-1,"browser audition stop");
 }
 // Host state captures unsaved parameters/source edits and PCM even without an existing library file.
 auto edited=restored.readUI().settings;edited.morph=.68f;restored.changeSettings(edited);
 require(restored.presetState().dirty,"host settings failed to mark dirty");
 const auto expected=phrase(restored);juce::MemoryBlock embedded,compact;restored.setEmbedProjectAudio(true);restored.getStateInformation(embedded);
 restored.setEmbedProjectAudio(false);restored.getStateInformation(compact);
 require(compact.getSize()>100&&compact.getSize()*2<embedded.getSize(),"compact project did not deduplicate PCM");
 for(auto* mem:{&compact,&embedded}){InstrumentProcessor daw;daw.setNonRealtime(true);daw.setStateInformation(mem->getData(),int(mem->getSize()));
   const auto actual=phrase(daw);
   require(daw.presetState().active.name=="Last"&&daw.presetState().dirty,"host state recall lost unsaved identity");
   require(actual==expected,"immediate host bounce not bit-identical");
   require(std::abs(daw.getParameters()[0]->getValue()-.68f)<.001f,"host parameter cache not restored");
   require(daw.presetState().embedAudio==(mem==&embedded),"host embedding preference lost");
 }
 auto damaged=embedded;static_cast<std::uint8_t*>(damaged.getData())[damaged.getSize()-1]^=1;
 auto before=restored.presetState().completed;restored.setStateInformation(damaged.getData(),int(damaged.getSize()));
 wait([&]{return !restored.presetState().loading;},"damaged state did not resolve");
 require(restored.presetState().completed==before&&restored.presetState().error.isNotEmpty(),"damaged state accepted");
 auto cache=dir.getChildFile("Project Cache");auto samples=cache.findChildFiles(juce::File::findFiles,false,"*.morphpcm");
 require(samples.size()==1,"unexpected number of uniquely cached slot files");
 require(samples[0].replaceWithText("damaged"),"could not damage test cache");
 restored.getStateInformation(compact);InstrumentProcessor repaired;
 repaired.setStateInformation(compact.getData(),int(compact.getSize()));
 require(repaired.readUI().ready,"resaving compact project did not repair corrupted cache");
 require(cache.deleteRecursively(),"remove compact fixture cache");
 restored.setStateInformation(compact.getData(),int(compact.getSize()));wait([&]{return !restored.presetState().loading;},"missing cache did not resolve");
 require(restored.presetState().completed==before&&restored.presetState().error.containsIgnoreCase("cache"),"missing cache silently replaced active patch");
 // Legacy schema 1 saved source paths remain a valid migration path.
 auto legacyWav=dir.getChildFile("legacy-source.wav");morph::writeWav(legacyWav.getFullPathName().toStdString(),tone(337,6000));
 juce::XmlElement x("MORPH_INSTRUMENT");x.setAttribute("schema",1);x.setAttribute("fileB",legacyWav.getFullPathName());x.setAttribute("morph",.24);
 juce::MemoryBlock legacy;juce::AudioProcessor::copyXmlToBinary(x,legacy);
 InstrumentProcessor migrated;migrated.setStateInformation(legacy.getData(),int(legacy.getSize()));
 wait([&]{return migrated.readUI().ready&&!migrated.readUI().busy;},"legacy state recall");
 require(migrated.capturePreset(got).wasOk()&&!got.slots[0].audio&&got.slots[1].audio&&std::abs(got.values[0]-.24f)<.001f,"legacy migration did not capture PCM");
 preset::Document init;init.metadata.id=juce::Uuid{}.toString();init.metadata.name="Init";commit(restored,init);
 require(restored.capturePreset(got).wasOk()&&!got.slots[0].audio&&!got.slots[1].audio&&!restored.readUI().ready,"empty patch not recalled");
}

}
int main(){try{
 juce::ScopedJuceInitialiser_GUI gui;Scratch scratch;queuedWavExports(scratch.dir);hostPlaybackReset();editedParameterOwnership();oneShotHostTail();
 #ifdef _WIN32
 _putenv_s("MORPH_PROJECT_CACHE_DIR",scratch.dir.getChildFile("Project Cache").getFullPathName().toRawUTF8());
 #else
 setenv("MORPH_PROJECT_CACHE_DIR",scratch.dir.getChildFile("Project Cache").getFullPathName().toRawUTF8(),1);
 #endif
 presetTransactions(scratch.dir);pendingSourceState(scratch.dir);auto a=scratch.dir.getChildFile("a.wav"),b=scratch.dir.getChildFile("b.wav"),dst=scratch.dir.getChildFile("out.wav");
 auto complex=tone(220,28800);for(int i=0;i<complex.frames();++i){auto t=i/48000.;float x=.17f*std::sin(2*juce::MathConstants<double>::pi*330*t)*float(.5+.5*std::cos(2*juce::MathConstants<double>::pi*7*t))+.09f*std::sin(2*juce::MathConstants<double>::pi*880*t)*float(i>7000&&i<21300);complex.ch[0][i]+=x;complex.ch[1][i]-=.6f*x;}
 morph::writeWav(a.getFullPathName().toStdString(),complex);morph::writeWav(b.getFullPathName().toStdString(),tone(490,38400));
 InstrumentProcessor p;p.prepareToPlay(48000,128);require(p.acceptsMidi()&&p.getTotalNumInputChannels()==0&&p.getTotalNumOutputChannels()==2,"instrument topology");
 p.openSource(0,a);p.openSource(1,b);Settings s;s.morph=.63f;s.outputDb=-4;s.roots[0]={RootMode::manual,60};s.roots[1]={RootMode::manual,60};
 s.detail[0]={false,.73f};s.envelope.release=.06f;p.changeSettings(s);float vel=102.f/127.f;p.exportSettings(60,vel,.25f);
 wait([&](){auto st=p.readUI();return st.ready&&!st.previewDirty&&st.result.valid;},"timed out waiting for real result");
 require(std::abs(p.readUI().settings.detail[0].value-.73f)<.001f&&!p.readUI().settings.detail[0].linked,"linked state");
 p.exportWav(dst);wait([&](){return dst.existsAsFile();},"export timed out");
 auto exported=morph::decode(dst.getFullPathName().toStdString()).audio;require(exported->frames()>12000,"release not exported");
 juce::AudioBuffer<float> block(2,128);juce::MidiBuffer midi;float peak=0,maxErr=0;constexpr int gate=12000;
 for(int pos=0;pos<exported->frames();pos+=128){int count=std::min(128,exported->frames()-pos);block.setSize(2,count,false,true,true);
    if(pos==0)midi.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(102)),0);
    if(pos<=gate&&gate<pos+count)midi.addEvent(juce::MidiMessage::noteOff(1,60),gate-pos);
    p.processBlock(block,midi);
    for(int c=0;c<2;++c)for(int j=0;j<count;++j){peak=std::max(peak,std::abs(block.getSample(c,j)));
       maxErr=std::max(maxErr,std::abs(block.getSample(c,j)-exported->ch[c][pos+j]));}}
 require(peak>.005f,"render is silent");require(maxErr<5e-5f,"host MIDI and exported gate mismatch");
 // Rebuilt must use the exact same tracked solo data as the endpoint constructor, not slot index fallback.
 auto source=morph::decode(a.getFullPathName().toStdString());auto solo=makePair(analyze(*source.audio),{});
 HybridVoice soloRef;soloRef.prepare(48000);soloRef.reset(0x9e3779b9u*61u);Settings original;original.morph=0;original.roots[0]={RootMode::manual,60};original.outputDb=0;
 p.audition(Audition::rebuiltA);float monoError=0;std::array<float,128> refL{},refR{};block.setSize(2,128);
 for(int pos=0;pos<24064;pos+=128){NoteControl ctrl;ctrl.ageSeconds=float(pos/48000.);soloRef.render(solo,original,ctrl,{refL.data(),refR.data(),128});p.processBlock(block,midi);
    auto gain=juce::Decibels::decibelsToGain(s.outputDb);for(int j=0;j<128;++j)monoError=std::max({monoError,std::abs(block.getSample(0,j)-gain*refL[j]),std::abs(block.getSample(1,j)-gain*refR[j])});}
 require(monoError<2e-5f,"rebuilt audition diverges from tracked phase-bearing source geometry");
 p.audition(Audition::stop);
 SourceEdit patch;patch.attackDb=-5;patch.fadeInMs=7;patch.pitch.value[2]=3;patch.dynamics.value.fill(-3);p.editSource(0,patch);
 wait([&](){auto x=p.readUI();return x.ready&&!x.previewDirty;},"source-edit rebuild");
 require(p.readUI().sourceProfiles[0].levelDb[28]>-100&&p.readUI().sourceEdits[1]==SourceEdit{},"source profile or source separation");
 preset::Document captured;require(p.capturePreset(captured).wasOk(),"capture active preset from memory");
 require(captured.slots[0].audio && captured.slots[1].audio && captured.slots[0].audio->ch==source.audio->ch,"exact captured PCM");
 juce::MemoryBlock state;p.getStateInformation(state);InstrumentProcessor restored;restored.prepareToPlay(44100,64);restored.setStateInformation(state.getData(),int(state.getSize()));
 restored.setNonRealtime(true);juce::AudioBuffer<float> bounce(2,128);juce::MidiBuffer firstNote;firstNote.addEvent(juce::MidiMessage::noteOn(1,60,juce::uint8(102)),0);
 float bouncePeak=0;for(int z=0;z<80;++z){restored.processBlock(bounce,firstNote);bouncePeak=std::max(bouncePeak,bounce.getMagnitude(0,128));}
 require(bouncePeak>.005f,"immediate offline bounce lost its first MIDI note");restored.setNonRealtime(false);
 wait([&](){return restored.readUI().ready&&!restored.readUI().previewDirty;},"state restore");
 auto saved=restored.readUI();require(saved.sourceEdits[0]==patch&&saved.sourceEdits[1]==SourceEdit{},"source edit recall");require(std::abs(saved.settings.morph-.63f)<.001f&&saved.note==60&&std::abs(saved.gateSeconds-.25f)<.001f&&saved.names[0]=="a.wav","state roundtrip");
 restored.openSource(0,scratch.dir.getChildFile("no-file.wav"));restored.removeSource(1);
 wait([&](){auto x=restored.readUI();return !x.busy&&!x.ready&&x.warnings[0].isNotEmpty()&&!x.sources[0].valid&&!x.result.valid;},"failed relink must invalidate stale model");
 restored.editSource(0,patch);restored.openSource(0,a);
 wait([&](){return restored.readUI().ready&&!restored.readUI().previewDirty;},"relink edited source");
 require(restored.readUI().sourceEdits[0]==patch,"relink erased source edits");
 for(int k=0;k<8;++k){restored.openSource(0,a);restored.removeSource(0);}restored.keyboard(60,true,.8f);block.setSize(2,32);midi.clear();restored.processBlock(block,midi);require(block.getMagnitude(0,32)==0,"stale model after clear");
 std::cout<<"Portable preset and compact/embedded host transactions: byte-exact MIDI output, rollback, migration, independent A/B/C audition, dirty state and corrupted cache repair passed.\n";
 std::cout<<"Instrument processor: gate/export parity peak="<<peak<<" maxErr="<<maxErr<<"; recall, missing file, latest generation verified\n";
 nonParameterStateNotifications(scratch.dir);
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
