#include "processor.h"
#include "parameters.h"
#include "publication.h"
#include "note-render.h"
#include "source-edit.h"
#include "presets/project-state.h"
#include "../engine/preview-resampler.h"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>
namespace morph::instrument {
using namespace std::chrono_literals;
namespace {
struct Graph {std::uint64_t gen=0;PairModel pair;std::array<PairModel,2> solo;std::array<std::shared_ptr<const Audio>,2> original;};
struct Preview {std::uint64_t gen=0,phraseRevision=0; Values config{};std::shared_ptr<const Audio> audio;};
struct ExportJob {PairModel pair;std::array<juce::File,2> sources;Values config{};Phrase phrase;juce::File dest;};
struct SlotCache {std::uint64_t revision=0;Source source;ModelPtr model,edited;SourceEdit applied;SourceProfile profile;Wave wave;juce::String error;};
struct Requests {std::array<juce::File,2> files;std::array<SourceEdit,2> edits{};std::array<std::uint64_t,2> revision{};Phrase phrase;};
struct LoadJob {std::uint64_t ticket; preset::Document doc; std::shared_ptr<const juce::MemoryBlock> hostState;};
struct BrowserJob {std::uint64_t ticket; int target; preset::Document doc;};
struct BrowserAudio {std::uint64_t ticket;int target;float gain;std::shared_ptr<const Audio> pcm;};
juce::String portableLabel(const juce::String& name) {
 juce::String label;for(auto c:name){label+=juce::String::charToString(c<32||(c>=0x7f&&c<=0x9f)||c=='/'||c=='\\'?'_':c);}return label;
}
bool isSourceDestination(const juce::File& dest,const std::array<juce::File,2>& sources){
 const auto fsPath=[](const juce::File& f){const auto s=f.getFullPathName().toStdString();return std::filesystem::path(std::u8string(s.begin(),s.end()));};
 return std::any_of(sources.begin(),sources.end(),[&](const auto& source){
   if(source==juce::File{})return false;
   std::error_code ec;
   return dest==source||std::filesystem::equivalent(fsPath(dest),fsPath(source),ec);
 });
}
constexpr auto sourceOverwriteMessage="Choose a new file. Export will not overwrite a source.";
bool validSlot(int s){return s==0||s==1;}
bool convertMidi(const juce::MidiMessageMetadata& m,Event& e) noexcept {
 if(m.numBytes!=3||m.data==nullptr)return false;const int op=m.data[0]&0xf0;
 e.channel=(m.data[0]&15)+1;e.note=m.data[1]&127;e.value=float(m.data[2]&127)/127.f;
 if(op==0x90&&e.value>0)e.type=EventType::noteOn;else if(op==0x80||op==0x90)e.type=EventType::noteOff;
 else if(op==0xe0){e.type=EventType::bend;int raw=e.note+((m.data[2]&127)<<7);e.value=(raw-8192)/(raw>=8192?8191.f:8192.f);}
 else if(op==0xb0&&e.note==64)e.type=EventType::sustain;else if(op==0xb0&&e.note==123)e.type=EventType::allNotesOff;
 else if(op==0xb0&&e.note==120)e.type=EventType::allSoundOff;else return false;return true;
}
}
struct InstrumentProcessor::Impl : private juce::AsyncUpdater {
 InstrumentProcessor& owner;
 // A confirmed filesystem write can outlive its editor, but never dereferences
 // the processor after teardown. No audio callback acquires this gate.
 struct SaveGate {std::mutex mutex;Impl* target=nullptr;};
 std::shared_ptr<SaveGate> saveGate=std::make_shared<SaveGate>();
 // One coalescing message-thread notification for accepted user changes to
 // serialized state outside the host parameter list. A host may synchronously
 // ask for a project snapshot in this callback.
 struct StateNotification final:juce::AsyncUpdater {
   InstrumentProcessor& owner;
   explicit StateNotification(InstrumentProcessor& o):owner(o){}
   void handleAsyncUpdate() override {
     owner.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
   }
 } stateNotification;
 std::array<juce::AudioParameterFloat*,std::size(paramSpecs)> params{};
 // Message-thread only. Distinct GUI controls can share an exposed parameter.
 std::array<unsigned,std::size(paramSpecs)> touches{};
 void touch(size_t i,bool begin){
   if(begin){if(touches[i]++==0)params[i]->beginChangeGesture();}
   else if(touches[i]!=0 && --touches[i]==0)params[i]->endChangeGesture();
 }
 mutable std::mutex guard;std::condition_variable cv,offlineReady;std::atomic<std::uint64_t> preparedGeneration{};std::array<bool,2> failedSlots{};Requests req;UiState ui;
 // All members below are protected by guard and are never touched by processBlock.
 // A job owns an immutable model, not an index into the currently selected patch.
 static constexpr size_t maxPendingExports=4;
 PairModel exportPair;std::deque<ExportJob> exportJobs;size_t pendingExports=0;
 juce::String exportMessage;bool exportFailed=false;
 void exportNotice(const juce::String& text,bool failed){
   exportMessage=text;exportFailed=failed;ui.status=text;
 }
 void performExport(const ExportJob& job){
   const auto stop=[this]{return stopping.load();};
   juce::String error;
   try{
     auto audio=renderPhrase(job.pair,unpack(job.config),job.phrase,stop);
     writeWav(job.dest.getFullPathName().toStdString(),audio,stop,[&]{
       std::array<juce::File,2> current;
       {std::lock_guard lock(guard);current=req.files;}
       if(isSourceDestination(job.dest,job.sources)||isSourceDestination(job.dest,current))
          throw std::runtime_error(sourceOverwriteMessage);
     });
   }catch(const std::exception& e){error=juce::String::fromUTF8(e.what());}
   std::lock_guard lock(guard);--pendingExports;
   if(stopping.load())return;
   if(error.isNotEmpty())exportNotice(job.dest.getFileName()+": "+error,true);
   else if(!exportFailed)exportNotice("Saved "+job.dest.getFileName()+".",false);
 }
 std::atomic<bool> stopping{};std::atomic<std::uint64_t> phraseRevision{};std::atomic<float> peakHold{};std::atomic<std::int64_t> overloadUntil{},meterTick{};std::atomic<std::uint64_t> gen{1},auditionToken{};std::atomic<int> audible{};
 preset::Metadata active; preset::Document saved; std::uint64_t captureContext=1;
 std::array<preset::Slot,2> actual{};
 // A host can save while spectral analysis is running. Keep decoded source
 // identity independent of the graph currently feeding the audio thread.
 struct HostSource {std::uint64_t revision{};preset::Slot slot;bool failed=false;};
 std::array<HostSource,2> hostSources{};
 bool forceDirty=false,embedAudio=true;juce::String presetError;
 std::shared_ptr<const juce::MemoryBlock> pendingHost;
 std::optional<LoadJob> loadJob;std::optional<BrowserJob> browserJob;
 std::atomic<std::uint64_t> requestTicket{},completedTicket{},epoch{},browserTicket{};
 std::atomic<bool> loading{},userProgramChange{};
 std::atomic<int> browserTarget{-1};std::atomic<std::uint64_t> finishedPreview{};
 Publication<BrowserAudio> browserAudio;
 std::uint64_t browserPlayed=0;double browserHead=0;
 preset::ProjectState projectState;
 Publication<Graph> pub;Publication<Preview> previews;
 std::thread worker;
 VoiceEngine voices;HybridVoice soloVoice;double sampleRate=48000,head=0;detail::PreviewResampler resampler;
 std::uint64_t lastGen=0,lastToken=0;Audition playing=Audition::stop;
 std::array<std::atomic<unsigned>,128> heldMask{};std::array<std::array<unsigned short,128>,16> held{};
 std::array<Event,128> uiEvents{};std::atomic<unsigned> rd{},wr{};std::atomic<bool> overflow{};
 explicit Impl(InstrumentProcessor& o):owner(o),stateNotification(o) {
   saveGate->target=this;
   auto defaults=pack(Settings{});for(size_t i=0;i<params.size();++i){auto s=paramSpecs[i];auto p=std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{s.id,1},s.name,juce::NormalisableRange<float>(s.lo,s.hi,s.step),defaults[i]);params[i]=p.get();o.addParameter(p.release());}
   active.id=juce::Uuid{}.toString();active.name="Init";saved.metadata=active;saved.values=config();
   ui.status="Load a source to begin."; worker=std::thread([this]{run();});
 }
 ~Impl(){stopping=true;cv.notify_one();offlineReady.notify_all();if(worker.joinable())worker.join();cancelPendingUpdate();stateNotification.cancelPendingUpdate();}
 void handleAsyncUpdate() override {
    // JUCE's VST3 controller owns its UI/host-side normalized value cache.
    // Notify only on the message thread, never holding the transaction lock.
    const auto ticket=completedTicket.load();if(!ticket||stopping.load()||!userProgramChange.load())return;
    for(auto* param:params){if(ticket!=completedTicket.load()||stopping.load())return;
        param->sendValueChangedMessageToListeners(param->convertTo0to1(param->get()));}
    if(ticket==completedTicket.load()&&!stopping.load()&&userProgramChange.load())
      owner.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
 }
 Values config()const noexcept{Values v;for(size_t i=0;i<params.size();++i)v[i]=params[i]->get();return v;}
 void setParams(const Values& input,const Values* previous=nullptr){
   const auto valid=pack(unpack(input));const auto before=previous?pack(unpack(*previous)):Values{};
   for(size_t i=0;i<valid.size();++i){
     auto*p=params[i];const auto normal=p->convertTo0to1(valid[i]);
     if(previous && std::abs(normal-p->convertTo0to1(before[i]))<=1e-7f)continue;
     if(std::abs(normal-p->convertTo0to1(p->get()))<=1e-7f)continue;
     // Typed values, toggle clicks and accessibility edits may not drag.
     // Explicit full-state clients are not user touches.
     const bool singleEdit=previous!=nullptr && touches[i]==0;
     if(singleEdit)touch(i,true);
     p->setValueNotifyingHost(normal);
     if(singleEdit)touch(i,false);
   }cv.notify_one();
 }
 enum class Origin { user, recall };
 void requestSource(int i,const juce::File& f,Origin origin,bool replacing=false){if(!validSlot(i))return;bool changed=false;
   {std::lock_guard lock(guard);const auto& current=hostSources[i];
    changed=f!=juce::File{}||req.files[i]!=juce::File{}||req.edits[i]!=SourceEdit{}||
      (current.revision==req.revision[i]&&(current.slot.audio||current.failed||current.slot.name.isNotEmpty()));
    cancelLoadLocked();stopBrowserLocked();bool relink=replacing&&req.files[i]!=juce::File{}&&(failedSlots[i]||req.files[i]==f);req.files[i]=f;if(!relink){req.edits[i]={};ui.sourceEdits[i]={};}failedSlots[i]=false;ui.sourceProfiles[i]={};++req.revision[i];++gen;
     ui.ready=false;ui.busy=true;ui.previewDirty=true;ui.sources[i]={};ui.result={};ui.names[i]=portableLabel(f.getFileName());ui.detectedRoot[i]=-1;ui.confidence[i]=0;ui.warnings[i]={};ui.status=juce::String::fromUTF8("Preparing source models…");}stopAudition();cv.notify_one();
   if(origin==Origin::user&&changed)stateNotification.triggerAsyncUpdate();
 }
 void changeSourceEdit(int i,const SourceEdit& edit,Origin origin){if(!validSlot(i))return;auto e=sanitizeEdit(edit);
   {std::lock_guard lock(guard);if(req.edits[i]==e)return;cancelLoadLocked();req.edits[i]=e;ui.sourceEdits[i]=e;++gen;ui.previewDirty=true;ui.busy=true;ui.ready=false;ui.result={};ui.status=juce::String::fromUTF8("Updating source model…");}
   stopAudition();cv.notify_one();
   if(origin==Origin::user)stateNotification.triggerAsyncUpdate();
 }
 void changeExportSettings(int n,float v,float gate,Origin origin){
   {std::lock_guard lock(guard);Phrase next={std::clamp(n,0,127),std::clamp(std::isfinite(v)?v:.8f,.001f,1.f),std::clamp(std::isfinite(gate)?gate:1.f,.001f,90.f)};
    if(next==req.phrase)return;cancelLoadLocked();req.phrase=next;++phraseRevision;ui.previewDirty=ui.ready;}
   cv.notify_one();
   if(origin==Origin::user)stateNotification.triggerAsyncUpdate();
 }
 void stopAudition(){auto n=auditionToken.load();auditionToken.store(((n>>4)+1)<<4);}
 // Called only while guard is held. Active sources are immutable and may be
 // shared with a preset snapshot while the worker prepares a replacement.
 preset::Document snapshotLocked()const {
    preset::Document d;d.captureContext=captureContext;d.metadata=active;d.values=config();d.edits=req.edits;d.phrase=req.phrase;d.slots=actual;return d;
 }
 bool dirtyLocked()const {
    if(forceDirty||req.edits!=saved.edits||req.phrase!=saved.phrase||config()!=saved.values)return true;
    for(int i=0;i<2;++i){
        const auto& ready=hostSources[i];
        if(ready.revision!=req.revision[i]){
            if(req.files[i]!=juce::File{}||saved.slots[i].audio)return true;
        }else if(ready.failed||ready.slot.audio!=saved.slots[i].audio||ready.slot.name!=saved.slots[i].name)return true;
    }
    return false;
 }
 void cancelLoadLocked(){
    if(loading.exchange(false)){++requestTicket;loadJob.reset();pendingHost.reset();offlineReady.notify_all();}
 }
 void stopBrowserLocked(){++browserTicket;browserTarget=-1;browserJob.reset();}
 std::uint64_t enqueue(preset::Document d,std::shared_ptr<const juce::MemoryBlock> state={}){
    std::lock_guard lock(guard);const auto ticket=++requestTicket;stopBrowserLocked();
    pendingHost=state;loadJob=LoadJob{ticket,std::move(d),std::move(state)};loading=true;presetError={};cv.notify_one();return ticket;
 }
 std::array<SlotCache,2> prepare(const preset::Document& d,const Cancel& stop) {
    std::array<SlotCache,2> out;
    for(int i=0;i<2;++i){auto& c=out[i];if(stop())throw std::runtime_error("Cancelled");
      const auto& pcm=d.slots[i].audio;if(!pcm)continue;
      c.source.audio=pcm;c.wave=makeWave(*pcm);c.model=analyze(*pcm,stop);
      if(!c.model)throw std::runtime_error("Could not analyze preset source");
      c.profile=sourceProfile(*c.model);c.edited=editModel(c.model,d.edits[i],stop);c.applied=d.edits[i];
    }return out;
 }
 std::unique_ptr<Graph> graphFor(const std::array<SlotCache,2>& s,const Cancel& stop) {
    auto graph=std::make_unique<Graph>();
    graph->pair=makePair(s[0].edited,s[1].edited,stop);
    for(int i=0;i<2;++i){graph->original[i]=s[i].source.audio;
      if(s[i].edited)graph->solo[i]=i==0?makePair(s[i].edited,{},stop):makePair({},s[i].edited,stop);}
    return graph;
 }
 void browserPreview(BrowserJob& j){
    auto stop=[&]{return stopping.load()||browserTicket.load()!=j.ticket;};
    try {
      auto valid=preset::validate(j.doc);if(!valid)throw std::runtime_error(valid.getErrorMessage().toStdString());
      if(stop())return;
      std::shared_ptr<const Audio> pcm;const auto settings=unpack(j.doc.values);
      float gain=juce::Decibels::decibelsToGain(settings.outputDb);
      if(validSlot(j.target)){pcm=j.doc.slots[j.target].audio;}
      else if(j.target==2&&(j.doc.slots[0].audio||j.doc.slots[1].audio)){
        auto s=prepare(j.doc,stop);auto pair=makePair(s[0].edited,s[1].edited,stop);
        pcm=std::make_shared<Audio>(renderPhrase(pair,settings,j.doc.phrase,stop));gain=1;
      }
      if(!pcm)throw std::runtime_error("No audio to preview.");
      if(stop())return;
      auto playback=std::make_unique<BrowserAudio>(BrowserAudio{j.ticket,j.target,gain,std::move(pcm)});
      std::lock_guard lock(guard);if(!stop()){browserAudio.store(std::move(playback));browserTarget=j.target;}
    }catch(const std::exception& e){std::lock_guard lock(guard);if(!stop()){presetError=juce::String::fromUTF8(e.what());browserTarget=-1;}}
 }
 void applyLoad(LoadJob& j,std::array<SlotCache,2>& slots,PairModel& pair,std::uint64_t& prepared,bool& validPreview) {
    auto stop=[&]{return stopping.load()||requestTicket.load()!=j.ticket;};
    try {
      auto& doc=j.doc;bool embed=true,dirty=false;
      preset::ProjectState::References refs{};std::array<juce::String,2> loadErrors{};
      auto valid=j.hostState?projectState.read(*j.hostState,doc,embed,dirty,refs):preset::validate(doc);
      if(!valid)throw std::runtime_error(valid.getErrorMessage().toStdString());
      for(int i=0;i<2;++i)if(refs[i]!=juce::File{}){
          doc.slots[i].name=portableLabel(refs[i].getFileName());
          try{doc.slots[i].audio=decode(refs[i].getFullPathName().toStdString(),stop).audio;}
          catch(const std::exception& e){if(stop())return;loadErrors[i]=juce::String::fromUTF8(e.what());}
      }
      auto next=prepare(doc,stop);auto graph=graphFor(next,stop);if(stop())return;
      {std::lock_guard lock(guard);if(stop())return;
      // Prepare every allocation-heavy copy first. A seqlock shields realtime
      // readers from a transition across graph + the host parameter atomics.
      auto meta=doc.metadata;auto baseline=doc;auto sourceSlots=doc.slots;
      UiState nextUI;nextUI.sourceEdits=doc.edits;
      nextUI.ready=bool(graph->pair.inputs[0]||graph->pair.inputs[1]);nextUI.previewDirty=nextUI.ready;
      nextUI.status=nextUI.ready?"Ready to play.":"Load a source to begin.";
      for(int i=0;i<2;++i){nextUI.names[i]=doc.slots[i].name;nextUI.sources[i]=next[i].wave;
        next[i].error=loadErrors[i];nextUI.warnings[i]=loadErrors[i];
        if(loadErrors[i].isNotEmpty())nextUI.status="Could not load a source. Choose a file to relink it.";
        nextUI.sourceProfiles[i]=next[i].profile;nextUI.detectedRoot[i]=next[i].model?next[i].model->detectedRoot:-1;
        nextUI.confidence[i]=next[i].model?next[i].model->rootConfidence:0;}
      auto g=gen.load()+1;graph->gen=g;
      // publish() may allocate its retired-pointer list, so prepare that
      // capacity in Publication before putting the epoch into transition.
      pub.reserveStore();++epoch;
      for(size_t i=0;i<params.size();++i){
        // No re-entrant host/UI callbacks while guard is held.
        if(params[i]->get()!=doc.values[i])
          static_cast<juce::AudioProcessorParameter*>(params[i])->setValue(params[i]->convertTo0to1(doc.values[i]));
      }
      exportPair=pair=graph->pair;pub.publishPrepared(std::move(graph));
      for(int i=0;i<2;++i){next[i].revision=++req.revision[i];req.files[i]=refs[i];
        failedSlots[i]=loadErrors[i].isNotEmpty();hostSources[i]={req.revision[i],sourceSlots[i],failedSlots[i]};}
      req.edits=doc.edits;req.phrase=doc.phrase;++phraseRevision;
      ++captureContext;actual=std::move(sourceSlots);active=std::move(meta);saved=std::move(baseline);saved.values=config();
      forceDirty=dirty;if(j.hostState)embedAudio=embed;
      std::swap(slots,next);ui=std::move(nextUI);
      stopAudition();validPreview=false;gen.store(g);prepared=g;preparedGeneration.store(g);
      pendingHost.reset();userProgramChange=!j.hostState;completedTicket=j.ticket;loading=false;presetError={};++epoch;
      offlineReady.notify_all();}pub.collect();triggerAsyncUpdate();
    }catch(const std::exception& e){std::lock_guard lock(guard);if(!stop()){
       presetError=juce::String::fromUTF8(e.what());pendingHost.reset();loading=false;offlineReady.notify_all();}}
 }
 void run() {
   std::array<SlotCache,2> slots;PairModel pair;std::uint64_t prepared=0;
   Values shown{};Phrase shownPhrase;bool validPreview=false;
   Values observed{};Phrase observedPhrase;auto lastEdit=std::chrono::steady_clock::now()-200ms;
   while(!stopping.load()){
     Requests r;std::optional<LoadJob> load;std::optional<BrowserJob> preview;std::optional<ExportJob> job;std::uint64_t g,pr;
     {std::unique_lock lock(guard);if(!loadJob&&!browserJob&&exportJobs.empty())cv.wait_for(lock,40ms);if(stopping)return;
       if(loadJob){load=std::move(loadJob);loadJob.reset();}
       else if(browserJob){preview=std::move(browserJob);browserJob.reset();}
       r=req;g=gen.load();pr=phraseRevision.load();
       if(!load&&!preview&&!exportJobs.empty()){job=std::move(exportJobs.front());exportJobs.pop_front();}}
     if(load){applyLoad(*load,slots,pair,prepared,validPreview);continue;}
     if(preview){browserPreview(*preview);continue;}
     if(job){performExport(*job);continue;}
     auto stop=[&](){return stopping.load()||gen.load()!=g||loading.load();};
     try{
       if(prepared!=g){
         for(int i=0;i<2;++i){if(slots[i].revision==r.revision[i])continue;
           SlotCache c;c.revision=r.revision[i];if(r.files[i]!=juce::File{}){
             try{c.source=decode(r.files[i].getFullPathName().toStdString(),stop);
                 {std::lock_guard lock(guard);if(!stop())hostSources[i]={r.revision[i],{portableLabel(r.files[i].getFileName()),c.source.audio},false};}
                 c.wave=makeWave(*c.source.audio);c.model=analyze(*c.source.audio,stop);if(c.model)c.profile=sourceProfile(*c.model);}
             catch(const std::exception& e){if(stop())throw;c.error=juce::String::fromUTF8(e.what());c.source={};c.wave={};}
           }if(stop())break;slots[i]=std::move(c);
         }if(stop())continue;
         auto graph=std::make_unique<Graph>();graph->gen=g;
         for(int i=0;i<2;++i){auto& slot=slots[i];if(!slot.edited||slot.applied!=r.edits[i]){slot.edited=editModel(slot.model,r.edits[i],stop);slot.applied=r.edits[i];}}
         graph->pair=makePair(slots[0].edited,slots[1].edited,stop);pair=graph->pair;
         for(int i=0;i<2;++i){graph->original[i]=slots[i].source.audio;
           if(slots[i].edited){graph->solo[i]=i==0?makePair(slots[i].edited,{},stop):makePair({},slots[i].edited,stop);}}
         if(stop())continue;pub.store(std::move(graph));prepared=g;preparedGeneration.store(g);offlineReady.notify_all();validPreview=false;
         {std::lock_guard lock(guard);if(stop())continue;exportPair=pair;ui.ready=bool(pair.inputs[0]||pair.inputs[1]);ui.busy=false;ui.previewDirty=ui.ready;
           bool error=false;for(int i=0;i<2;++i){auto& c=slots[i];actual[i]={c.source.audio?ui.names[i]:juce::String{},c.source.audio};
             hostSources[i]={r.revision[i],actual[i],c.error.isNotEmpty()};ui.sourceProfiles[i]=c.profile;ui.sources[i]=c.wave;ui.warnings[i]=c.error.isNotEmpty()?c.error:juce::String(c.source.warning);
             ui.detectedRoot[i]=c.model?c.model->detectedRoot:-1;ui.confidence[i]=c.model?c.model->rootConfidence:0;error|=c.error.isNotEmpty();failedSlots[i]=c.error.isNotEmpty();}
           ui.status=error?"Could not load a source. Choose a file to relink it.":ui.ready?"Ready to play.":"Load a source to begin.";}
       }
       if(stop())continue;
       auto values=config();if(observed!=values||observedPhrase!=r.phrase){observed=values;observedPhrase=r.phrase;lastEdit=std::chrono::steady_clock::now();
           std::lock_guard lock(guard);ui.previewDirty=ui.ready;}
       if(!(pair.inputs[0]||pair.inputs[1])||stop()||std::chrono::steady_clock::now()-lastEdit<120ms)continue;
       if(!validPreview||shown!=values||shownPhrase!=r.phrase){
          auto auditionGeneration=browserTicket.load();auto cancelled=[&](){return stop()||browserTicket.load()!=auditionGeneration||config()!=values||phraseRevision.load()!=pr;};
          auto a=std::make_shared<Audio>(renderPhrase(pair,unpack(values),r.phrase,cancelled));auto wave=makeWave(*a);
          auto pv=std::make_unique<Preview>();pv->gen=g;pv->phraseRevision=pr;pv->config=values;pv->audio=a;
          {std::lock_guard lock(guard);if(cancelled()||req.phrase!=r.phrase)continue;
            previews.store(std::move(pv));ui.result=wave;ui.previewDirty=false;}
          shown=values;shownPhrase=r.phrase;validPreview=true;
       }
     }catch(const std::exception& e){if(!stop()&&std::string_view(e.what())!="Cancelled"){
       std::lock_guard lock(guard);ui.status=juce::String::fromUTF8(e.what());ui.busy=false;if(prepared!=g){prepared=g;preparedGeneration.store(g);offlineReady.notify_all();}}}
   }
 }
 void observe(Event e)noexcept{
    int c=std::clamp(e.channel,1,16)-1,k=std::clamp(e.note,0,127);
    if(e.type==EventType::noteOn){auto& n=held[c][k];if(n<65535)++n;heldMask[k].fetch_or(1u<<c,std::memory_order_relaxed);}
    if(e.type==EventType::noteOff){auto& n=held[c][k];if(n)--n;if(!n)heldMask[k].fetch_and(~(1u<<c),std::memory_order_relaxed);}
    if(e.type==EventType::allNotesOff||e.type==EventType::allSoundOff){for(int i=0;i<128;++i){held[c][i]=0;heldMask[i].fetch_and(~(1u<<c),std::memory_order_relaxed);}}
 }
 void resetKeys()noexcept{held={};for(auto& h:heldMask)h.store(0,std::memory_order_relaxed);}
 void pushKey(int note,bool on,float vel){
   const auto a=wr.load(std::memory_order_relaxed),b=rd.load(std::memory_order_acquire);
   if(a-b>=uiEvents.size()){overflow.store(true,std::memory_order_release);return;}
   uiEvents[a%uiEvents.size()]={0,on?EventType::noteOn:EventType::noteOff,1,std::clamp(note,0,127),std::clamp(vel,0.f,1.f)};
   wr.store(a+1,std::memory_order_release);
 }
};
InstrumentProcessor::InstrumentProcessor():AudioProcessor(BusesProperties().withOutput("Output",juce::AudioChannelSet::stereo(),true)),p(std::make_unique<Impl>(*this)){}
InstrumentProcessor::~InstrumentProcessor(){
 std::lock_guard lock(p->saveGate->mutex);p->saveGate->target=nullptr;
}
bool InstrumentProcessor::isBusesLayoutSupported(const BusesLayout& l)const{return l.getMainInputChannelSet().isDisabled()&&l.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();}
void InstrumentProcessor::prepareToPlay(double sr,int block){p->sampleRate=std::clamp(sr,8000.,384000.);p->voices.prepare(p->sampleRate,block);
 p->resampler.prepare(p->sampleRate);p->soloVoice.prepare(p->sampleRate);p->lastGen=0;reset();}
