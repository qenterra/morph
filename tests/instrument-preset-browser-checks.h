// Private synthetic test fixtures only; none are installed or bundled as sounds.
namespace pb = mi::preset;
struct PresetUiScratch {
    File dir=File::getSpecialLocation(File::tempDirectory).getNonexistentChildFile("morph-preset-ui-test","");
    String prior=SystemStats::getEnvironmentVariable("MORPH_PRESET_USER_ROOT",{});
    String priorFactory=SystemStats::getEnvironmentVariable("MORPH_PRESET_FACTORY_ROOT",{});
    static void env(const char* key,const String& v){
#if JUCE_WINDOWS
        _wputenv_s(String(key).toWideCharPointer(),v.toWideCharPointer());
#else
        if(v.isEmpty())unsetenv(key);else setenv(key,v.toRawUTF8(),1);
#endif
    }
    PresetUiScratch(){require(dir.createDirectory().wasOk(),"create isolated fixture directory");
        env("MORPH_PRESET_USER_ROOT",dir.getChildFile("User").getFullPathName());
        env("MORPH_PRESET_FACTORY_ROOT",dir.getChildFile("Factory").getFullPathName());}
    ~PresetUiScratch(){env("MORPH_PRESET_USER_ROOT",prior);env("MORPH_PRESET_FACTORY_ROOT",priorFactory);dir.deleteRecursively();}
};
struct PresetUiHost final:Host{
    mi::PresetState status;pb::Document current;int loads=0,previews=0,stops=0,saves=0;
    PresetUiHost(){current.metadata.id=pb::Library::newId();current.metadata.name="Init";current.captureContext=1;status.active=current.metadata;}
    Result capturePreset(pb::Document& out)const override{out=current;return Result::ok();}
    uint64_t loadPreset(pb::Document d)override{++loads;d.captureContext=current.captureContext+1;current=std::move(d);status.active=current.metadata;status.dirty=false;status.completed=++status.ticket;return status.ticket;}
    std::shared_ptr<ui::patch::Mailbox> receipts=std::make_shared<ui::patch::Mailbox>();
    PresetWriteReceipt presetWriteReceipt()override{
        return [this,weak=std::weak_ptr(receipts)](const pb::Metadata& m,const pb::Document* doc){
            auto box=weak.lock();if(!box)return false;
            std::optional<pb::Document> sound;if(doc)sound=*doc;
            std::lock_guard lock(box->mutex);
            box->results.emplace_back([this,m,sound=std::move(sound)]{
                if(sound){require(sound->captureContext==current.captureContext,"save lost captured patch identity");++saves;current=*sound;status.dirty=false;}
                current.metadata=m;status.active=m;
            });
            return true;
        };
    }
    void previewPreset(pb::Document d,int target)override{require(d.slots[0].audio!=nullptr,"preview missing input");++previews;status.previewTarget=target;}
    void stopPresetPreview()override{++stops;status.previewTarget=-1;}
    mi::PresetState presetState()const override{ui::patch::deliver(receipts);return status;}
    void setEmbedProjectAudio(bool v)override{status.embedAudio=v;}
};
inline pb::Document presetUiFixture(String name,String type,String bank,String author,int index){
    pb::Document d;d.metadata.name=name;d.metadata.author=author;d.metadata.category=type;d.metadata.bank=bank;
    d.metadata.tags={"Synthetic",index%2?"Bright":"Soft"};d.metadata.notes="A short synthetic test tone paired with a decaying impulse.";
    d.values[0]=.08f*index;
    for(int k=0;k<2;++k){auto a=std::make_shared<morph::Audio>();for(auto& channel:a->ch){channel.resize(2400+index*11+k*120);
        for(size_t i=0;i<channel.size();++i)channel[i]=(float)(k?(i%600==0?.23:0):.08*std::sin((i+1)*(.05+.007*index)));}
        d.slots[k].name=k?"impulse.wav":"test-tone.wav";d.slots[k].audio=std::move(a);}
    return d;
}
#include "instrument-preset-write-checks.h"
#include "instrument-preset-audition-checks.h"
void presetUiChecks(const File& output={}){
    if(output==File{}){presetWriteChecks();presetAuditionChecks();}
    PresetUiScratch scope;
    pb::Library lib(scope.dir.getChildFile("User"),scope.dir.getChildFile("Factory"));
    StringArray names={"Amber Wire","Chalk Lines","Folded Glass","Midnight Brass","Paper Keys","Soft Relay","Velvet Current","Violet Circuit"};
    StringArray types={"Lead","Keys","Pluck","Brass","Keys","Texture","Bass","Lead"};
    std::vector<pb::Metadata> metas;
    for(int i=0;i<names.size();++i){auto d=presetUiFixture(names[i],types[i],i%2?"Current":"Signals",i%2?"Studio B":"Studio A",i);
        pb::Metadata m;require(lib.save(d,m).wasOk(),"save synthetic fixture");if(i%3==0)require(lib.setFavorite(m.id,true).wasOk(),"favorite fixture");metas.push_back(m);}
    require(scope.dir.getChildFile("Factory").createDirectory().wasOk(),"create isolated factory");
    auto factory=presetUiFixture("Hollow Index","Pad","Factory / Test","Fixture",7);factory.metadata.id=pb::Library::newId();
    require(pb::writeAtomic(scope.dir.getChildFile("Factory/fixture.morphpreset"),factory).wasOk(),"write private factory fixture");

    Shell shell;PresetUiHost host;std::unique_ptr<AudioProcessorEditor> editor(mi::makeInstrumentEditor(shell,host));editor->setVisible(true);
    auto& browser=as<ui::patch::Browser>(*editor,"preset-browser");auto& list=as<ListBox>(*editor,"preset-list");
    auto update=[&](auto predicate,const char* why){for(int i=0;i<1250;++i){browser.tick(false);if(predicate())return;Thread::sleep(4);}throw std::runtime_error(why);};
    auto captureAtSizes=[&](const String& state,bool inspector=false){
        if(output==File{})return;
        require(output.createDirectory().wasOk(),"create native browser captures");
        for(double f:{.75,1.,1.75}){
            editor->setSize(roundToInt(900*f),roundToInt(908*f));
            if(f==.75&&inspector)click(*editor,"preset-details");
            shot(*editor,output.getChildFile("morph-preset-"+state+"-"+String(roundToInt(100*f))+".png"),f==1.?2.f:1.f);
            if(f==.75&&inspector)click(*editor,"preset-details");
        }
        editor->setSize(900,908);
    };
    auto rows=[&]{return list.getListBoxModel()->getNumRows();};
    auto sourceName=[&]{return as<Label>(*editor,"preset-detail-description").getTitle();};
    click(*editor,"preset-open");require(browser.isVisible()&&!as<Button>(*editor,"about-trigger").isAccessible(),"browser did not isolate deck");
    update([&]{return rows()==9&&as<Button>(*editor,"preset-preview-c").isEnabled();},"browse synthetic and factory presets");
    require(sourceName().contains("test-tone.wav"),"source A metadata absent from inspector accessibility");
    list.selectRow(2);auto before=host.current.metadata.id;auto beforeLoads=host.loads;
    update([&]{return as<Button>(*editor,"preset-preview-c").isEnabled();},"selected preview never ready");
    for(int i=0;i<3;++i){click(*editor,"preset-preview-"+String::charToString((juce_wchar)('a'+i)));
        update([&]{return host.status.previewTarget==i;},"preview target mismatch");}
    require(host.current.metadata.id==before&&host.loads==beforeLoads&&!host.status.dirty,"preview mutated active sound");
    click(*editor,"preset-stop");require(host.status.previewTarget==-1,"stop preview");
    click(*editor,"preset-scope-3");require(rows()==3,"favorites filter");click(*editor,"preset-scope-1");require(rows()==1,"factory scope");
    click(*editor,"preset-scope-0");auto& type=as<ComboBox>(*editor,"preset-filter-types");type.setText("Keys",sendNotificationSync);
    require(rows()==2,"category filter");click(*editor,"preset-clear");auto& s=as<TextEditor>(*editor,"preset-search");
    s.setText("violet missing-tag",false);s.onTextChange();require(rows()==0,"token search did not intersect terms");
    require(!as<Button>(*editor,"preset-preview-a").isVisible()&&!as<Button>(*editor,"preset-load").isVisible()
        &&sourceName().isEmpty(),"empty inspector exposes controls or metadata for previous selection");
    captureAtSizes("empty-search");
    s.setText("violet",false);s.onTextChange();require(rows()==1,"named search");
    click(*editor,"preset-clear");click(*editor,"preset-sort-author");click(*editor,"preset-sort-name");
    list.selectRow(0);update([&]{return as<Button>(*editor,"preset-preview-a").isEnabled();},"detail missing");
    if(output!=File{}){require(output.createDirectory().wasOk(),"capture directory unavailable");for(double f:{.75,1.,1.75}){
        editor->setSize(roundToInt(900*f),roundToInt(908*f));auto suffix=String(roundToInt(100*f));
        shot(*editor,output.getChildFile("morph-preset-browser-"+suffix+".png"),f==1.?2.f:1.f);
        if(f==.75){click(*editor,"preset-details");shot(*editor,output.getChildFile("morph-preset-details-75.png"));click(*editor,"preset-details");}}
        editor->setSize(900,908);}
    host.status.dirty=true;browser.tick(false);
    click(*editor,"preset-load");require(as<Component>(*editor,"preset-sheet").isVisible()&&host.loads==0,"dirty guard missing");click(*editor,"preset-cancel");
    require(host.loads==0&&host.status.dirty,"Cancel discarded dirty sound");
    String toLoad=list.getListBoxModel()->getNameForRow(list.getSelectedRow());
    auto tm=Time::getCurrentTime();MouseEvent dbl(Desktop::getInstance().getMainMouseSource(),{},ModifierKeys{},1,0,0,0,0,&list,&list,tm,{},tm,2,false);
    list.getListBoxModel()->listBoxItemDoubleClicked(list.getSelectedRow(),dbl);
    click(*editor,"preset-secondary");
    update([&]{return host.loads==1&&!browser.isVisible()&&as<Button>(*editor,"preset-header-save").isEnabled();},"explicit discard/load did not complete");
    require(host.current.metadata.name==toLoad,"loaded wrong preset");
    host.status.dirty=true;browser.tick(false);require(as<Button>(*editor,"preset-open").getButtonText().endsWith("*"),"dirty label");
    auto oldId=host.current.metadata.id;auto oldRev=host.current.metadata.revision;click(*editor,"preset-header-save");
    update([&]{return host.saves==1&&as<Button>(*editor,"preset-header-save").isEnabled();},"ordinary Save did not complete");
    require(host.current.metadata.id==oldId&&host.current.metadata.revision>oldRev,"Save did not update same preset");
    // Open a factory fixture. Editing it must open Save As, never update Factory.
    click(*editor,"preset-open");click(*editor,"preset-scope-1");list.selectRow(0);
    list.getListBoxModel()->returnKeyPressed(0);
    update([&]{return !browser.isVisible()&&host.current.metadata.id==factory.metadata.id&&as<Button>(*editor,"preset-header-save").isEnabled();},"factory load");
    click(*editor,"preset-header-save");require(as<Component>(*editor,"preset-sheet").isVisible(),"Factory Save didn't protect original");
    as<TextEditor>(*editor,"preset-name").setText("Personal copy",false);as<TextEditor>(*editor,"preset-author").setText("Fixture author",false);
    as<TextEditor>(*editor,"preset-category").setText("Keys",false);as<TextEditor>(*editor,"preset-bank").setText("Personal",false);
    captureAtSizes("save");
    auto& formName=as<TextEditor>(*editor,"preset-name");
    formName.setText({},false);click(*editor,"preset-confirm");
    require(as<ui::patch::Sheet>(*editor,"preset-sheet").issue.isNotEmpty(),"blank preset name missing feedback");
    captureAtSizes("save-invalid");
    formName.setText("Personal copy",false);if(formName.onTextChange)formName.onTextChange();
    click(*editor,"preset-confirm");
    update([&]{return host.current.metadata.name=="Personal copy"&&as<Button>(*editor,"preset-import").isEnabled();},"Factory Save As did not complete");
    pb::Document stored;require(host.current.metadata.id!=factory.metadata.id&&lib.load(host.current.metadata.id,stored).wasOk()
        &&stored.slots[0].audio&&stored.metadata.author=="Fixture author","portable Save As or metadata failed");
    click(*editor,"preset-scope-0");
    auto dropped=presetUiFixture("Imported patch","Bass","Imported","Test",4);dropped.metadata.id=pb::Library::newId();
    auto file=scope.dir.getChildFile("external.morphpreset");require(pb::writeAtomic(file,dropped).wasOk(),"prepare drop fixture");
    auto target=dynamic_cast<FileDragAndDropTarget*>(&browser);StringArray drop{file.getFullPathName()};
    require(target&&target->isInterestedInFileDrag(drop),"portable drop not recognized");target->filesDropped(drop,0,0);
    update([&]{return rows()==11;},"drop did not import portable preset");
    require(host.current.metadata.name=="Personal copy","import changed active sound");
    dropped.metadata.name="Conflicting patch";require(pb::writeAtomic(file,dropped).wasOk(),"conflict fixture");
    target->filesDropped(drop,0,0);update([&]{return as<Component>(*editor,"preset-sheet").isVisible();},"ambiguous import not confirmed");
    click(*editor,"preset-confirm");update([&]{return rows()==12;},"Keep both did not preserve both patches");
    // A malformed library file is isolated: it cannot audition/load/export, and healthy patches remain playable.
    std::vector<pb::Entry> inventory;require(lib.scan(inventory).wasOk(),"inventory before corruption fixture");
    auto bad=std::find_if(inventory.begin(),inventory.end(),[&](const auto& e){return e.metadata.id==metas[1].id;});require(bad!=inventory.end(),"locate staged fixture");
    require(bad->file.replaceWithText("damaged fixture"),"damage only private fixture");inventory.clear();
    require(lib.rebuildIndex(inventory).wasOk(),"metadata refresh after corruption");browser.open();
    s.setText(metas[1].name,false);s.onTextChange();
    update([&]{return rows()==1&&as<Label>(*editor,"preset-detail-description").getText().containsIgnoreCase("damaged");},"damaged preset not visibly quarantined");
    require(!as<Button>(*editor,"preset-load").isEnabled()&&!as<Button>(*editor,"preset-preview-c").isEnabled(),"damaged row still usable");
    captureAtSizes("damaged",true);
    s.setText("Violet Circuit",false);s.onTextChange();update([&]{return rows()==1&&as<Button>(*editor,"preset-load").isEnabled()&&as<Button>(*editor,"preset-preview-a").isEnabled();},"damaged row blocked healthy library");
    // Check an unbroken long name alongside type/author and verify the full text remains accessible.
    auto edge=presetUiFixture("Long "+String::repeatedString("Oscillator",12),"Multilayered Harmonics","Session bank",
                              String::repeatedString("Author",15),4);
    edge.metadata.notes=String::repeatedString("Long note with articulation and dynamics. ",30);
    pb::Metadata edgeSaved;require(lib.save(edge,edgeSaved).wasOk(),"save private long-name fixture");
    browser.open();s.setText("Oscillator",false);s.onTextChange();
    update([&]{return rows()==1&&sourceName().contains(edge.metadata.name)&&as<Button>(*editor,"preset-preview-c").isEnabled();},"full detail text lost");
    captureAtSizes("long-name",true);
    auto& textSearch=as<TextEditor>(*editor,"preset-search");auto& returnButton=as<Button>(*editor,"preset-close");
    require(textSearch.getBounds().getY()==returnButton.getBounds().getY()
            &&textSearch.getHeight()==returnButton.getHeight(),"header field and action fail vertical alignment");
    require(as<Button>(*editor,"preset-sort-name").getX()+8==list.getX()+26,"name column and data gutter differ");
    auto tabOrder=KeyboardFocusTraverser{}.getAllComponents(&browser);
    require(std::find(tabOrder.begin(),tabOrder.end(),&textSearch)!=tabOrder.end()
            &&std::find(tabOrder.begin(),tabOrder.end(),&list)!=tabOrder.end(),"search or list absent from keyboard traversal");
    click(*editor,"preset-close");require(!browser.isVisible()&&as<Button>(*editor,"about-trigger").isAccessible(),"browser did not restore main editor");
    click(*editor,"about-trigger");require(as<Component>(*editor,"instrument-about").isVisible(),"original logo no longer opens About");
    // A DAW may close the editor immediately after Save. Queue a slow read ahead
    // of the explicit write; only that write must outlive the editor mailbox.
    {
        std::unique_ptr<AudioProcessorEditor> brief(mi::makeInstrumentEditor(shell,host));brief->setVisible(true);
        auto& shortBrowser=as<ui::patch::Browser>(*brief,"preset-browser");shortBrowser.open();
        for(int i=0;i<600&&as<ListBox>(*brief,"preset-list").getListBoxModel()->getNumRows()<12;++i){shortBrowser.tick(false);Thread::sleep(4);}
        shortBrowser.dismiss();shortBrowser.tick(false);
        auto release=std::make_shared<WaitableEvent>();auto drained=std::make_shared<WaitableEvent>();
        ui::patch::io().addJob([release]{release->wait(3000);});
        auto originalRevision=host.current.metadata.revision;host.status.dirty=true;host.current.values[0]=.923f;
        click(*brief,"preset-header-save");brief.reset();release->signal();ui::patch::io().addJob([drained]{drained->signal();});require(drained->wait(3000),"save queue stalled");
        pb::Document persisted;require(lib.load(host.current.metadata.id,persisted).wasOk()&&persisted.values[0]==.923f&&persisted.metadata.revision>originalRevision,"closing the editor dropped a confirmed preset write");
    }
    std::cout<<"Preset browser: isolated synthetic library, selection, 3 independent auditions, scope/filter/sort/search, 3 scales, dirty guards, explicit load, same-ID save, protected factory Save As, drop/conflict, About restoration.\n";
}
