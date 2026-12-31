// Exercise host saves made before source preparation finishes, not just settled playback.
void pendingSourceState(const juce::File& dir) {
 preset::Document base;base.metadata.id=juce::Uuid{}.toString();base.metadata.name="Embedded pair";
 base.slots[0]={"Embedded A",std::make_shared<const morph::Audio>(tone(181,12000))};
 base.slots[1]={"Embedded B",std::make_shared<const morph::Audio>(tone(311,13000))};
 auto assertSlot=[](const preset::Slot& a,const preset::Slot& b,const char* why) {
    require(a.name==b.name && bool(a.audio)==bool(b.audio) && (!a.audio||a.audio->ch==b.audio->ch),why);
 };
 for(bool embed:{true,false}) {
    InstrumentProcessor p;commit(p,base);p.setEmbedProjectAudio(embed);
    const auto f=dir.getChildFile(embed?"pending-embed.wav":"pending-compact.wav");
    morph::writeWav(f.getFullPathName().toStdString(),tone(683,48000));
    const preset::Slot replacement{f.getFileName(),morph::decode(f.getFullPathName().toStdString()).audio};
    p.openSource(0,f);juce::MemoryBlock data;p.getStateInformation(data);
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
 InstrumentProcessor p;commit(p,base);auto f=dir.getChildFile("expected-missing.wav");p.openSource(0,f);
 juce::MemoryBlock data;p.getStateInformation(data);InstrumentProcessor missing;missing.setStateInformation(data.getData(),int(data.getSize()));
 require(!missing.readUI().sources[0].valid&&missing.readUI().warnings[0].isNotEmpty()&&missing.readUI().sources[1].valid,"missing replacement must not restore stale A or discard embedded B");
 missing.getStateInformation(data);
 morph::writeWav(f.getFullPathName().toStdString(),tone(881,6000));InstrumentProcessor repaired;
 repaired.setStateInformation(data.getData(),int(data.getSize()));preset::Document got;
 require(repaired.capturePreset(got).wasOk(),"missing reference was not retained across another save");
 assertSlot(got.slots[0],{f.getFileName(),morph::decode(f.getFullPathName().toStdString()).audio},"reappearing replacement was not relinked");
 assertSlot(got.slots[1],base.slots[1],"relink lost embedded companion");
}