void InstrumentProcessor::reset(){
 // Hosts can request silence without re-preparing the device. Discard only
 // already-published keyboard and audition requests; subsequent input is live.
 p->voices.panic();p->resetKeys();p->rd.store(p->wr.load(std::memory_order_acquire),std::memory_order_release);
 p->overflow.store(false,std::memory_order_release);
 p->playing=Audition::stop;p->lastToken=p->auditionToken.load();p->audible.store(0);
 p->finishedPreview.store(p->browserTicket.load());
 p->peakHold.store(0.f);p->overloadUntil.store(0);
}
void InstrumentProcessor::releaseResources(){reset();}
void InstrumentProcessor::processBlock(juce::AudioBuffer<float>& out,juce::MidiBuffer& midi){
 juce::ScopedNoDenormals denorm;if(out.getNumChannels()<2){out.clear();midi.clear();return;}for(int c=2;c<out.getNumChannels();++c)out.clear(c,0,out.getNumSamples());
 // Only offline DAW rendering may wait for asynchronous restore. The realtime path never takes this lock.
 if(isNonRealtime()&&(p->loading.load()||p->preparedGeneration.load()<p->gen.load())){
   const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(60);
   std::unique_lock lock(p->guard);if(!p->offlineReady.wait_until(lock,deadline,[&](){return p->stopping.load()||(!p->loading.load()&&p->preparedGeneration.load()>=p->gen.load());})){
      p->ui.status="Offline render timed out while preparing the source model.";}}
 const auto epoch=p->epoch.load();auto* g=p->pub.acquire();auto* pv=p->previews.acquire();auto wanted=p->gen.load();
 auto values=p->config();
 if((epoch&1)||p->epoch.load()!=epoch){p->pub.release();p->previews.release();midi.clear();out.clear();return;}
 if(g&&g->gen!=wanted)g=nullptr;
 if(p->lastGen!=wanted){p->voices.panic();p->resetKeys();p->lastGen=wanted;p->playing=Audition::stop;}
 auto token=p->auditionToken.load();if(p->lastToken!=token){p->lastToken=token;p->playing=Audition(token&15);p->head=0;p->soloVoice.reset(0x9e3779b9u*61u);}
 const Settings settings=unpack(values);const int len=out.getNumSamples();
 auto* l=out.getWritePointer(0);auto* r=out.getWritePointer(1);
 std::array<Event,64> events{};size_t used=0;int pos=0;
 auto flush=[&](int end){end=std::clamp(end,pos,len);
     // Render voice state even in audition mode to consume note-offs and avoid stuck notes.
     p->voices.render(g?&g->pair:nullptr,settings,std::span<const Event>(events.data(),used),{l+pos,r+pos,end-pos});
     pos=end;used=0;};
 auto add=[&](Event e){int offset=std::clamp(e.offset,0,len);if(used==events.size())flush(offset);
   e.offset=offset-pos;events[used++]=e;p->observe(e);};
 auto read=p->rd.load(std::memory_order_relaxed),write=p->wr.load(std::memory_order_acquire);
 if(p->overflow.exchange(false)){p->voices.panic();p->resetKeys();read=write;}
 while(read!=write){add(p->uiEvents[read%p->uiEvents.size()]);++read;}p->rd.store(read,std::memory_order_release);
 for(auto bytes:midi){Event e;if(convertMidi(bytes,e)){e.offset=bytes.samplePosition;add(e);}}midi.clear();flush(len);
 if(g&&p->playing!=Audition::stop){
    const auto kind=p->playing;const int slot=(kind==Audition::originalB||kind==Audition::rebuiltB||kind>=Audition::attackB)?1:0;
    const bool built=kind==Audition::rebuiltA||kind==Audition::rebuiltB||kind>=Audition::attackA;
    const bool result=kind==Audition::result;
    if(built&&g->solo[slot].inputs[slot]){
       Settings ss;ss.morph=float(slot);ss.roots[slot]={RootMode::manual,60};ss.outputDb=0;
       NoteControl ctrl;if(kind>=Audition::attackA)ctrl.layer=AuditionLayer(1+(unsigned(kind)-unsigned(Audition::attackA))%3);ctrl.ageSeconds=float(p->head/p->sampleRate);const bool more=p->soloVoice.render(g->solo[slot],ss,ctrl,{l,r,len});p->head+=len;
       const auto gain=juce::Decibels::decibelsToGain(settings.outputDb);out.applyGain(gain);if(!more)p->playing=Audition::stop;
    }else{
       auto* a=result?(pv&&pv->gen==wanted&&pv->phraseRevision==p->phraseRevision.load()&&pv->config==values?pv->audio.get():nullptr):(!built?g->original[slot].get():nullptr);
       if(a){const double step=double(rate)/p->sampleRate;const float gain=result?1.f:juce::Decibels::decibelsToGain(settings.outputDb);
         for(int i=0;i<len;++i){int at=int(p->head);if(at>=a->frames()){std::fill(l+i,l+len,0.f);std::fill(r+i,r+len,0.f);p->playing=Audition::stop;break;}
            p->resampler.stereo(*a,at,float(p->head-at),l[i],r[i]);l[i]*=gain;r[i]*=gain;p->head+=step;}
       }else{out.clear();p->playing=Audition::stop;}
    }
 }else if(!g)p->playing=Audition::stop;
 // Browser audition substitutes the output only, not the current patch or
 // MIDI voice lifecycle. Only the worker acquires/releases shared ownership.
 if(p->browserTarget.load()>=0&&p->finishedPreview.load()!=p->browserTicket.load()){
    const auto* clip=p->browserAudio.acquire();
    if(clip&&clip->ticket==p->browserTicket.load()&&p->browserTarget.load()==clip->target){
       if(p->browserPlayed!=clip->ticket){p->browserPlayed=clip->ticket;p->browserHead=0;}
       const auto& a=*clip->pcm;const double step=double(rate)/p->sampleRate;
       for(int i=0;i<len;++i){const int at=int(p->browserHead);
         if(at>=a.frames()){std::fill(l+i,l+len,0.f);std::fill(r+i,r+len,0.f);break;}
         p->resampler.stereo(a,at,float(p->browserHead-at),l[i],r[i]);l[i]*=clip->gain;r[i]*=clip->gain;p->browserHead+=step;}
       if(p->browserHead>=a.frames()){
          p->finishedPreview.store(clip->ticket);
       }
    }
    p->browserAudio.release();
 }
 const float peak=out.getNumSamples()>0?out.getMagnitude(0,out.getNumSamples()):0.f;const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();p->meterTick.store(ms,std::memory_order_relaxed);
 const float fall=float(std::exp(-double(len)/(p->sampleRate*.20)));p->peakHold.store(std::max(peak,p->peakHold.load(std::memory_order_relaxed)*fall),std::memory_order_relaxed);if(peak>1.0f)p->overloadUntil.store(ms+800,std::memory_order_relaxed);
 p->audible.store(int(p->playing),std::memory_order_relaxed);p->previews.release();p->pub.release();
}
UiState InstrumentProcessor::readUI()const{std::lock_guard lock(p->guard);auto s=p->ui;s.exportMessage=p->exportMessage;s.settings=unpack(p->config());s.activeAudition=Audition(p->audible.load());
 for(int i=0;i<128;++i)s.held[i]=p->heldMask[i].load(std::memory_order_relaxed)!=0;
 const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();s.overload=now<p->overloadUntil.load(std::memory_order_relaxed);s.outputPeakDb=now-p->meterTick.load(std::memory_order_relaxed)<500?juce::Decibels::gainToDecibels(p->peakHold.load(std::memory_order_relaxed),-120.f):-120.f;
 s.note=p->req.phrase.note;s.velocity=p->req.phrase.velocity;s.gateSeconds=p->req.phrase.gate;return s;}
