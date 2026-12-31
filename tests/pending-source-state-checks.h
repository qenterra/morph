// Exercise host saves made before source preparation finishes, not just settled playback.
void pendingSourceState(const juce::File& dir) {
 preset::Document base;base.metadata.id=juce::Uuid{}.toString();base.metadata.name="Embedded pair";
 base.slots[0]={"Embedded A",std::make_shared<const morph::Audio>(tone(181,12000))};
 base.slots[1]={"Embedded B",std::make_shared<const morph::Audio>(tone(311,13000))};
 auto assertSlot=[](const preset::Slot& a,const preset::Slot& b,const char* why) {
    require(a.name==b.name && bool(a.audio)==bool(b.audio) && (!a.audio||a.audio->ch==b.audio->ch),why);
 };
 // The filesystem accepts C1 code points which the portable preset format
 // intentionally forbids. Keep the actual local reference; sanitize only its label.
 const auto controls=juce::String::charToString(0x80)+juce::String::charToString(0x85)+juce::String::charToString(0x9f);
 const auto prefix=juce::String::charToString(0x3a9)+"-take";
 for(bool embed:{true,false}) {
    InstrumentProcessor p;commit(p,base);p.setEmbedProjectAudio(embed);
    const auto f=dir.getChildFile(prefix+controls+(embed?"-embed.wav":"-compact.wav"));
    morph::writeWav(f.getFullPathName().toStdString(),tone(683,48000));
    const preset::Slot replacement{prefix+"___"+(embed?"-embed.wav":"-compact.wav"),morph::decode(f.getFullPathName().toStdString()).audio};
    p.openSource(0,f);juce::MemoryBlock data;p.getStateInformation(data);
    require(data.getSize()>0,"host save lost a pending source with controls in its filename");
    wait([&]{return p.readUI().ready&&!p.readUI().busy;},"source with a control character did not load");
    preset::Document captured;juce::MemoryBlock portable;
    require(p.capturePreset(captured).wasOk()&&preset::encode(captured,portable).wasOk(),"portable preset rejected a valid source filename");
    assertSlot(captured.slots[0],replacement,"source label should preserve ordinary Unicode and PCM");
    juce::MemoryBlock settled;p.getStateInformation(settled);require(settled.getSize()>0,"settled project save returned no state");
    require(f.deleteFile(),"remove input after saving pending replacement");
    InstrumentProcessor reopened;reopened.setStateInformation(data.getData(),int(data.getSize()));
    preset::Document got;require(reopened.capturePreset(got).wasOk(),"pending replacement recall");
    assertSlot(got.slots[0],replacement,"project recalled stale audio after an immediate replacement");
    assertSlot(got.slots[1],base.slots[1],"replacing A lost the untouched embedded B");
    require(reopened.presetState().dirty && reopened.presetState().embedAudio==embed,"pending replacement lost dirty or embedding mode");
    reopened.removeSource(1);reopened.getStateInformation(data);
    InstrumentProcessor cleared;cleared.setStateInformation(data.getData(),int(data.getSize()));
    require(cleared.capturePreset(got).wasOk()&&!got.slots[1].audio,"project resurrected an immediately removed source");
    assertSlot(got.slots[0],replacement,"clearing B changed A");
 }
 InstrumentProcessor p;commit(p,base);auto f=dir.getChildFile(prefix+controls+"-missing.wav");p.openSource(0,f);
 juce::MemoryBlock data;p.getStateInformation(data);InstrumentProcessor missing;missing.setStateInformation(data.getData(),int(data.getSize()));
 require(!missing.readUI().sources[0].valid&&missing.readUI().warnings[0].isNotEmpty()&&missing.readUI().sources[1].valid,"missing replacement must not restore stale A or discard embedded B");
 missing.getStateInformation(data);
 morph::writeWav(f.getFullPathName().toStdString(),tone(881,6000));InstrumentProcessor repaired;
 repaired.setStateInformation(data.getData(),int(data.getSize()));preset::Document got;
 require(repaired.capturePreset(got).wasOk(),"missing reference was not retained across another save");
 assertSlot(got.slots[0],{prefix+"___-missing.wav",morph::decode(f.getFullPathName().toStdString()).audio},"reappearing replacement was not relinked");
 assertSlot(got.slots[1],base.slots[1],"relink lost embedded companion");
}
