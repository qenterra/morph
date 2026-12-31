#pragma once
#include "preset-browser-sheet.h"

namespace morph::instrument::ui::patch {
class Browser final:public Component,private ListBoxModel,public FileDragAndDropTarget,public DragAndDropContainer{
    struct Data {Result result=Result::ok();preset::Document doc;preset::Metadata meta;preset::ImportReport report;bool acknowledged=false;};
    struct Inventory {Result result=Result::ok();std::vector<preset::Entry> entries;String author;};
    struct Probe {Result result=Result::ok();preset::Summary summary;};
    using Entry=preset::Entry;using Metadata=preset::Metadata;using Library=preset::Library;using Document=preset::Document;
    using Callback=std::function<void()>;
    EditorHost& host;Header& header;Skin theme;
    File folder;std::shared_ptr<Library> library;
    std::shared_ptr<Mailbox> mailbox=std::make_shared<Mailbox>();
    Component body;
    ListBox list{"Preset list",nullptr};
    TextEditor search;Label emptyMessage,accessibleDetails;
    ComboBox banks,types,tagChoice;
    std::array<Action,5> scopes;std::array<Action,3> sort;std::array<Action,3> audition;
    Action close,more,importButton,load,star,details,clear,stop;
    Sheet sheet;std::unique_ptr<FileChooser> fileChooser;
    std::vector<Entry> all;std::vector<size_t> visibleRows;
    String selected,rememberedAuthor,notice,oldError,categoryFilter,bankFilter,tagFilter;
    preset::Summary summary;String summaryId;std::uint64_t selectionToken=0,previewToken=0,waitingTicket=0;
    juce::int64 dragPress=-1;String waitingId;int scope=0,order=0;bool asc=true,complexSelection=false,scanning=false,busy=false,rescan=false,initialized=false,dragOver=false,narrow=false,detailOpen=false,problem=false;
    double nextScan=0;PresetState cached;std::uint64_t completionLatch=0;
    static StringArray scopesText(){return {"All presets","Factory","User","Favorites","Recent"};}
    static File selectedRoot(String var,File fallback){auto value=SystemStats::getEnvironmentVariable(var,{});return File::isAbsolutePath(value)?File(value):fallback;}
public:
    Callback enter,leave;
    explicit Browser(EditorHost& h,Header& hd,File root={},File factory={}):host(h),header(hd),
        folder(root!=File{}?root:selectedRoot("MORPH_PRESET_USER_ROOT",Library::defaultRoot())),
        library(std::make_shared<Library>(folder,factory!=File{}?factory:selectedRoot("MORPH_PRESET_FACTORY_ROOT",{}))){
        setComponentID("preset-browser");setName("Preset browser");setTitle(getName());setOpaque(true);
        setLookAndFeel(&theme);setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        addAndMakeVisible(body);addChildComponent(sheet);
        header.browser.onClick=[this]{open();};header.previous.onClick=[this]{step(-1);};header.next.onClick=[this]{step(1);};
        header.save.onClick=[this]{savePatch(false);};header.favorite.onClick=[this]{favorite(cached.active.id);};
        header.menu.onClick=[this]{menu(header.menu);};
        setField(search,"search","Search presets",320);
        search.setTextToShowWhenEmpty("Search names, authors or tags",quiet);
        search.onTextChange=[this]{filter();};search.onEscapeKey=[this]{if(search.isEmpty())dismiss();else search.clear();};
        search.onReturnKey=[this]{if(current())requestLoad(selected);};body.addAndMakeVisible(search);
        emptyMessage.setComponentID("preset-empty");emptyMessage.setJustificationType(Justification::centred);emptyMessage.setFont(font(16));emptyMessage.setColour(Label::textColourId,sub);emptyMessage.setInterceptsMouseClicks(false,false);
        accessibleDetails.setComponentID("preset-detail-description");accessibleDetails.setInterceptsMouseClicks(false,false);accessibleDetails.setFont(font(13));accessibleDetails.setColour(Label::textColourId,sub);accessibleDetails.setJustificationType(Justification::topLeft);accessibleDetails.setMinimumHorizontalScale(1.f);accessibleDetails.setBorderSize({});
        body.addAndMakeVisible(accessibleDetails);
        list.setModel(this);list.setMultipleSelectionEnabled(true);list.setRowHeight(37);
        identify(list,"preset-list","Presets");list.setOutlineThickness(0);
        list.getViewport()->setScrollBarThickness(5);body.addAndMakeVisible(list);body.addAndMakeVisible(emptyMessage);
        for(auto pair:std::array<std::pair<ComboBox*,String>,3>{{{&banks,"Banks"},{&types,"Types"},{&tagChoice,"Tags"}}}){
            identify(*pair.first,"preset-filter-"+pair.second.toLowerCase(),pair.second);
            pair.first->setTooltip("Filter by "+pair.second.toLowerCase());body.addAndMakeVisible(*pair.first);
        }
        banks.onChange=[this]{bankFilter=banks.getSelectedId()>1?banks.getText():String{};filter();};
        types.onChange=[this]{categoryFilter=types.getSelectedId()>1?types.getText():String{};filter();};
        tagChoice.onChange=[this]{tagFilter=tagChoice.getSelectedId()>1?tagChoice.getText():String{};filter();};
        for(int i=0;i<5;++i){auto s=scopesText()[i];scopes[i].init(body,"scope-"+String(i),s,s,Action::side);
            scopes[i].onClick=[this,i]{scope=i;if(i==4){order=3;asc=false;}else if(order==3){order=0;asc=true;}filter();};}
        for(int i=0;i<3;++i){String s=std::array<const char*,3>{"Name","Type","Author"}[i];
            sort[i].init(body,"sort-"+s.toLowerCase(),"Sort by "+s,s,Action::heading);
            sort[i].onClick=[this,i]{asc=order==i?!asc:true;order=i;filter();};}
        close.init(body,"close","Return to instrument","Instrument",Action::soft,Glyph::back);close.onClick=[this]{dismiss();};
        importButton.init(body,"import","Import preset or bank","Import");importButton.onClick=[this]{chooseImport();};
        more.init(body,"actions","Library actions","",Action::soft,Glyph::menu);more.onClick=[this]{menu(more);};
        clear.init(body,"clear","Clear search and filters","Clear filters",Action::plain);
        clear.onClick=[this]{categoryFilter={};bankFilter={};tagFilter={};search.clear();options();filter();};
        details.init(body,"details","Show selected preset details","Details");details.onClick=[this]{detailOpen=!detailOpen;resized();};
        load.init(body,"load","Load selected preset","Load preset",Action::primary);load.onClick=[this]{requestLoad(selected);};
        star.init(body,"favorite","Favorite selected preset","",Action::plain,Glyph::star);star.onClick=[this]{favorite(selected);};
        stop.init(body,"stop","Stop preview","Stop",Action::plain);stop.onClick=[this]{stopAudition();};
        for(int i=0;i<3;++i){String s=String::charToString((juce_wchar)('A'+i));
            audition[i].init(body,"preview-"+s.toLowerCase(),i==2?"Preview hybrid C":"Preview original "+s,s,Action::soft,Glyph::play);
            audition[i].onClick=[this,i]{preview(i);};}
        sheet.dismiss=[this]{hideSheet();};tick(false);scan();
    }
    ~Browser()override{mailbox.reset();host.stopPresetPreview();list.setModel(nullptr);fileChooser.reset();setLookAndFeel(nullptr);}
    void open(){
        if(!isVisible()){if(enter)enter();setVisible(true);toFront(false);}
        if(getPeer()&&isShowing()&&!sheet.isVisible())search.grabKeyboardFocus();
        nextScan=Time::getMillisecondCounterHiRes()+6000;scan();
    }
    void dismiss(){
        if(sheet.isVisible()){auto f=sheet.cancel.onClick;if(f)f();return;}
        stopAudition();detailOpen=false;setVisible(false);if(leave)leave();
    }
    void scaleChanged(float factor){bool n=factor<.84f;if(n!=narrow){narrow=n;resized();}}
    void tick(bool periodic=true){
        auto alive=mailbox;deliver(alive);cached=host.presetState();
        String n=cached.active.name.isEmpty()?"Init":cached.active.name;auto caption=n+(cached.dirty?" *":"");
        if(header.browser.getButtonText()!=caption){header.browser.setButtonText(caption);header.browser.setTitle("Open preset browser: "+n+(cached.dirty?", modified":""));header.browser.setTooltip(header.browser.getTitle());}
        auto* active=entry(cached.active.id);
        header.favorite.setEnabled(active!=nullptr&&active->problem.isEmpty()&&!busy);header.favorite.mark(active&&active->favorite);
        header.previous.setEnabled(!busy&&!cached.loading&&std::any_of(visibleRows.begin(),visibleRows.end(),[this](size_t i){return i<all.size()&&all[i].problem.isEmpty();}));header.next.setEnabled(header.previous.isEnabled());
        header.save.setEnabled(!busy&&!cached.loading);
        if(cached.error.isNotEmpty()&&cached.error!=oldError)setNotice(cached.error,true);oldError=cached.error;
        if(waitingTicket&&!cached.loading){
            if(cached.completed==waitingTicket){auto id=waitingId;waitingTicket=0;waitingId={};setNotice("Loaded "+cached.active.name);
                if(id.isNotEmpty()&&entry(id)){auto lib=library;schedule(mailbox,[lib,id]{return lib->markUsed(id);},[this](Result r){if(r.failed())setNotice(r.getErrorMessage(),true);scan();});}
                if(isVisible()&&!sheet.isVisible())dismiss();}
            else if(cached.ticket>=waitingTicket){waitingTicket=0;waitingId={};if(cached.error.isNotEmpty())setNotice(cached.error,true);}
        }
        controls();
        if(periodic&&isVisible()&&!busy&&!sheet.isVisible()&&!scanning&&Time::getMillisecondCounterHiRes()>=nextScan)scan();
    }
    bool keyPressed(const KeyPress& k)override{
        if(sheet.isVisible())return sheet.keyPressed(k);
        if(k==KeyPress::escapeKey){if(narrow&&detailOpen){detailOpen=false;resized();}else dismiss();return true;}
        if(k.getModifiers().isCommandDown()&&k.getKeyCode()=='S'){savePatch(k.getModifiers().isShiftDown());return true;}
        if(k.getModifiers().isCommandDown()&&k.getKeyCode()=='F'){if(getPeer())search.grabKeyboardFocus();return true;}
        if(k==KeyPress::returnKey&&current()){requestLoad(selected);return true;}return false;
    }
    void editMetadata(bool copy);
    void editBatch();
    void saveFromShortcut(bool as){savePatch(as);}
    bool isInterestedInFileDrag(const StringArray& f)override{return f.size()==1&&(f[0].endsWithIgnoreCase(".morphpreset")||f[0].endsWithIgnoreCase(".morphbank"));}
    void fileDragEnter(const StringArray& f,int,int)override{dragOver=isInterestedInFileDrag(f);repaint();}
    void fileDragExit(const StringArray&)override{dragOver=false;repaint();}
    void filesDropped(const StringArray& f,int,int)override{dragOver=false;repaint();if(!sheet.isVisible()&&!busy&&isInterestedInFileDrag(f))importFile(File(f[0]),preset::ConflictPolicy::ask);}
private:
    const Entry* entry(const String& id)const{if(id.isEmpty())return nullptr;for(auto& x:all)if(x.metadata.id==id)return &x;return nullptr;}
    const Entry* current()const{return entry(selected);}
    const Entry* row(int r)const{return r>=0&&r<(int)visibleRows.size()&&visibleRows[(size_t)r]<all.size()?&all[visibleRows[(size_t)r]]:nullptr;}
    int getNumRows()override{return (int)visibleRows.size();}
    String getNameForRow(int i)override{auto* e=row(i);return e?e->metadata.name:String{};}
    String getTooltipForRow(int i)override{auto* e=row(i);return e?(e->problem.isNotEmpty()?e->problem:e->metadata.name+" / "+e->metadata.author):String{};}
    void returnKeyPressed(int i)override{if(auto* e=row(i))requestLoad(e->metadata.id);}
    void listBoxItemDoubleClicked(int i,const MouseEvent&)override{returnKeyPressed(i);}
    void listBoxItemClicked(int i,const MouseEvent& mouse)override{if(auto* e=row(i);e&&mouse.mods.isPopupMenu()){selected=e->metadata.id;menu(list);}}
    var getDragSourceDescription(const SparseSet<int>& rows)override{
        // A browse gesture only reads manifests. Once the pointer actually drags,
        // stage independent portable copies; the live object never leaves the library.
        auto mouse=Desktop::getInstance().getMainMouseSource();const auto gesture=mouse.getLastMouseDownTime().toMilliseconds();
        if(!mouse.isDragging()||gesture==dragPress)return {};dragPress=gesture;
        StringArray requested;for(int idx=0;idx<rows.size();++idx)if(auto* e=row(rows[idx])){if(e->problem.isNotEmpty()){setNotice(e->problem,true);return {};}requested.add(e->metadata.id);}
        if(requested.isEmpty())return {};
        auto lib=library;setNotice("Preparing portable drag…");
        schedule(mailbox,[lib,requested]{std::pair<Result,StringArray> staged{Result::ok(),{}};
            for(auto& id:requested){File f;staged.first=lib->prepareDragExport(id,f);if(staged.first.failed())break;staged.second.add(f.getFullPathName());}return staged;
        },[this,gesture](std::pair<Result,StringArray> staged){
            if(!isVisible()||dragPress!=gesture)return;
            if(staged.first.failed()){setNotice(staged.first.getErrorMessage(),true);return;}
            auto pointer=Desktop::getInstance().getMainMouseSource();
            if(pointer.isDragging()&&pointer.getLastMouseDownTime().toMilliseconds()==gesture){
                const bool started=DragAndDropContainer::performExternalDragDropOfFiles(staged.second,false,&list);
                setNotice(started?"Drag to export":"Use Export preset from the actions menu.",!started);
            }else setNotice("Drag again or choose Export preset.");
        });
        return {};
    }
    void selectedRowsChanged(int last)override{
        if(complexSelection)return;
        auto* e=row(last);if(!e&&list.getNumSelectedRows())e=row(list.getSelectedRow());
        auto id=e?e->metadata.id:String{};if(id!=selected){stopAudition();selected=id;inspectSelected();}
        controls();repaint();
    }
    StringArray ids()const{StringArray result;for(int i=0;i<list.getNumSelectedRows();++i)if(auto* e=row(list.getSelectedRow(i)))result.add(e->metadata.id);return result;}
    void options(){
        StringArray b,t,g;for(auto& e:all){b.addIfNotAlreadyThere(e.metadata.bank);t.addIfNotAlreadyThere(e.metadata.category);for(auto& x:e.metadata.tags)g.addIfNotAlreadyThere(x);}
        auto fill=[](ComboBox& c,StringArray values,String& selected,String allText){
            values.removeEmptyStrings();values.sortNatural();c.clear(dontSendNotification);c.addItem(allText,1);
            for(int i=0;i<values.size();++i)c.addItem(values[i],i+2);
            int i=values.indexOf(selected);if(i<0)selected={};c.setSelectedId(i<0?1:i+2,dontSendNotification);
        };
        fill(banks,b,bankFilter,"All banks");fill(types,t,categoryFilter,"All types");fill(tagChoice,g,tagFilter,"All tags");
    }
    void filter(std::optional<StringArray> previous={}){
        auto was=previous?*previous:ids();auto keep=selected;auto terms=StringArray::fromTokens(search.getText().trim().toLowerCase()," ","\"");terms.removeEmptyStrings();
        visibleRows.clear();
        for(size_t i=0;i<all.size();++i){auto& e=all[i];auto& m=e.metadata;
            if((scope==1&&!e.factory)||(scope==2&&e.factory)||(scope==3&&!e.favorite)||(scope==4&&!e.lastUsed))continue;
            if((bankFilter.isNotEmpty()&&bankFilter!=m.bank)||(categoryFilter.isNotEmpty()&&categoryFilter!=m.category)||(tagFilter.isNotEmpty()&&!m.tags.contains(tagFilter,true)))continue;
            auto hay=(m.name+" "+m.author+" "+m.category+" "+m.bank+" "+m.tags.joinIntoString(" ")).toLowerCase();
            bool match=true;for(auto& term:terms)if(!hay.contains(term)){match=false;break;}if(match)visibleRows.push_back(i);
        }
        std::stable_sort(visibleRows.begin(),visibleRows.end(),[&](size_t a,size_t b){
            auto& x=all[a];auto& y=all[b];int c=0;
            if(order==3)c=x.lastUsed<y.lastUsed?-1:x.lastUsed>y.lastUsed?1:0;
            else c=(order==1?x.metadata.category:order==2?x.metadata.author:x.metadata.name).compareNatural(order==1?y.metadata.category:order==2?y.metadata.author:y.metadata.name);
            if(!c)c=x.metadata.name.compareNatural(y.metadata.name);if(!c)c=x.metadata.id.compare(y.metadata.id);
            return asc?c<0:c>0;
        });
        complexSelection=true;list.updateContent();list.deselectAllRows();
        int chosen=-1;for(int i=0;i<getNumRows();++i){auto id=row(i)->metadata.id;if(was.contains(id))list.selectRow(i,true,false);
            if(id==keep)chosen=i;}
        if(chosen<0&&getNumRows()>0)chosen=0;
        if(chosen>=0)list.selectRow(chosen,true,false);
        auto* e=row(chosen);auto newId=e?e->metadata.id:String{};complexSelection=false;
        if(newId!=selected){stopAudition();selected=newId;inspectSelected();}else if(newId.isNotEmpty()&&summaryId!=newId)inspectSelected();
        for(int i=0;i<5;++i)scopes[i].mark(i==scope);
        for(int i=0;i<3;++i){sort[i].ascending=asc;sort[i].mark(order==i);sort[i].repaint();}
        controls();list.repaint();repaint();
    }
    void syncInspectorVisibility(bool hasSelection){
        const bool present=detailVisible()&&hasSelection;
        for(Component* c:std::initializer_list<Component*>{&star,&audition[0],&audition[1],&audition[2],&stop,&load,&accessibleDetails})
            c->setVisible(present);
    }
    void positionDescription(){
        const int x=divider()+19,w=getWidth()-x-24;
        if(w<=0)return;
        AttributedString copy;copy.append(accessibleDetails.getText(),accessibleDetails.getFont());
        TextLayout layout;layout.createLayout(copy,(float)w);
        accessibleDetails.setBounds(x,400,w,jlimit(19,64,static_cast<int>(std::ceil(layout.getHeight()))+4));
    }
    void controls(){
        auto* e=current();
        const auto blank=visibleRows.empty();emptyMessage.setVisible(blank);
        String msg=all.empty()?"No presets yet":scope==3?"No favorites found":scope==4?"No recent presets":"No matching presets";
        emptyMessage.setText(msg,dontSendNotification);
        String description=e?(e->problem.isEmpty()?e->metadata.notes:e->problem):String{};
        syncInspectorVisibility(e!=nullptr);
        if(accessibleDetails.getText()!=description){
            accessibleDetails.setText(description,dontSendNotification);positionDescription();
        }
        if(e){auto a=String("Preset: ")+e->metadata.name+". Type: "+e->metadata.category+". Author: "+e->metadata.author+". Bank: "+e->metadata.bank+
             ". Tags: "+e->metadata.tags.joinIntoString(", ")+". Source A: "+summary.names[0]+". Source B: "+summary.names[1]+". "+description;
             if(accessibleDetails.getTitle()!=a){accessibleDetails.setName("Preset details");accessibleDetails.setTitle(a);accessibleDetails.setDescription(a);}}
        else if(accessibleDetails.getTitle().isNotEmpty()){
            accessibleDetails.setTitle({});accessibleDetails.setDescription({});
        }
        auto ready=e&&e->problem.isEmpty()&&!busy&&!cached.loading;
        load.setEnabled(ready);details.setEnabled(e!=nullptr||detailOpen);clear.setEnabled(search.getText().isNotEmpty()||categoryFilter.isNotEmpty()||bankFilter.isNotEmpty()||tagFilter.isNotEmpty());
        star.setEnabled(e&&e->problem.isEmpty()&&!busy);star.mark(e&&e->favorite);
        for(int i=0;i<3;++i){bool present=i==2?(summary.frames[0]>0||summary.frames[1]>0):summary.frames[(size_t)i]>0;
            audition[i].setEnabled(ready&&summaryId==selected&&present);audition[i].mark(cached.previewTarget==i);}
        stop.setEnabled(cached.previewTarget>=0);importButton.setEnabled(!busy);more.setEnabled(!busy);
    }
    void inspectSelected(){
        auto token=++selectionToken;summary={};summaryId={};auto e=current();if(!e)return;if(e->problem.isNotEmpty()){summaryId=e->metadata.id;return;}auto file=e->file;auto id=selected;
        schedule(mailbox,[file]{Probe p;p.result=preset::inspect(file,p.summary);return p;},[this,token,id](Probe p){
            if(token!=selectionToken||id!=selected)return;
            if(p.result.failed())setNotice(p.result.getErrorMessage(),true);else{summary=std::move(p.summary);summaryId=id;}controls();repaint();});
    }
    void scan(){
        if(scanning){rescan=true;return;}scanning=true;nextScan=Time::getMillisecondCounterHiRes()+6000;auto lib=library;auto user=folder;bool first=!initialized;
        schedule(mailbox,[lib,user,first]{Inventory i;i.result=lib->scan(i.entries);if(first){auto pref=user.getChildFile("browser-author.txt");if(pref.getSize()<=1024)i.author=pref.loadFileAsString().trim();}return i;},
            [this,first](Inventory i){scanning=false;initialized=true;if(first&&rememberedAuthor.isEmpty())rememberedAuthor=i.author;
                if(i.result.failed())setNotice(i.result.getErrorMessage(),true);
                else{bool same=all.size()==i.entries.size();if(same)for(size_t n=0;n<all.size();++n){auto& x=all[n];auto& y=i.entries[n];
                        if(x.metadata.id!=y.metadata.id||x.metadata.revision!=y.metadata.revision||x.favorite!=y.favorite||x.lastUsed!=y.lastUsed||x.file!=y.file||x.problem!=y.problem){same=false;break;}}
                    if(!same||first){auto old=current()?current()->metadata.revision:0;auto oldProblem=current()?current()->problem:String{};auto was=ids();all=std::move(i.entries);if(current()&&(old!=current()->metadata.revision||oldProblem!=current()->problem))summaryId={};options();filter(was);}}
                if(rescan){rescan=false;scan();}});
    }
    void setNotice(String s,bool err=false){problem=err;notice=std::move(s);repaint();}
    void wait(String s){busy=true;setNotice(std::move(s));controls();}
    void showForm(){body.setEnabled(false);body.setAccessible(false);}
    void hideSheet(){sheet.hide();body.setEnabled(true);body.setAccessible(true);if(isShowing()&&getPeer())list.grabKeyboardFocus();}
    void stopAudition(){++previewToken;host.stopPresetPreview();}
    void step(int direction);
    void preview(int target);
    void requestLoad(String id);
    void guard(Callback action);
    void loadNow(String id);
    void savePatch(bool as,Callback after={});
    void saveCaptured(Document doc,Callback after);
    void favorite(String id);
    void mutate(std::function<Result()> operation,String success,Callback after={});
    void init();
    void importFile(File f,preset::ConflictPolicy policy);
    void chooseImport();
    void chooseExport(bool bank);
    void menu(Component& anchor);
    void paintListBoxItem(int,Graphics&,int,int,bool)override;
    void resized()override;
    void paint(Graphics&)override;
    void paintOverChildren(Graphics& g)override{if(dragOver){g.setColour(lavender);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(5),6,2);}}
    bool detailVisible()const{return !narrow||detailOpen;}
    int divider()const{return narrow?(detailOpen?481:875):605;}
};
} // namespace morph::instrument::ui::patch
