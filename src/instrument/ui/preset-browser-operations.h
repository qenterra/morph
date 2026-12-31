#pragma once
#include "preset-browser.h"

namespace morph::instrument::ui::patch {
inline void Browser::step(int direction){
    if(busy||cached.loading||visibleRows.empty())return;
    int pos=-1;for(int i=0;i<getNumRows();++i)if(row(i)->metadata.id==cached.active.id){pos=i;break;}
    if(pos<0)pos=direction>0?0:getNumRows()-1;else pos=(pos+direction+getNumRows())%getNumRows();
    for(int i=0;i<getNumRows();++i){auto* e=row(pos);if(e&&e->problem.isEmpty()){requestLoad(e->metadata.id);return;}pos=(pos+direction+getNumRows())%getNumRows();}
}
inline void Browser::preview(int target){
    auto* e=current();if(!e||e->problem.isNotEmpty()||target<0||target>2||busy||cached.loading)return;
    if(cached.previewTarget==target){stopAudition();setNotice({});return;}
    stopAudition();auto stamp=previewToken;auto id=e->metadata.id;auto lib=library;
    setNotice(String::fromUTF8("Preparing preview…"));
    schedule(mailbox,[lib,id]{Data x;x.result=lib->load(id,x.doc);return x;},
        [this,id,target,stamp](Data x){
            if(!isVisible()||stamp!=previewToken||id!=selected)return;
            if(x.result.failed()){setNotice(x.result.getErrorMessage(),true);return;}
            host.previewPreset(std::move(x.doc),target);setNotice({});
        });
}
inline void Browser::guard(Callback action){
    auto state=host.presetState();if(!state.dirty){action();return;}
    open();showForm();
    sheet.ask("Save changes?",(state.active.name.isEmpty()?"Init":state.active.name)+" has unsaved changes.",
        "Save","Discard",[this,act=std::move(action)](int answer){
            auto next=act;hideSheet();
            if(answer==1){next();return;}
            if(answer==0)savePatch(false,[this,next]{if(!host.presetState().dirty)next();else setNotice("The sound changed during saving. Your edits are still active.",true);});
        });
}
inline void Browser::requestLoad(String id){
    if(id.isEmpty()||busy||host.presetState().loading)return;
    auto* e=entry(id);if(!e||e->problem.isNotEmpty())return;guard([this,id]{loadNow(id);});
}
inline void Browser::loadNow(String id){
    stopAudition();wait(String::fromUTF8("Loading preset…"));auto lib=library;
    schedule(mailbox,[lib,id]{Data x;x.result=lib->load(id,x.doc);return x;},[this,id](Data x){
        busy=false;if(x.result.failed()){if(!isVisible())open();setNotice(x.result.getErrorMessage(),true);return;}
        waitingId=id;waitingTicket=host.loadPreset(std::move(x.doc));
        if(!waitingTicket){if(!isVisible())open();setNotice("The instrument could not start loading this preset.",true);}
        else setNotice(String::fromUTF8("Preparing sound…"));
    });
}
inline void Browser::savePatch(bool as,Callback after){
    if(busy||host.presetState().loading)return;
    Document d;auto r=host.capturePreset(d);if(r.failed()){open();setNotice(r.getErrorMessage(),true);return;}
    auto* existing=entry(d.metadata.id);as=as||!existing||existing->factory||existing->problem.isNotEmpty();
    if(!as){saveCaptured(std::move(d),std::move(after));return;}
    open();showForm();auto initial=d.metadata;
    if(initial.name=="Init"&&!existing)initial.name.clear();
    if(existing)initial.name+=" Copy";
    if(initial.author.isEmpty())initial.author=rememberedAuthor;
    sheet.openForm(Sheet::edit,"Save preset",initial,"Save",
        [this,doc=std::move(d),next=std::move(after)](Metadata m)mutable{
            auto capture=doc;capture.metadata=std::move(m);capture.metadata.id={};capture.metadata.revision=1;
            auto nextAction=next;hideSheet();saveCaptured(std::move(capture),std::move(nextAction));});
}
inline void Browser::saveCaptured(Document doc,Callback after){
    wait(String::fromUTF8("Saving preset…"));auto lib=library;auto user=folder;auto acknowledge=host.presetWriteReceipt();
    schedule(mailbox,[lib,doc=std::move(doc),user,acknowledge]()mutable{
        Data x;x.result=lib->save(doc,x.meta);if(x.result.wasOk()){
            x.acknowledged=acknowledge&&acknowledge(x.meta,&doc);
            if(x.meta.author.isNotEmpty()){
                // A failed convenience preference must not undo a committed sound.
                (void)user.getChildFile("browser-author.txt").replaceWithText(x.meta.author);
            }
        }return x;
    },[this,after=std::move(after)](Data x){
        busy=false;if(x.result.failed()){if(!isVisible())open();setNotice(x.result.getErrorMessage(),true);return;}
        const bool same=x.acknowledged&&host.presetState().active.id==x.meta.id;
        if(x.meta.author.isNotEmpty())rememberedAuthor=x.meta.author;
        selected=x.meta.id;summaryId={};scan();setNotice("Saved "+x.meta.name);
        if(same&&after)after();
    },true);
}
inline void Browser::mutate(std::function<Result()> operation,String success,Callback after){
    wait(String::fromUTF8("Updating library…"));
    schedule(mailbox,std::move(operation),[this,success,after=std::move(after)](Result r){
        busy=false;if(r.failed()){if(!isVisible())open();setNotice(r.getErrorMessage(),true);return;}
        if(success.isNotEmpty())setNotice(success);else setNotice({});
        scan();if(after)after();
    },true);
}
inline void Browser::favorite(String id){
    auto* e=entry(id);if(!e||e->problem.isNotEmpty()||busy)return;auto lib=library;bool on=!e->favorite;
    mutate([lib,id,on]{return lib->setFavorite(id,on);},on?"Added to favorites":"Removed from favorites");
}
inline void Browser::editMetadata(bool copy){
    auto* e=current();if(!e||e->problem.isNotEmpty()||(!copy&&e->factory)||busy)return;auto base=e->metadata;
    if(copy)base.name+=" Copy";showForm();
    sheet.openForm(copy?Sheet::duplicate:Sheet::edit,copy?"Duplicate preset":"Edit preset details",base,copy?"Duplicate":"Save",
        [this,copy](Metadata m){hideSheet();wait(copy?String::fromUTF8("Duplicating preset…"):String::fromUTF8("Saving details…"));auto lib=library;
            auto acknowledge=copy?EditorHost::PresetWriteReceipt{}:host.presetWriteReceipt();
            schedule(mailbox,[lib,m,copy,acknowledge]{Data x;
                x.result=copy?lib->duplicate(m.id,m.name,x.meta):lib->editMetadata(m,x.meta);
                if(x.result.wasOk()&&acknowledge)acknowledge(x.meta,nullptr);
                return x;},[this,copy](Data x){
                    busy=false;if(x.result.failed()){setNotice(x.result.getErrorMessage(),true);scan();return;}
                    selected=x.meta.id;summaryId={};scan();setNotice(copy?"Preset duplicated":"Details saved");
                },true);
        });
}
inline void Browser::editBatch(){
    auto selectedIds=ids();if(selectedIds.isEmpty()||busy)return;
    for(auto& id:selectedIds)if(auto* e=entry(id);!e||e->factory||e->problem.isNotEmpty())return;
    showForm();sheet.openForm(Sheet::batch,"Edit "+String(selectedIds.size())+" presets",{},"Apply",
        [this,selectedIds](Metadata m){hideSheet();auto lib=library;
            auto aid=host.presetState().active.id;
            auto acknowledge=selectedIds.contains(aid)?host.presetWriteReceipt():EditorHost::PresetWriteReceipt{};
            wait(String::fromUTF8("Updating preset details…"));
            schedule(mailbox,[lib,m,selectedIds,acknowledge,aid]{
                std::vector<Metadata> committed;
                auto result=lib->batchEdit(selectedIds,m.category.isEmpty()?nullptr:&m.category,m.tags.isEmpty()?nullptr:&m.tags,acknowledge?&committed:nullptr);
                if(result.wasOk()&&acknowledge)
                    for(auto& entry:committed)if(entry.id==aid){acknowledge(entry,nullptr);break;}
                return result;},[this](Result result){
                busy=false;if(result.failed())setNotice(result.getErrorMessage(),true);else setNotice("Preset details updated");scan();
            },true);});
}
inline void Browser::init(){
    if(busy||host.presetState().loading)return;
    guard([this]{stopAudition();Document d;d.metadata.name="Init";d.metadata.id=Library::newId();
        waitingId={};waitingTicket=host.loadPreset(std::move(d));if(!waitingTicket){open();setNotice("The instrument could not initialize the sound.",true);}
        else setNotice(String::fromUTF8("Initializing…"));});
}
inline void Browser::importFile(File file,preset::ConflictPolicy policy){
    if(busy)return;wait(String::fromUTF8("Importing…"));bool isBank=file.hasFileExtension("morphbank");auto lib=library;
    schedule(mailbox,[lib,file,isBank,policy]{Data x;x.result=isBank?lib->importBank(file,policy,x.report):lib->importPreset(file,policy,x.report);return x;},
        [this,file,policy](Data x){busy=false;
            if(policy==preset::ConflictPolicy::ask&&!x.report.conflicts.isEmpty()){
                showForm();sheet.ask("Preset already exists","The imported sound has the same ID as a different library revision. Keep both as separate sounds, or replace the library revision.",
                    "Keep both","Replace",[this,file](int choice){hideSheet();if(choice!=2)importFile(file,choice==0?preset::ConflictPolicy::copy:preset::ConflictPolicy::replace);});return;}
            if(x.result.failed()){setNotice(x.result.getErrorMessage(),true);return;}
            int changed=x.report.added+x.report.replaced+x.report.copied;
            auto msg=changed?String(changed)+(changed==1?" preset imported":" presets imported"):"Already in your library";
            if(x.report.unchanged&&changed)msg+=", "+String(x.report.unchanged)+" unchanged";
            if(!x.report.ids.isEmpty()){selected=x.report.ids[0];summaryId={};}
            setNotice(msg);scan();
        },true);
}
inline void Browser::chooseImport(){
    if(fileChooser||busy)return;
    fileChooser=std::make_unique<FileChooser>("Import presets",File{},"*.morphpreset;*.morphbank");
    fileChooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
        [safe=Component::SafePointer<Browser>(this)](const FileChooser& chooser){if(!safe)return;auto f=chooser.getResult();safe->fileChooser.reset();
            if(f!=File{}){if(!safe->isVisible())safe->open();safe->importFile(f,preset::ConflictPolicy::ask);}});
}
inline void Browser::chooseExport(bool bank){
    if(fileChooser||busy)return;StringArray exportIds;String title;
    if(bank){
        exportIds=ids();if(exportIds.size()<=1){exportIds.clear();for(int i=0;i<getNumRows();++i)exportIds.add(row(i)->metadata.id);}
        title=bankFilter.isNotEmpty()?bankFilter:"morph-bank";
    }else if(auto* e=current()){exportIds.add(e->metadata.id);title=e->metadata.name;}
    if(exportIds.isEmpty())return;for(auto& id:exportIds){auto* e=entry(id);if(!e||e->problem.isNotEmpty()){setNotice("Remove unavailable presets from the selection before exporting.",true);return;}}
    String extension=bank?".morphbank":".morphpreset";
    auto dest=File::getSpecialLocation(File::userDocumentsDirectory).getChildFile(Library::safeSlug(title)+extension);
    fileChooser=std::make_unique<FileChooser>(bank?"Export "+String(exportIds.size())+" presets as a bank":"Export preset with source audio",dest,"*"+extension);
    fileChooser->launchAsync(FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting,
        [safe=Component::SafePointer<Browser>(this),exportIds,extension,bank](const FileChooser& chooser){
            if(!safe)return;auto raw=chooser.getResult();safe->fileChooser.reset();if(raw==File{})return;
            auto dest=raw.withFileExtension(extension);auto lib=safe->library;
            auto write=[safe,lib,exportIds,bank,dest]{if(safe)safe->mutate([lib,exportIds,bank,dest]{return bank?lib->exportBank(exportIds,dest):lib->exportPreset(exportIds[0],dest);},"Exported "+dest.getFileName());};
            if(raw!=dest&&dest.existsAsFile()){safe->showForm();safe->sheet.ask("Replace exported file?",dest.getFileName()+" already exists.","Replace",{},[safe,write](int n){if(safe){safe->hideSheet();if(n==0)write();}});}
            else write();
        });
}
inline void Browser::menu(Component& anchor){
    bool hdr=&anchor==&header.menu;if(hdr&&!isVisible())cached=host.presetState();
    auto* a=entry(cached.active.id);auto* e=hdr?a:current();String id=e?e->metadata.id:String{};
    auto chosen=ids();bool userSelected=!chosen.isEmpty();for(auto& i:chosen)if(auto*x=entry(i);!x||x->factory||x->problem.isNotEmpty())userSelected=false;
    PopupMenu m;m.setLookAndFeel(&theme);
    if(hdr)m.addItem(1,String::fromUTF8("Browse presets…"));
    m.addItem(2,"Save",!busy&&!cached.loading);m.addItem(3,String::fromUTF8("Save as…"),!busy&&!cached.loading);
    m.addItem(4,"Revert to saved",a&&a->problem.isEmpty()&&cached.dirty&&!busy);m.addItem(5,"Init sound",!busy);
    if(e){m.addSeparator();m.addItem(6,String::fromUTF8("Edit details / Rename…"),!e->factory&&e->problem.isEmpty());m.addItem(7,String::fromUTF8("Duplicate…"),e->problem.isEmpty());if(!e->factory&&e->problem.isNotEmpty())m.addItem(15,String::fromUTF8("Restore previous revision…"));if(!hdr&&chosen.size()>1)m.addItem(8,String::fromUTF8("Edit selected types and tags…"),userSelected);
        m.addItem(9,String::fromUTF8("Move to trash…"),!e->factory);}
    m.addSeparator();m.addItem(10,String::fromUTF8("Import preset or bank…"));
    m.addItem(11,String::fromUTF8("Export preset…"),e&&e->problem.isEmpty());
    if(!hdr)m.addItem(12,chosen.size()>1?String::fromUTF8("Export selected as bank…"):String::fromUTF8("Export filtered list as bank…"),getNumRows()>0);
    m.addSeparator();if(!hdr)m.addItem(14,"Refresh library index",!busy);m.addItem(13,"Embed source audio in DAW project",true,cached.embedAudio);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(&anchor).withParentComponent(this->isShowing()?this:getParentComponent()),
        [safe=Component::SafePointer<Browser>(this),hdr,id](int k){
            if(!safe||!k)return;auto& b=*safe;
            if(k==1){b.open();return;}if(k==2||k==3){b.savePatch(k==3);return;}
            if(k==4){b.requestLoad(b.cached.active.id);return;}if(k==5){b.init();return;}
            if(k==13){b.host.setEmbedProjectAudio(!b.host.presetState().embedAudio);return;}
            if(k==14){auto lib=b.library;b.mutate([lib]{std::vector<Entry> rows;return lib->rebuildIndex(rows);},"Library index refreshed");return;}
            if(!b.isVisible())b.open();if(hdr&&id.isNotEmpty()){b.selected=id;b.inspectSelected();b.controls();b.repaint();}
            if(k==15){b.showForm();b.sheet.ask("Restore previous revision?","The last working revision will replace the damaged library entry. Your current sound will not change.","Restore",{},
                [safe,id](int n){if(!safe)return;safe->hideSheet();if(n!=0)return;auto lib=safe->library;safe->mutate([lib,id]{Metadata saved;return lib->restorePrevious(id,saved);},"Previous revision restored");});return;}
            if(k==6||k==7)b.editMetadata(k==7);
            else if(k==8)b.editBatch();
            else if(k==9){auto* target=b.entry(id);if(!target||target->factory)return;b.showForm();b.sheet.ask("Move preset to trash?",target->metadata.name+" will leave your library. The current sound stays in the instrument.","Move to trash",{},
                [safe,id](int n){if(!safe)return;safe->hideSheet();if(n!=0)return;auto lib=safe->library;safe->mutate([lib,id]{return lib->remove(id);},"Moved to trash");});}
            else if(k==10)b.chooseImport();else if(k==11||k==12)b.chooseExport(k==12);
        });
}
} // namespace morph::instrument::ui::patch
