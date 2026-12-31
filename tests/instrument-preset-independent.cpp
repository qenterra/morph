#include "../src/instrument/processor.h"
#include "../src/instrument/presets/library.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace morph::instrument;
using namespace morph::instrument::preset;
using namespace juce;
namespace {
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void ok(const Result& r,const char* why){if(r.failed())throw std::runtime_error(std::string(why)+": "+r.getErrorMessage().toStdString());}
template<class F> void wait(F f,const char* why){for(int i=0;i<1200;++i){if(f())return;std::this_thread::sleep_for(std::chrono::milliseconds(15));}throw std::runtime_error(why);}
bool ready(const InstrumentProcessor& p){auto x=p.readUI();return x.ready&&!x.busy&&!x.previewDirty&&!p.presetState().loading;}
std::shared_ptr<morph::Audio> fixture(int variant,int n){
    auto q=std::make_shared<morph::Audio>();
    for(auto& c:q->ch)c.resize(size_t(n));std::uint32_t seed=12345678;
    for(int i=0;i<n;++i){auto t=i/48000.0;seed=1664525u*seed+1013904223u;float noise=float((seed>>8)/double(1u<<24)*2-1);
        float x=float(.26*std::sin(t*(variant?341.:190.)*MathConstants<double>::twoPi)*std::min(t*200.,1.)*std::exp(-t*(variant?3.:6.)));q->ch[0][i]=x+.02f*noise*float(std::exp(-t*15));q->ch[1][i]=x*.81f-.017f*noise;}
    return q;
}
void equalSound(const Document& a,const Document& b){
    require(a.values==b.values,"parameter changes across recall");require(a.edits==b.edits,"source edits changed across recall");require(a.phrase==b.phrase,"preview phrase changed");
    for(size_t n=0;n<2;++n){
        require(bool(a.slots[n].audio)==bool(b.slots[n].audio),"missing/present slot changed");
        require(a.slots[n].name==b.slots[n].name,"sample display name changed");
        if(a.slots[n].audio){const auto& ac=a.slots[n].audio->ch;const auto& bc=b.slots[n].audio->ch;for(int c=0;c<2;++c){require(ac[c].size()==bc[c].size(),"PCM length changed");require(std::memcmp(ac[c].data(),bc[c].data(),ac[c].size()*sizeof(float))==0,"PCM changed");}}
    }
}
Document capture(const InstrumentProcessor& p){Document x;ok(p.capturePreset(x),"capture");return x;}
void saveFile(const File& p,const MemoryBlock& m){require(p.replaceWithData(m.getData(),m.getSize()),"write synthetic host state");}
void writeFloat(const File& f,const std::vector<float>& v){require(f.replaceWithData(v.data(),v.size()*sizeof(float)),"write synthetic float render");}
std::vector<float> dryMidi(InstrumentProcessor& p){
    p.setNonRealtime(true);
    constexpr int n=256, end=48000, gate=26400;
    std::vector<float> pcm;pcm.reserve(size_t(end*2));MidiBuffer midi;float peak=0;AudioBuffer<float> block(2,n);
    for(int off=0;off<end;off+=n){block.setSize(2,std::min(n,end-off),false,false,true);block.clear();midi.clear();
        if(!off)midi.addEvent(MidiMessage::noteOn(1,63,uint8(102)),0);
        if(off<=gate&&gate<off+block.getNumSamples())midi.addEvent(MidiMessage::noteOff(1,63),gate-off);
        p.processBlock(block,midi);
        for(int i=0;i<block.getNumSamples();++i)for(int c=0;c<2;++c){auto x=block.getSample(c,i);require(std::isfinite(x),"non-finite host PCM");pcm.push_back(x);peak=std::max(peak,std::abs(x));}}
    p.setNonRealtime(false);require(peak>.005f,"render is silent");return pcm;
}
void setCache(const File& root){
   #if JUCE_WINDOWS
    _putenv_s("MORPH_PROJECT_CACHE_DIR",root.getFullPathName().toRawUTF8());
   #else
    ::setenv("MORPH_PROJECT_CACHE_DIR",root.getFullPathName().toRawUTF8(),1);
   #endif
}
struct GeneratedDir{
   File dir; bool removeWhenDone;
   explicit GeneratedDir(int argc,char** argv):dir(argc==2?File(String::fromUTF8(argv[1])):File::getSpecialLocation(File::tempDirectory).getNonexistentChildFile("morph-preset-independent-",{},false)),removeWhenDone(argc==1){
      require(argc==1||argc==2,"pass optional isolated fixture directory");
      require(!dir.exists(),"fixture directory must not already exist");ok(dir.createDirectory(),"fixture dir");
   }
   ~GeneratedDir(){if(removeWhenDone)dir.deleteRecursively();}
};
void prepare(InstrumentProcessor& p){p.prepareToPlay(48000,256);}
void expectRead(InstrumentProcessor& p,const MemoryBlock& state,const Document& expected){
    p.setStateInformation(state.getData(),int(state.getSize()));wait([&]{return ready(p);},"cold preset restore never ready");equalSound(expected,capture(p));
}
}
int main(int argc,char** argv){try{
    ScopedJuceInitialiser_GUI gui;
    GeneratedDir generated(argc,argv); const auto dir=generated.dir;
    const auto cache=dir.getChildFile("compact-cache");setCache(cache);
    auto a=dir.getChildFile("qa-sine-a.wav"),b=dir.getChildFile("qa-sine-b.wav");
    morph::writeWav(a.getFullPathName().toStdString(),*fixture(0,32000));morph::writeWav(b.getFullPathName().toStdString(),*fixture(1,41000));
    InstrumentProcessor p;prepare(p);p.openSource(0,a);p.openSource(1,b);
    auto s=Settings{};s.morph=.44f;s.outputDb=-6.f;s.roots[0]={RootMode::manual,53};s.roots[1]={RootMode::manual,67};
    s.detail[0]={false,.73f};s.detail[1]={false,.29f};s.detail[2]={false,.51f};s.detail[3]={true,.47f};s.detail[4]={false,.34f};s.detail[5]={false,.72f};s.detail[6]={false,.12f};
    s.alignment=Alignment::free;s.envelope.release=.06f;p.changeSettings(s);
    SourceEdit e;e.attackDb=-6;e.fadeInMs=5;e.pitch.value[2]=3;e.dynamics.value.fill(-2);p.editSource(0,e);p.exportSettings(63,102.f/127,.55f);
    wait([&]{return ready(p);},"current real source graph not ready");
    auto first=capture(p);require(first.edits[0]==e&&first.slots[0].audio&&first.slots[1].audio,"capture is not a two-source patch");
    require(a.deleteFile()&&b.deleteFile(),"delete only generated original fixtures");
    auto captured=capture(p);equalSound(first,captured);
    captured.metadata.id=Library::newId();captured.metadata.name="QA Portable Instrument";captured.metadata.author="Independent synthetic test";captured.metadata.category="Test";captured.metadata.bank="QA";captured.metadata.notes="generated test only";captured.metadata.tags.add("portable");
    const auto portable=dir.getChildFile("qa-portable.morphpreset");ok(writeAtomic(portable,captured),"save from loaded audio after originals are gone");
    Document decoded;ok(read(portable,decoded),"load portable document");equalSound(captured,decoded);require(decoded.metadata.name==captured.metadata.name&&decoded.metadata.author==captured.metadata.author,"metadata roundtrip");
    MemoryBlock raw;require(portable.loadFileAsData(raw),"read portable bytes");std::string bytes((const char*)raw.getData(),raw.getSize());require(bytes.find(dir.getFullPathName().toStdString())==std::string::npos,"portable exported absolute path");
    Document unchanged=decoded;MemoryBlock truncated(raw.getData(),raw.getSize()-1);require(decode(truncated.getData(),truncated.getSize(),unchanged).failed(),"truncated preset accepted");equalSound(decoded,unchanged);
    MemoryBlock damaged=raw;static_cast<std::uint8_t*>(damaged.getData())[damaged.getSize()-1]^=1;require(decode(damaged.getData(),damaged.getSize(),unchanged).failed(),"corrupt preset accepted");
    p.presetSaved(captured);require(!p.presetState().dirty,"fresh save should not remain dirty");p.changeSettings(Settings{});require(p.presetState().dirty,"parameter change did not mark dirty");
    p.presetSaved(captured);require(p.presetState().dirty,"saving an old snapshot marked unsaved edits clean");
    const File user=dir.getChildFile("user-library");Library lib(user);Metadata metadata;auto saved=decoded;saved.metadata.id.clear();ok(lib.save(saved,metadata),"save user library");saved.metadata=metadata;
    Document entry;ok(lib.load(metadata.id,entry),"library lookup");equalSound(decoded,entry);
    InstrumentProcessor original;prepare(original);require(original.loadPreset(entry)!=0,"portable processor request refused");wait([&]{return ready(original)&&original.presetState().active.id==metadata.id;},"portable analysis/load did not finish");
    auto stable=capture(original);equalSound(decoded,stable);
    // Portable inputs must remain editable without either original path.
    auto modified=stable.edits[1];modified.pitch.value[1]=-2;modified.dynamics.value[2]=-4;original.editSource(1,modified);
    wait([&]{return ready(original);},"portable source re-edit failed");
    auto changed=capture(original);require(changed.edits[1]==modified&&changed.slots[0].audio&&changed.slots[1].audio,"re-edit lost embedded PCM");
    original.editSource(1,stable.edits[1]);wait([&]{return ready(original);},"restoring embedded edit failed");equalSound(stable,capture(original));
    // Native host behavior: compare the product parameter's normalized value, not just its ID.
    MemoryOutputStream expectedValues;for(auto* param:original.getParameters())expectedValues<<String(param->getValue(),9)<<"\n";
    require(dir.getChildFile("expected-normalized.txt").replaceWithText(expectedValues.toString()),"expected automation values");
    original.setEmbedProjectAudio(true);MemoryBlock embedded;original.getStateInformation(embedded);saveFile(dir.getChildFile("embedded-state.bin"),embedded);
    original.setEmbedProjectAudio(false);MemoryBlock compact;original.getStateInformation(compact);saveFile(dir.getChildFile("compact-state.bin"),compact);require(compact.getSize()<embedded.getSize()/2,"compact didn't avoid audio embedding");
    require(portable.deleteFile(),"delete scratch portable patch");
    auto renamed=stable.metadata;renamed.name="QA replacement";Metadata newer;ok(lib.editMetadata(renamed,newer),"change user patch");ok(lib.remove(newer.id),"delete only scratch library patch");
    auto base=dryMidi(original);writeFloat(dir.getChildFile("reference.f32"),base);
    InstrumentProcessor restored;prepare(restored);expectRead(restored,compact,stable);require(base==dryMidi(restored),"compact restore after patch deletion changed audio");
    const auto fresh=dir.getChildFile("new-computer-cache");ok(fresh.createDirectory(),"fresh synthetic cache");setCache(fresh);
    InstrumentProcessor foreign;prepare(foreign);expectRead(foreign,embedded,stable);require(base==dryMidi(foreign),"embedded restore after deleting source and patch changed audio");
    auto replacement=stable;replacement.metadata.id=Library::newId();replacement.metadata.name="QA different patch";
    replacement.slots[0]={"qa-third-sound",fixture(1,24000)};replacement.values[0]=.12f;
    const auto before=capture(foreign);
    for(int target=0;target<3;++target){foreign.previewPreset(replacement,target);
        wait([&]{return foreign.presetState().previewTarget==target||foreign.presetState().error.isNotEmpty();},"no lifecycle for preset preview");
        require(foreign.presetState().error.isEmpty(),"valid preview failed");
        AudioBuffer<float> preview(2,256);MidiBuffer silent;float peak=0;for(int n=0;n<40;++n){preview.clear();foreign.processBlock(preview,silent);peak=std::max(peak,preview.getMagnitude(0,256));}require(peak>.005f,"preview selected but not audible");
        equalSound(before,capture(foreign));foreign.stopPresetPreview();preview.clear();foreign.processBlock(preview,silent);require(preview.getMagnitude(0,256)<1e-8,"stop left preview audible");equalSound(before,capture(foreign));}
    auto invalid=replacement;invalid.slots[0].audio=std::make_shared<morph::Audio>();
    foreign.loadPreset(invalid);wait([&]{return !foreign.presetState().loading;},"bad import remained pending");equalSound(before,capture(foreign));
    // Last request wins: choose a different ID but recover exact previous audio. This catches stale A/B analysis publication.
    const auto t1=foreign.loadPreset(replacement);auto final=before;final.metadata.id=Library::newId();final.metadata.name="QA latest";
    const auto t2=foreign.loadPreset(final);require(t1&&t2>t1,"preset generation isn't monotonic");
    wait([&]{auto st=foreign.presetState();return !st.loading&&st.active.id==final.metadata.id;},"latest preset did not win");equalSound(final,capture(foreign));
    MemoryBlock broken=embedded;static_cast<std::uint8_t*>(broken.getData())[broken.getSize()-1]^=1;foreign.setStateInformation(broken.getData(),int(broken.getSize()));wait([&]{return !foreign.presetState().loading;},"corrupt state still pending");equalSound(final,capture(foreign));
    std::cout<<"Preset portable exact PCM, both sources, edits, phrase, metadata; embedded/compact restored after source and preset deletion; dirty, preview, corrupted data, latest generation PASS\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
