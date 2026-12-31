// Some hosts only serialize plugin-owned (non-automatable) state after being
// explicitly told it changed. Observe the actual processor callback, including
// a synchronous state capture that must not run under the transaction mutex.
void nonParameterStateNotifications(const juce::File& dir){
    InstrumentProcessor p;
    const auto source=dir.getChildFile("host-dirty-source.wav");
    morph::writeWav(source.getFullPathName().toStdString(),tone(413,6000));
    struct Listener final:juce::AudioProcessorListener {
        InstrumentProcessor& proc;
        int dirty=0;bool onMessageThread=true;
        juce::MemoryBlock captured;
        explicit Listener(InstrumentProcessor& processor):proc(processor){}
        void audioProcessorParameterChanged(juce::AudioProcessor*,int,float) override {}
        void audioProcessorChanged(juce::AudioProcessor*,const ChangeDetails& d) override {
            if(!d.nonParameterStateChanged)return;
            onMessageThread&=juce::MessageManager::getInstance()->isThisTheMessageThread();
            ++dirty;proc.getStateInformation(captured);
        }
    } listener(p);
    p.addListener(&listener);
    struct Detach { InstrumentProcessor& p;Listener& l;~Detach(){p.removeListener(&l);} } detach{p,listener};
    SourceEdit edit;edit.attackDb=-4;
    juce::MemoryBlock saved;
    struct Steps final : juce::Timer {
        std::function<bool(int)> step;
        std::exception_ptr failure;
        int stage=0;bool finished=false;
        void timerCallback() override {
            try {if(step(stage++))return;}
            catch(...){failure=std::current_exception();}
            stopTimer();finished=true;
#if !JUCE_MAC
            juce::MessageManager::getInstance()->stopDispatchLoop();
#endif
        }
    } steps;
    auto verify=[&](int count,const char* why){require(listener.dirty==count,why);require(listener.onMessageThread,"nonparameter notification escaped message thread");};
    auto verifyCaptured=[&](const std::function<void(const preset::Document&)>& check){
        require(listener.captured.getSize()>0,"host reentrant capture got no state");
        InstrumentProcessor recalled;recalled.setStateInformation(listener.captured.getData(),int(listener.captured.getSize()));
        preset::Document got;require(recalled.capturePreset(got).wasOk(),"host reentrant capture not restorable");check(got);
    };
    steps.step=[&](int stage){
        switch(stage){
        case 0:p.openSource(0,source);break;
        case 1:
            verify(1,"Loading a source did not dirty the host");
            verifyCaptured([&](const auto& doc){require(doc.slots[0].name==source.getFileName()&&doc.slots[0].audio,"host captured the wrong source");});
            p.editSource(0,edit);break;
        case 2:
            verify(2,"Source processing edit did not dirty the host");
            verifyCaptured([&](const auto& doc){require(doc.edits[0]==edit,"host captured stale source edits");});
            p.exportSettings(65,.77f,.31f);break;
        case 3:
            verify(3,"Export note/velocity/gate edit did not dirty the host");
            verifyCaptured([&](const auto& doc){require(doc.phrase.note==65&&doc.phrase.velocity==.77f&&doc.phrase.gate==.31f,"host captured stale note settings");});
            saved=listener.captured;
            // Pure audition, duplicate/invalid edits and automation-only edits
            // never originate a nonparameter state change.
            p.editSource(0,edit);p.exportSettings(65,.77f,.31f);p.editSource(-1,edit);
            p.openSource(-1,source);p.openSource(1,{});p.removeSource(1);p.audition(Audition::originalA);p.keyboard(60,true,.8f);p.keyboard(60,false,.8f);
            {auto before=p.readUI().settings,after=before;after.morph=.75f;p.editSettings(before,after);}
            break;
        case 4:
            verify(3,"A transient action or automated parameter dirtied nonparameter state");
            p.removeSource(0);break;
        case 5:
            verify(4,"Clearing a source did not dirty the host");
            verifyCaptured([&](const auto& doc){require(!doc.slots[0].audio,"host captured stale cleared source");});
            p.setStateInformation(saved.getData(),int(saved.getSize()));break;
        case 6:{
            verify(4,"Binary project recall generated a false host dirty notification");
            juce::XmlElement x("MORPH_INSTRUMENT");x.setAttribute("schema",1);x.setAttribute("fileB",source.getFullPathName());x.setAttribute("previewNote",61);
            juce::MemoryBlock legacy;juce::AudioProcessor::copyXmlToBinary(x,legacy);
            p.setStateInformation(legacy.getData(),int(legacy.getSize()));
            wait([&]{return !p.readUI().busy;},"legacy state recall did not settle");break;}
        case 7:
            verify(4,"Legacy XML recall generated a false host dirty notification");
            p.editSource(1,edit);p.exportSettings(66,.74f,.25f);break;
        case 8:
            verify(5,"Concurrent message-loop edits should coalesce without losing the host notification");
            verifyCaptured([&](const auto& doc){require(doc.edits[1]==edit&&doc.phrase.note==66,"host captured incomplete coalesced edits");});
            p.setEmbedProjectAudio(false);break;
        case 9:
            verify(6,"Changing DAW embedding preference did not dirty the host");
            p.setEmbedProjectAudio(false);p.setEmbedProjectAudio(false);break;
        case 10:
            verify(6,"An unchanged DAW embedding preference dirtied the host");
            return false;
        default:return false;
        }
        return true;
    };
    steps.startTimer(60);
#if JUCE_MAC
    // Command-line native tests don't own NSApplication. Pump the underlying
    // run loop instead, so no UI or DAW needs to launch.
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(!steps.finished&&std::chrono::steady_clock::now()<deadline)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,.1,false);
#else
    juce::MessageManager::getInstance()->runDispatchLoop();
#endif
    require(steps.stage==11||steps.failure,"Host dirty notification test dispatch terminated unexpectedly");
    if(steps.failure)std::rethrow_exception(steps.failure);
}