void InstrumentProcessor::changeSettings(const Settings& s){{std::lock_guard lock(p->guard);p->cancelLoadLocked();}p->setParams(pack(s));}
void InstrumentProcessor::editSettings(const Settings& before,const Settings& after){{std::lock_guard lock(p->guard);p->cancelLoadLocked();}const auto previous=pack(before);p->setParams(pack(after),&previous);}
void InstrumentProcessor::parameterTouch(std::string_view id,bool begin){
 for(size_t i=0;i<std::size(paramSpecs);++i)if(id==paramSpecs[i].id){p->touch(i,begin);return;}
 jassertfalse;
}
void InstrumentProcessor::editSource(int i,const SourceEdit& edit){p->changeSourceEdit(i,edit,Impl::Origin::user);}
void InstrumentProcessor::openSource(int s,const juce::File& f){if(f!=juce::File{})p->requestSource(s,f,Impl::Origin::user,true);}
void InstrumentProcessor::removeSource(int s){p->requestSource(s,{},Impl::Origin::user);}
void InstrumentProcessor::audition(Audition a){auto n=p->auditionToken.load();p->auditionToken.store((((n>>4)+1)<<4)|unsigned(a));}
void InstrumentProcessor::keyboard(int k,bool on,float v){p->pushKey(k,on,v);}
void InstrumentProcessor::exportSettings(int n,float v,float gate){p->changeExportSettings(n,v,gate,Impl::Origin::user);}
void InstrumentProcessor::exportWav(const juce::File& f){
 std::lock_guard lock(p->guard);
 if(f==juce::File{})return;
 if(!p->ui.ready||p->loading.load()){
    p->exportNotice("Load a source before exporting.",true);return;
 }
 if(isSourceDestination(f,p->req.files)){
    p->exportNotice(sourceOverwriteMessage,true);return;
 }
 if(p->pendingExports>=Impl::maxPendingExports){
    p->exportNotice("Export queue full. Retry "+f.getFileName()+".",true);return;
 }
 p->exportJobs.push_back({p->exportPair,p->req.files,p->config(),p->req.phrase,f});
 ++p->pendingExports;p->exportNotice(juce::String::fromUTF8("Rendering WAV…"),false);p->cv.notify_one();
}
juce::Result InstrumentProcessor::capturePreset(preset::Document& out)const {
 std::lock_guard lock(p->guard);
 if(p->ui.busy||p->failedSlots[0]||p->failedSlots[1])return juce::Result::fail("Finish loading or relink the missing source before saving.");
 out=p->snapshotLocked();return juce::Result::ok();
}
std::uint64_t InstrumentProcessor::loadPreset(preset::Document doc){return p->enqueue(std::move(doc));}
void InstrumentProcessor::previewPreset(preset::Document doc,int target){
 if(target<0||target>2)return;
 std::lock_guard lock(p->guard);p->stopBrowserLocked();p->presetError={};
 p->browserJob=BrowserJob{p->browserTicket.load(),target,std::move(doc)};p->cv.notify_one();
}
void InstrumentProcessor::stopPresetPreview(){std::lock_guard lock(p->guard);p->stopBrowserLocked();p->cv.notify_one();}
PresetState InstrumentProcessor::presetState()const {
 std::lock_guard lock(p->guard);PresetState s;s.active=p->active;s.error=p->presetError;s.dirty=p->dirtyLocked();
 s.loading=p->loading.load();s.embedAudio=p->embedAudio;s.ticket=p->requestTicket.load();s.completed=p->completedTicket.load();
 s.previewTarget=p->finishedPreview.load()==p->browserTicket.load()?-1:p->browserTarget.load();return s;
}
EditorHost::PresetWriteReceipt InstrumentProcessor::presetWriteReceipt(){
 std::lock_guard lock(p->guard);
 return [weak=std::weak_ptr<Impl::SaveGate>(p->saveGate),context=p->captureContext,
         id=p->active.id,revision=p->active.revision](const preset::Metadata& metadata,const preset::Document* sound){
   auto gate=weak.lock();if(!gate)return false;
   std::lock_guard lifetime(gate->mutex);auto* impl=gate->target;if(!impl)return false;
   {
     std::lock_guard state(impl->guard);
     if(impl->captureContext!=context||impl->active.id!=id||impl->active.revision!=revision)return false;
     if(sound){
       if(sound->captureContext!=context)return false;
       impl->saved=*sound;impl->forceDirty=false;
     }else{
       // A batch can edit another instance's newer revision. Do not silently
       // adopt that sound as our baseline or defeat a later Save conflict.
       if(metadata.id!=id||metadata.revision==0||metadata.revision-1!=revision)return false;
     }
     impl->saved.metadata=metadata;impl->active=metadata;
   }
   impl->stateNotification.triggerAsyncUpdate();return true;
 };
}
void InstrumentProcessor::setEmbedProjectAudio(bool enabled){
 {std::lock_guard lock(p->guard);if(enabled==p->embedAudio)return;p->embedAudio=enabled;}
 p->stateNotification.triggerAsyncUpdate();
}
void InstrumentProcessor::getStateInformation(juce::MemoryBlock& result){
 preset::Document snapshot;bool embed=true,dirty=false;
 preset::ProjectState::References requested{},missing{};
 std::array<bool,2> pending{};
 {std::lock_guard lock(p->guard);
  if(p->pendingHost){result=*p->pendingHost;return;}
  snapshot=p->snapshotLocked();embed=p->embedAudio;dirty=p->dirtyLocked();requested=p->req.files;
  for(int i=0;i<2;++i){
      const auto& ready=p->hostSources[i];pending[i]=ready.revision!=p->req.revision[i];
      snapshot.slots[i]=pending[i]?preset::Slot{}:ready.slot;
      if(!pending[i]&&ready.failed){snapshot.slots[i]={};missing[i]=requested[i];}
  }
 }
 // Capture the command already accepted by the user, not the last audible
 // graph. Only an as-yet undecoded replacement needs file I/O here. Neither
 // analysis nor the audio callback waits on this project-save operation.
 for(int i=0;i<2;++i)if(pending[i]&&requested[i]!=juce::File{}){
    try{snapshot.slots[i]={portableLabel(requested[i].getFileName()),decode(requested[i].getFullPathName().toStdString()).audio};}
    catch(const std::exception&){missing[i]=requested[i];}
 }
 const auto r=p->projectState.write(snapshot,embed,dirty,result,missing);
 if(!r){std::lock_guard lock(p->guard);p->presetError=r.getErrorMessage();}
}
void InstrumentProcessor::setStateInformation(const void* bytes,int n){
 if(!bytes||n<=0)return;
 if(preset::ProjectState::matches(bytes,size_t(n))){
   if(size_t(n)>preset::ProjectState::maxBytes)return;
   const auto ticket=p->enqueue({},std::make_shared<const juce::MemoryBlock>(bytes,size_t(n)));
   // Unlike interactive Load, the DAW's state call is synchronous: VST3
   // snapshots the parameter values immediately on return, even before its
   // first block. The worker does all disk access and analysis; only the
   // caller restoring the project may wait, never the realtime callback.
   std::unique_lock lock(p->guard);
   p->offlineReady.wait_for(lock,std::chrono::seconds(120),[&]{
       return p->stopping.load()||p->requestTicket.load()!=ticket||!p->loading.load();
   });
   if(p->requestTicket.load()==ticket&&p->loading.load()){
      p->cancelLoadLocked();p->presetError="Project audio preparation timed out.";
   }return;
 }
 if(n>1024*1024)return;auto doc=getXmlFromBinary(bytes,n);
 if(!doc||!doc->hasTagName("MORPH_INSTRUMENT")||doc->getIntAttribute("schema")!=1)return;
 {std::lock_guard lock(p->guard);p->cancelLoadLocked();p->stopBrowserLocked();++p->captureContext;
  p->active={};p->active.id=juce::Uuid{}.toString();p->active.name="Init";p->saved={};p->saved.metadata=p->active;p->forceDirty=false;}
 auto v=pack(Settings{});for(size_t i=0;i<v.size();++i)v[i]=float(doc->getDoubleAttribute(paramSpecs[i].id,v[i]));p->setParams(v);
 p->changeExportSettings(doc->getIntAttribute("previewNote",60),float(doc->getDoubleAttribute("velocity",.8)),float(doc->getDoubleAttribute("gate",1)),Impl::Origin::recall);
 for(int i=0;i<2;++i){auto path=doc->getStringAttribute(i==0?"fileA":"fileB");p->requestSource(i,path.isNotEmpty()&&juce::File::isAbsolutePath(path)?juce::File(path):juce::File{},Impl::Origin::recall);
 if(auto* node=doc->getChildByName(i==0?"editA":"editB")){SourceEdit e;e.attackDb=float(node->getDoubleAttribute("attackDb"));e.fadeInMs=float(node->getDoubleAttribute("fadeInMs"));for(int k=0;k<5;++k){auto suffix=juce::String(k);e.pitch.time[k]=node->getDoubleAttribute("pt"+suffix,e.pitch.time[k]);e.pitch.value[k]=node->getDoubleAttribute("pv"+suffix);e.dynamics.time[k]=node->getDoubleAttribute("dt"+suffix,e.dynamics.time[k]);e.dynamics.value[k]=node->getDoubleAttribute("dv"+suffix);}p->changeSourceEdit(i,e,Impl::Origin::recall);}}
}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new morph::instrument::InstrumentProcessor();}
