// Exercise the actual editor, filesystem and processor together. A mock host
// cannot detect a dirty baseline that refers to a different decoded PCM buffer.
void presetWriteChecks(){
    PresetUiScratch isolation;
    pb::Library lib(isolation.dir.getChildFile("User"),isolation.dir.getChildFile("Factory"));
    auto doc=presetUiFixture("A test patch","Lead","Test","Fixture",1);
    pb::Metadata initial,other;
    require(lib.save(doc,initial).wasOk()&&lib.save(presetUiFixture("B test patch","Keys","Test","Fixture",2),other).wasOk(),"seed preset library");
    doc.metadata=initial;
    mi::InstrumentProcessor processor;
    const auto ticket=processor.loadPreset(doc);
    auto wait=[](auto pred,const char* why){for(int i=0;i<1000;++i){if(pred())return;Thread::sleep(4);}throw std::runtime_error(why);};
    wait([&]{return processor.presetState().completed==ticket;},"preset fixture did not load");
    require(!processor.presetState().dirty,"preset fixture dirty before editing");
    std::unique_ptr<AudioProcessorEditor> editor(processor.createEditor());
    auto browser=[&]()->ui::patch::Browser&{return as<ui::patch::Browser>(*editor,"preset-browser");};
    auto rows=[&]()->ListBox&{return as<ListBox>(*editor,"preset-list");};
    auto open=[&]{editor->setVisible(true);browser().open();wait([&]{browser().tick(false);return rows().getListBoxModel()->getNumRows()==2;},"library did not open");};
    auto settle=[&]{wait([&]{browser().tick(false);return as<Button>(*editor,"preset-import").isEnabled();},"preset operation did not settle");};
    open();rows().selectRow(0);
    browser().editMetadata(false);as<TextEditor>(*editor,"preset-author").setText("New author",false);
    click(*editor,"preset-confirm");settle();
    const auto renamed=processor.presetState();
    const bool cleanAfterDetails=renamed.active.author=="New author"&&!renamed.dirty&&renamed.active.revision==initial.revision+1;
    rows().selectRow(0);rows().selectRow(1,false,false);
    browser().editBatch();as<TextEditor>(*editor,"preset-category").setText("Clean batch",false);
    click(*editor,"preset-confirm");settle();
    const auto cleanBatch=processor.presetState();
    require(cleanBatch.active.category=="Clean batch"&&!cleanBatch.dirty,"batch metadata edit marked clean PCM dirty");
    auto s=processor.readUI().settings;s.morph=.75f;processor.changeSettings(s);
    rows().selectRow(0);rows().selectRow(1,false,false);
    browser().editBatch();as<TextEditor>(*editor,"preset-category").setText("Test batch",false);
    click(*editor,"preset-confirm");settle();
    const auto batched=processor.presetState();
    require(batched.active.category=="Test batch"&&batched.dirty,"batch edit lost unsaved sound edits or active metadata");
    // Make the exact ordering deterministic: destroy the editor after the save
    // was requested, but before its disk transaction is allowed to begin.
    auto gate=std::make_shared<WaitableEvent>(),drain=std::make_shared<WaitableEvent>();
    ui::patch::io().addJob([gate]{gate->wait(6000);});
    browser().saveFromShortcut(false);editor.reset();gate->signal();
    ui::patch::io().addJob([drain]{drain->signal();});require(drain->wait(6000),"preset save queue stalled");
    pb::Document onDisk;
    require(lib.load(initial.id,onDisk).wasOk()&&onDisk.metadata.revision==batched.active.revision+1,"confirmed disk save lost on editor close");
    const auto closed=processor.presetState();
    const bool soundAck=closed.active.revision==onDisk.metadata.revision&&!closed.dirty;
    if(!soundAck||!cleanAfterDetails)throw std::runtime_error("real processor: metadata edit clean="+std::to_string(cleanAfterDetails)+", closed-editor save acknowledged="+std::to_string(soundAck));
    editor.reset(processor.createEditor());open();
    auto next=processor.readUI().settings;next.morph=.43f;processor.changeSettings(next);
    browser().saveFromShortcut(false);settle();
    require(!processor.presetState().dirty&&lib.load(initial.id,onDisk).wasOk()&&onDisk.metadata.revision==closed.active.revision+1,"ordinary Save conflicted after reopening the editor");
    // A late worker receipt must not attach to a reloaded instance of the same
    // preset (the ID alone cannot distinguish the two).
    auto stale=processor.presetWriteReceipt();auto changed=onDisk.metadata;++changed.revision;
    const auto again=processor.loadPreset(onDisk);
    wait([&]{return processor.presetState().completed==again;},"reload active preset");
    require(!stale(changed,nullptr)&&processor.presetState().active.revision==onDisk.metadata.revision,"stale metadata write crossed a same-ID reload");
    // A different instance changes the actual sound. Editing tags in a batch
    // may update that newer disk revision but must not acknowledge it as ours.
    onDisk.values[0]=.91f;pb::Metadata external;
    require(lib.save(onDisk,external).wasOk(),"advance external sound revision");
    rows().selectRow(0);rows().selectRow(1,false,false);browser().editBatch();
    as<TextEditor>(*editor,"preset-category").setText("External batch",false);click(*editor,"preset-confirm");settle();
    require(processor.presetState().active.revision+1==external.revision,"batch adopted another instance's changed sound as saved");
    browser().saveFromShortcut(false);settle();require(lib.load(initial.id,onDisk).wasOk()&&std::abs(onDisk.values[0]-.91f)<1e-5f,"stale editor overwrote another instance's sound");
    mi::EditorHost::PresetWriteReceipt expired;
    {auto ephemeral=std::make_unique<mi::InstrumentProcessor>();expired=ephemeral->presetWriteReceipt();}
    require(!expired(onDisk.metadata,&onDisk),"late preset receipt survived processor teardown");
}
