#include "morph-processor.h"
#include "audio-bank.h"
#include "preview-resampler.h"
#include "../dsp/morph-dsp.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <thread>
#include <cmath>
#include <optional>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
using Audio = morph::Audio;
using AP = std::shared_ptr<const Audio>;
bool index2(int i){return i>=0 && i<2;}
auto waveFor(const Audio& a, const morph::Cancel& cancel) {
    auto w=std::make_shared<MorphProcessor::Wave>(); const int count=a.frames(); w->frames=count;
    for (size_t j=0;j<w->bins;++j) {
        if (cancel && cancel()) throw std::runtime_error("Cancelled");
        int begin=int(j*size_t(count)/w->bins), end=std::min(count,std::max(begin+1,int((j+1)*size_t(count)/w->bins)));
        float lo=0,hi=0;
        for(int i=begin;i<end;++i){lo=std::min({lo,a.ch[0][i],a.ch[1][i]});hi=std::max({hi,a.ch[0][i],a.ch[1][i]});}
        w->lo[j]=lo; w->hi[j]=hi;
    }
    return w;
}
juce::File defaultDragRoot(){
    auto parent=juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    parent=parent.getChildFile("Application Support");
   #endif
    return parent.getChildFile("QenTerra").getChildFile("Morph").getChildFile("Drag Exports");
}
std::filesystem::path fsPath(const juce::File& f);
struct PreparedDrag {
    juce::File file;
    bool handed=false;
    ~PreparedDrag(){
        if(handed || file==juce::File())return;
        file.deleteFile();
        // Non-recursive: never delete other files or a retained host reference.
        std::error_code ec;
        std::filesystem::remove(fsPath(file.getParentDirectory()),ec);
    }
};
juce::String makeName(const std::array<MorphProcessor::Slot,2>& slots,int i){
    auto stem=[&](int n){auto s=juce::File::createLegalFileName(slots[n].filename.upToLastOccurrenceOf(".",false,false)).substring(0,70).trim();
        while(s.getNumBytesAsUTF8()>100)s=s.dropLastCharacters(1);
        return s.isEmpty()?juce::String(n?"B":"A"):s;};
    auto name=stem(i)+"_to_"+stem(1-i);
    // Leave room under the filename byte limit even for multibyte Unicode.
    while(name.getNumBytesAsUTF8()>214)name=name.dropLastCharacters(1);
    return name+".wav";
}
std::filesystem::path fsPath(const juce::File& f){auto s=f.getFullPathName().toStdString();return std::filesystem::path(std::u8string(s.begin(),s.end()));}
void commitFile(const juce::File& stage,const juce::File& target,bool replace){
    std::error_code ec;
    if(replace){
#if JUCE_WINDOWS
        const auto src=fsPath(stage), dst=fsPath(target);
        if (!MoveFileExW(src.c_str(),dst.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not replace the export file.");
#else
        std::filesystem::rename(fsPath(stage),fsPath(target),ec);
#endif
    } else {
        // Atomic no-clobber publication: a file appearing after the save dialog is never replaced.
#if JUCE_MAC
        if(::renamex_np(fsPath(stage).c_str(),fsPath(target).c_str(),RENAME_EXCL)!=0)
            ec=std::error_code(errno,std::generic_category());
#elif JUCE_WINDOWS
        if (!MoveFileExW(fsPath(stage).c_str(),fsPath(target).c_str(),MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Export target exists or could not be created.");
#else
        std::filesystem::create_hard_link(fsPath(stage),fsPath(target),ec);
#endif
    }
    if(ec) throw std::runtime_error("Could not save export: "+ec.message());
}
void writeParameterValue(juce::RangedAudioParameter* p,float v){
    if(std::isfinite(v)) p->setValueNotifyingHost(p->convertTo0to1(v));
}

}
struct MorphProcessor::Impl final : juce::AudioProcessorParameter::Listener {
    MorphProcessor& host;
    juce::AudioParameterFloat *amount,*level;
    juce::AudioParameterChoice *timing;
    struct Load { juce::File file; uint64_t id; bool restore; };
    struct Export { juce::File file; bool replace; uint64_t version; AP audio; };
    struct Voice { const Audio* a=nullptr; double pos=0,step=1; int age=0,fade=0,id=-1;
        float last[2]{},carry[2]{}; };
    Voice voice;
    morph::detail::PreviewResampler previewSampler;
    morph::detail::AudioBank<Audio,4,1> audioBank;
    uint64_t seenCommand=0;
    std::atomic<uint64_t> auditionCommand{0};
    // One coherent lock-free readback of current preview ID and progress.
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    static constexpr uint32_t progressMax=(1u<<24)-1;
    std::atomic<uint32_t> playback{0};
    double sr=48000; float gain=1, gainCoeff=0.005f; int ramp=128;
    std::atomic<uint64_t> generation{1}, published{0};
    uint64_t attempted=0;
    std::array<std::atomic<uint64_t>,2> sourceToken{};
    mutable std::mutex mutex; std::condition_variable cv; std::atomic<bool> quit{false}; std::thread worker;
    std::array<Slot,2> slots{}; std::array<juce::String,2> pendingPaths{};
    std::array<std::optional<Load>,2> requests{};
    std::array<std::shared_ptr<const Wave>,2> drawings{};
    std::optional<Export> exportJob;
    bool encoding=false, calculating=false;
    juce::String renderError, exportMessage;
    const juce::File dragRoot;
    std::atomic<int> dragUsers{0}; std::atomic<uint64_t> dragEpoch{0};uint64_t dragAttempt=0,dragVersion=0,seenDragEpoch=0;
    std::array<std::unique_ptr<PreparedDrag>,2> dragFiles;
    juce::String dragError;
    explicit Impl(MorphProcessor& h,const juce::File& root):host(h),dragRoot(root==juce::File()?defaultDragRoot():root) {
        amount=new juce::AudioParameterFloat({"morph",1},"Morph",{0.f,100.f,0.1f},50.f);
        level=new juce::AudioParameterFloat({"output",1},"Output",{-72.f,6.f,0.1f},0.f,
            juce::AudioParameterFloatAttributes().withLabel("dB").withStringFromValueFunction([](float n,int){return n<=-72.f?juce::String("-inf"):juce::String(n,1);}));
        timing=new juce::AudioParameterChoice({"timing",1},"Timing",{"Stretch","Loop"},0);
        for(auto* q:std::array<juce::AudioProcessorParameter*,3>{amount,level,timing}) host.addParameter(q);
        amount->addListener(this); timing->addListener(this);
        worker=std::thread([this]{run();});
    }
    ~Impl() override {
        amount->removeListener(this); timing->removeListener(this);
        quit.store(true); cv.notify_all(); if(worker.joinable())worker.join();
    }
    void parameterValueChanged(int,float) override {generation.fetch_add(1);}
    void parameterGestureChanged(int,bool) override{}
    bool ready()const{return audioBank.owner(2) && audioBank.owner(3) && generation.load()==published.load()
        && !slots[0].loading && !slots[1].loading;}
    void invalidate(){generation.fetch_add(1);renderError.clear();}
    void request(int i,const juce::File& f,bool restore=false){
        auto id=++sourceToken[i]; pendingPaths[i]=f.getFullPathName();
        requests[i]=Load{f,id,restore};
        slots[i].loading=true;slots[i].error.clear();invalidate();cv.notify_one();
    }
    void forget(int i){
        ++sourceToken[i]; pendingPaths[i].clear(); requests[i].reset(); slots[i]=Slot{}; invalidate();
        audioBank.publish(i,{});drawings={};audioBank.publish(2,{});audioBank.publish(3,{});cv.notify_one();
    }
    void doLoad(int i,Load req){
        auto cancelled=[this,i,id=req.id]{return quit.load() || sourceToken[i].load()!=id;};
        try {
            auto src=morph::decode(req.file.getFullPathName().toStdString(),cancelled);
            if(!src.audio || src.audio->frames()<1)throw std::runtime_error("This file contains no audio.");
            auto w=waveFor(*src.audio,cancelled);
            Slot s; s.filename=juce::String::fromUTF8(src.filename.c_str()); s.path=req.file.getFullPathName();
            s.format=src.format; s.warning=juce::String::fromUTF8(src.warning.c_str()); s.sourceRate=src.sourceRate;
            s.sourceChannels=src.sourceChannels;s.seconds=src.seconds;s.wave=std::move(w);
            std::lock_guard g(mutex);if(cancelled())return;
            pendingPaths[i].clear();slots[i]=std::move(s);audioBank.publish(i,std::move(src.audio));invalidate();
        }catch(const std::exception& e){
            std::lock_guard g(mutex); if(cancelled())return;
            pendingPaths[i].clear();slots[i].loading=false;
            slots[i].error=juce::String::fromUTF8(e.what());
            if(req.restore){ slots[i].missing=true; slots[i].error="Source unavailable. Relink this file. "+slots[i].error; }
            invalidate();
        }
    }
    void doRender(uint64_t version,AP a,AP b,float x,morph::Timing t){
        auto cancelled=[this,version]{return quit.load() || generation.load()!=version;};
        try{
            auto pair=morph::render(*a,*b,x,t,cancelled);
            if(!pair.ab || !pair.ba)throw std::runtime_error("Render produced no audio.");
            auto wa=waveFor(*pair.ab,cancelled), wb=waveFor(*pair.ba,cancelled);
            std::lock_guard g(mutex); calculating=false;if(cancelled())return;
            audioBank.publish(2,std::move(pair.ab));audioBank.publish(3,std::move(pair.ba));drawings={wa,wb};
            renderError.clear();published.store(version);
        }catch(const std::exception& e){std::lock_guard g(mutex);calculating=false;if(!cancelled())renderError=juce::String::fromUTF8(e.what());}
    }
    void prepareDrags(uint64_t version,uint64_t epoch,const std::array<AP,2>& audio,const std::array<juce::String,2>& names){
        auto cancelled=[this,version,epoch]{return quit.load() || generation.load()!=version || dragUsers.load()==0 || dragEpoch.load()!=epoch;};
        std::array<std::unique_ptr<PreparedDrag>,2> fresh;
        try {
            for(int i=0;i<2;++i){
                if(cancelled())return;
                const auto folder=dragRoot.getChildFile(juce::Uuid().toString());
                std::error_code ec;
                if(!dragRoot.createDirectory() || !std::filesystem::create_directory(fsPath(folder),ec))
                    throw std::runtime_error("Cannot prepare drag files. Use Save WAV.");
                auto item=std::make_unique<PreparedDrag>();item->file=folder.getChildFile(names[i]);
                fresh[i]=std::move(item);
                morph::writeWav(fresh[i]->file.getFullPathName().toStdString(),*audio[i],cancelled);
            }
            std::lock_guard g(mutex);if(cancelled())return;
            dragFiles.swap(fresh);dragVersion=version;dragError.clear();
        }catch(const std::exception&){std::lock_guard g(mutex);if(!cancelled())dragError="Drag unavailable. Use Save WAV.";}
    }
    void doExport(Export j){
        juce::TemporaryFile stage(j.file,juce::TemporaryFile::useHiddenFile);
        auto cancelled=[this,v=j.version]{return quit.load() || generation.load()!=v;};
        try{
            if(cancelled())throw std::runtime_error("Settings changed. Export the updated result.");
            morph::writeWav(stage.getFile().getFullPathName().toStdString(),*j.audio,cancelled);
            std::lock_guard g(mutex);
            if(cancelled())throw std::runtime_error("Settings changed. Export the updated result.");
            commitFile(stage.getFile(),j.file,j.replace); encoding=false;exportMessage="Saved "+j.file.getFileName();
        }catch(const std::exception& e){std::lock_guard g(mutex); encoding=false;exportMessage=cancelled()?"Export cancelled: settings changed.":juce::String::fromUTF8(e.what());}
    }
    void run(){
        uint64_t last=0; auto due=Clock::now();
        while(!quit.load()){
            std::unique_lock lock(mutex);
            audioBank.collect();
            int idx=requests[0]?0:requests[1]?1:-1;
            if(idx>=0){auto j=std::move(*requests[idx]);requests[idx].reset();lock.unlock();doLoad(idx,std::move(j));continue;}
            if(exportJob){auto j=std::move(*exportJob);exportJob.reset();lock.unlock();doExport(std::move(j));continue;}
            auto v=generation.load();
            if((dragVersion && (v!=dragVersion || dragUsers.load()==0)) || (dragAttempt && dragUsers.load()==0)){
                std::array<std::unique_ptr<PreparedDrag>,2> retired;retired.swap(dragFiles);
                dragVersion=0;dragAttempt=0;dragError.clear();lock.unlock();continue;
            }
            if(dragEpoch.load()!=seenDragEpoch){seenDragEpoch=dragEpoch.load();if(!dragVersion)dragAttempt=0;}
            if(dragUsers.load()>0 && ready() && dragAttempt!=v){
                dragAttempt=v;dragError.clear();
                std::array<AP,2> audio{audioBank.owner(2),audioBank.owner(3)};
                std::array<juce::String,2> names{makeName(slots,0),makeName(slots,1)};
                const auto epoch=seenDragEpoch;lock.unlock();prepareDrags(v,epoch,audio,names);continue;
            }
            if(last!=v){last=v;due=Clock::now()+std::chrono::milliseconds(95);renderError.clear();}
            if(audioBank.owner(0)&&audioBank.owner(1)&&!slots[0].loading&&!slots[1].loading&&v!=attempted&&Clock::now()>=due){
                auto a=audioBank.owner(0),b=audioBank.owner(1); auto x=amount->get()/100.f;
                auto t=timing->getIndex()==0?morph::Timing::stretch:morph::Timing::loop;
                // The automation listener is lock-free and can fire during this snapshot.
                if(v!=generation.load())continue;
                attempted=v;calculating=true;lock.unlock();doRender(v,std::move(a),std::move(b),x,t);continue;
            }
            cv.wait_for(lock,std::chrono::milliseconds(15));
        }
    }
    void resetVoice(){
        seenCommand=auditionCommand.load();
        voice=Voice{};audioBank.unpin(0);
        playback.store(0,std::memory_order_relaxed);
    }
    void switchVoice(const Audio* a,int id,double pos=0){
        auto& v=voice;
        float l=v.last[0],r=v.last[1];
        v=Voice{};v.a=a;v.id=id;v.step=morph::rate/sr;v.pos=pos;
        v.carry[0]=l;v.carry[1]=r;v.fade=ramp;
        if(!a) audioBank.unpin(0);
    }
    bool atVersion(uint64_t version) const noexcept {
        return published.load()==version && generation.load()==version;
    }
    void audio(juce::AudioBuffer<float>& out,juce::MidiBuffer& midi){
        juce::ScopedNoDenormals denorm;out.clear();
        // This is a file tool: even if a malformed host supplies events,
        // they do not start playback and none are forwarded.
        midi.clear();
        const auto cmd=auditionCommand.load();
        if(cmd!=seenCommand){
            seenCommand=cmd;const int id=int(cmd&7u)-1;
            const auto version=generation.load();
            auto* a=id>=0 && id<4 && (id<2 || atVersion(version)) ? audioBank.pin(size_t(id),0) : nullptr;
            if(id>=2 && !atVersion(version))a=nullptr;
            switchVoice(a,id);
        }else if(auto& v=voice; v.a && v.id>=0){
            const int id=v.id;
            const auto* newer=audioBank.peek(size_t(id));
            if(newer!=v.a){
                const auto version=generation.load();
                if(id>=2 && newer && atVersion(version)){
                    const auto fraction=v.pos/v.a->frames();  // still protected by the old pin
                    newer=audioBank.pin(size_t(id),0);
                    if(newer && atVersion(version))
                        switchVoice(newer,id,fraction*newer->frames());
                    else switchVoice(nullptr,-1);
                }else switchVoice(nullptr,-1);
            }
        }
        const float db=level->get(), target=juce::Decibels::decibelsToGain(db,-72.f);
        auto* l=out.getNumChannels()>0?out.getWritePointer(0):nullptr;
        auto* r=out.getNumChannels()>1?out.getWritePointer(1):nullptr;
        auto& v=voice;
        for(int t=0;t<out.getNumSamples();++t){
            gain=target+(gain-target)*gainCoeff;
            if(std::abs(gain-target)<1.e-7f)gain=target;
            float vl=0,vr=0;
            if(v.a){
                const int n=v.a->frames(), i=int(v.pos);
                if(i>=0 && i<n){
                    const float f=float(v.pos-i);
                    const float edge=std::min({1.f,float(v.age)/float(ramp),float((n-v.pos)/v.step)/float(ramp)});
                    previewSampler.stereo(*v.a,i,f,vl,vr);vl*=edge;vr*=edge;v.pos+=v.step;++v.age;
                }else{v.a=nullptr;audioBank.unpin(0);}
            }
            if(v.fade>0){const float mix=float(v.fade)/float(ramp);vl+=v.carry[0]*mix;vr+=v.carry[1]*mix;--v.fade;}
            v.last[0]=vl;v.last[1]=vr;
            if(l)l[t]=vl*gain;if(r)r[t]=vr*gain;
        }
        uint32_t state=0;
        if(v.a && v.id>=0 && v.pos<v.a->frames()){
            const auto progress=uint32_t(std::clamp(v.pos/v.a->frames(),0.,1.)*progressMax);
            state=(uint32_t(v.id+1)<<24)|progress;
        }
        playback.store(state,std::memory_order_relaxed);
    }
};

MorphProcessor::MorphProcessor(juce::File dragStorage):AudioProcessor(BusesProperties().withOutput("Output",juce::AudioChannelSet::stereo(),true)),p(std::make_unique<Impl>(*this,dragStorage)){}
MorphProcessor::~MorphProcessor()=default;
void MorphProcessor::prepareToPlay(double sr,int){
    p->sr=std::isfinite(sr)&&sr>0?sr:morph::rate;
    p->previewSampler.prepare(p->sr);
    p->ramp=std::max(1,int(std::round(p->sr*.003)));
    p->gain=juce::Decibels::decibelsToGain(p->level->get(),-72.f);
    p->gainCoeff=float(std::exp(-1./(.004*p->sr)));p->resetVoice();
}
void MorphProcessor::releaseResources(){reset();}
void MorphProcessor::reset(){p->resetVoice();}
bool MorphProcessor::isBusesLayoutSupported(const BusesLayout& b) const {
    return b.inputBuses.isEmpty() && b.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
}
void MorphProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m){p->audio(b,m);}
juce::AudioProcessorEditor* MorphProcessor::createEditor(){return makeMorphEditor(*this);}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new MorphProcessor();}
void MorphProcessor::setMorphPercent(float v){writeParameterValue(p->amount,v);}
void MorphProcessor::setTiming(morph::Timing t){writeParameterValue(p->timing,t==morph::Timing::stretch?0.f:1.f);}
void MorphProcessor::setOutputDb(float db){writeParameterValue(p->level,db==-std::numeric_limits<float>::infinity()?-72.f:db);}
void MorphProcessor::gesture(const juce::String& id,bool begin){
    juce::RangedAudioParameter* q=id=="morph"?p->amount:id=="output"?p->level:nullptr;
    if(q){if(begin)q->beginChangeGesture();else q->endChangeGesture();}
}
void MorphProcessor::loadSource(int i,const juce::File& f){if(index2(i)){std::lock_guard g(p->mutex);p->request(i,f);}}
void MorphProcessor::clearSource(int i){if(index2(i)){std::lock_guard g(p->mutex);p->forget(i);}}
void MorphProcessor::audition(int id){
    if(id<0||id>3)return; auto seq=p->auditionCommand.load()>>3; p->auditionCommand.store(((seq+1)<<3)|uint64_t(id+1));
}
void MorphProcessor::stopAudition(){auto seq=p->auditionCommand.load()>>3;p->auditionCommand.store((seq+1)<<3);}
MorphProcessor::Snapshot MorphProcessor::snapshot() const{
    Snapshot s;std::lock_guard g(p->mutex);
    const auto playback=p->playback.load(std::memory_order_relaxed);
    s.sources=p->slots;s.results=p->drawings;
    s.previewId=s.audition=int(playback>>24)-1;
    s.previewProgress=double(playback&Impl::progressMax)/Impl::progressMax;
    s.morphPercent=p->amount->get();s.outputDb=p->level->get();s.timing=p->timing->getIndex()==0?morph::Timing::stretch:morph::Timing::loop;
    s.renderActive=p->calculating && p->attempted==p->generation.load();
    s.exporting=p->encoding;s.exportStatus=p->exportMessage;s.canExport=p->ready()&&!s.exporting;
    if(p->ready() && p->dragUsers.load()>0){
        s.dragError=p->dragError;
        for(int i=0;i<2;++i)s.dragReady[i]=p->dragVersion==p->generation.load() && p->dragFiles[i]!=nullptr;
    }
    if(s.sources[0].loading||s.sources[1].loading){s.phase=Phase::loading;s.status="Loading source...";}
    else if(p->ready()){s.phase=Phase::ready;s.status="Ready";}
    else if(p->renderError.isNotEmpty()){s.phase=Phase::error;s.status=p->renderError;}
    else if (!p->audioBank.owner(0) || !p->audioBank.owner(1)){
        s.phase=Phase::empty;s.status="Load both samples to create results";
        for(auto& slot:s.sources)if(slot.error.isNotEmpty()){s.phase=Phase::error;s.status=slot.error;break;}
    }
    else if(s.results[0]){s.phase=Phase::stale;s.status=p->calculating?"Processing... Previous results are outdated.":"Settings changed: updating results";}
    else{s.phase=Phase::processing;s.status="Processing...";}
    return s;
}
void MorphProcessor::enableDragPreparation(bool enable){
    if(enable){if(p->dragUsers.fetch_add(1)==0)++p->dragEpoch;}else {if(p->dragUsers.fetch_sub(1)==1)++p->dragEpoch;}p->cv.notify_one();
}
juce::File MorphProcessor::acquireDragFile(int i,const std::shared_ptr<const Wave>& token){
    if(!index2(i))return {}; std::lock_guard g(p->mutex);
    if(p->dragUsers.load()==0||!p->ready()||p->dragVersion!=p->generation.load()
        ||p->drawings[i]!=token||!p->dragFiles[i])return {};
    p->dragFiles[i]->handed=true;return p->dragFiles[i]->file;
}
juce::String MorphProcessor::suggestedFilename(int i) const{
    if(!index2(i))return {};std::lock_guard g(p->mutex);return makeName(p->slots,i);
}
bool MorphProcessor::exportResult(int i,const juce::File& file,bool replace,std::shared_ptr<const Wave> expected){
    if(!index2(i)||!file.hasFileExtension("wav"))return false;
    std::lock_guard g(p->mutex);
    if(!p->ready()||(expected && expected!=p->drawings[i])){p->exportMessage="Settings changed. Wait for the updated result.";return false;}
    if(p->encoding){p->exportMessage="Another export is in progress.";return false;}
    for(const auto& src:p->slots){
        if(src.path.isEmpty())continue; const juce::File original(src.path);
        std::error_code ec;
        if(file==original || std::filesystem::equivalent(fsPath(file),fsPath(original),ec)
            || (original.hasFileExtension("wv") && file==original.withFileExtension("wvc"))) {
            p->exportMessage="Choose a new file, not one of the source files.";return false;
        }
    }
    if(file.exists() && !replace){p->exportMessage="The file exists. Confirm replacement in the save dialog.";return false;}
    p->encoding=true;p->exportMessage="Exporting...";
    p->exportJob=Impl::Export{file,replace,p->published.load(),p->audioBank.owner(i+2)};p->cv.notify_one();return true;
}
void MorphProcessor::getStateInformation(juce::MemoryBlock& dst){
    juce::XmlElement x("QenTerraMorph");x.setAttribute("version",1);
    std::lock_guard g(p->mutex);
    x.setAttribute("morph",double(p->amount->get()));x.setAttribute("output",double(p->level->get()));
    x.setAttribute("timing",p->timing->getIndex());
    for(int i=0;i<2;++i){
        auto* n=x.createNewChildElement(i==0?"A":"B");const auto& s=p->slots[i];
        const auto path=s.path.isEmpty() && s.loading?p->pendingPaths[i]:s.path;
        n->setAttribute("path",path);n->setAttribute("name",s.filename);n->setAttribute("rate",s.sourceRate);
        n->setAttribute("channels",s.sourceChannels);n->setAttribute("seconds",s.seconds);
        n->setAttribute("format",s.format);
    }
    copyXmlToBinary(x,dst);
}
void MorphProcessor::setStateInformation(const void* data,int bytes){
    if(!data || bytes<=0 || bytes>128*1024)return;
    const auto x=getXmlFromBinary(data,bytes);
    if(!x || !x->hasTagName("QenTerraMorph") || x->getStringAttribute("version")!="1")return;
    auto readNumber=[](const juce::XmlElement& n,const char* key)->double{
        auto value=n.getStringAttribute(key).trim();char* end=nullptr;
        if(value.isEmpty())return std::numeric_limits<double>::quiet_NaN();
        auto raw=value.toStdString();double v=std::strtod(raw.c_str(),&end);
        return (end && end==raw.c_str()+raw.size() && std::isfinite(v))?v:std::numeric_limits<double>::quiet_NaN();
    };
    const auto m=readNumber(*x,"morph"),o=readNumber(*x,"output"),t=readNumber(*x,"timing");
    if(!(m>=0&&m<=100&&o>=-72&&o<=6&&(t==0||t==1)))return;
    // Removed options in earlier presets are deliberately not parsed.
    std::array<Slot,2> saved{};
    for(int i=0;i<2;++i){
        auto* n=x->getChildByName(i==0?"A":"B");if(!n)return;
        auto& s=saved[i];s.path=n->getStringAttribute("path");
        if(s.path.isEmpty())continue;
        if(s.path.length()>8192||!juce::File::isAbsolutePath(s.path))return;
        s.filename=n->getStringAttribute("name");s.format=n->getStringAttribute("format");
        s.sourceRate=n->getIntAttribute("rate");s.sourceChannels=n->getIntAttribute("channels");s.seconds=n->getDoubleAttribute("seconds");
        if(s.filename.isEmpty())s.filename=juce::File(s.path).getFileName();
        if(s.sourceRate<0||s.sourceChannels<0||s.sourceChannels>2||!std::isfinite(s.seconds)||s.seconds<0||s.seconds>morph::maxSeconds+1)return;
    }
    setMorphPercent(float(m));setOutputDb(float(o));setTiming(t==0?morph::Timing::stretch:morph::Timing::loop);
    std::lock_guard g(p->mutex);
    p->exportMessage.clear();
    for(int i=0;i<2;++i){
        p->forget(i);
        if(saved[i].path.isNotEmpty()){p->slots[i]=saved[i];p->request(i,juce::File(saved[i].path),true);}
    }
}
