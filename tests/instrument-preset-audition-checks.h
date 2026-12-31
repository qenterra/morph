// The preset browser must expose the same result audition that the instrument
// supports for any nonempty pair, including a single source in either slot.
void presetAuditionChecks(){
    PresetUiScratch isolation;
    pb::Library lib(isolation.dir.getChildFile("User"),isolation.dir.getChildFile("Factory"));
    for(int mask=0;mask<4;++mask){
        auto doc=presetUiFixture("Audition "+String(mask),"Lead","Test","Fixture",1);
        for(int i=0;i<2;++i)if(!(mask&(1<<i)))doc.slots[i]={};
        pb::Metadata saved;
        require(lib.save(doc,saved).wasOk(),"seed audition library");
    }
    mi::InstrumentProcessor processor;
    processor.prepareToPlay(48000,256);
    const auto active=processor.presetState();
    std::unique_ptr<AudioProcessorEditor> editor(processor.createEditor());
    editor->setVisible(true);
    auto& browser=as<ui::patch::Browser>(*editor,"preset-browser");
    auto& list=as<ListBox>(*editor,"preset-list");
    auto& a=as<Button>(*editor,"preset-preview-a");
    auto& b=as<Button>(*editor,"preset-preview-b");
    auto& c=as<Button>(*editor,"preset-preview-c");
    auto& search=as<TextEditor>(*editor,"preset-search");
    auto& details=as<Label>(*editor,"preset-detail-description");
    auto wait=[&](auto predicate,const char* why){for(int i=0;i<1000;++i){browser.tick(false);if(predicate())return;Thread::sleep(4);}throw std::runtime_error(why);};
    browser.open();
    wait([&]{return list.getListBoxModel()->getNumRows()==4;},"audition library did not open");
    for(int mask:{1,2,3,0}){
        search.setText("Audition "+String(mask),false);search.onTextChange();
        wait([&]{return list.getListBoxModel()->getNumRows()==1&&details.getTitle().contains("Preset: Audition "+String(mask));},"select audition fixture");
        auto drained=std::make_shared<WaitableEvent>();
        ui::patch::io().addJob([drained]{drained->signal();});
        require(drained->wait(4000),"audition summary queue stalled");
        browser.tick(false);
        if(mask)wait([&]{return a.isEnabled()==bool(mask&1)&&b.isEnabled()==bool(mask&2);},"source audition availability incorrect");
        require(a.isEnabled()==bool(mask&1)&&b.isEnabled()==bool(mask&2),"empty/missing source audition enabled");
        if(c.isEnabled()!=bool(mask))throw std::runtime_error(("result C availability incorrect for source mask "+String(mask)).toStdString());
        if(mask){
            click(*editor,"preset-preview-c");
            wait([&]{return processor.presetState().previewTarget==2;},"result C did not reach actual processor");
            AudioBuffer<float> audio(2,256);MidiBuffer midi;float peak=0;
            for(int i=0;i<24;++i){processor.processBlock(audio,midi);peak=std::max(peak,audio.getMagnitude(0,256));}
            require(peak>.001f,"result C was silent");
            processor.stopPresetPreview();
        }
        auto current=processor.presetState();
        require(current.active.id==active.active.id&&!current.dirty,"result audition mutated the active patch");
    }
}
