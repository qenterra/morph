// The same embedded editor that the host displays: exercise form controls and
// their hit geometry. Only export images when explicitly given a destination.
void checkDialogPresentation(const File& output = {})
{
    const bool screenshots = output != File{};
    if (screenshots) require(output.createDirectory().wasOk(), "Dialog evidence directory");
    PresetUiScratch isolation;
    Shell shell; Host h;
    h.s.names={"Glass Pluck C4.wav", "Room Tone.wav"};
    h.s.detectedRoot={60,-1}; h.s.confidence={.94f,0}; h.s.ready=true;
    for (size_t i=0; i<h.s.sourceProfiles[0].pitchMidi.size(); ++i)
        h.s.sourceProfiles[0].pitchMidi[i]=60.0f+1.5f*std::sin(float(i)*.07f);
    h.s.sources[0].valid=h.s.sources[1].valid=h.s.result.valid=true;
    std::unique_ptr<AudioProcessorEditor> editor(mi::makeInstrumentEditor(shell,h));
    editor->setVisible(true);
    auto& about=as<ui::InstrumentAbout>(*editor,"instrument-about");
    about.setDisplayOptions(true,false);
    auto& env=as<ui::Envelope>(*editor,"amplitude-envelope");
    for(double scale : {.75,1.,1.75}){
        editor->setSize(roundToInt(900*scale),roundToInt(908*scale));
        auto capture=[&](String id){if(screenshots)shot(*editor,output.getChildFile(id+"-"+String(roundToInt(scale*100))+".png"));};
        auto bounds=[&](String id){
            auto& c=as<Component>(*editor,id);
            return editor->getLocalArea(&c,c.getLocalBounds());
        };
        auto reachable=[&](String id){
            auto& c=as<Component>(*editor,id);
            auto* hit=editor->getComponentAt(bounds(id).getCentre());
            return hit==&c||c.isParentOf(hit);
        };
        click(*editor,"source-root-0");capture("root");
        auto& root=as<ComboBox>(*editor,"root-mode");root.setSelectedId(2,sendNotificationSync);
        require(as<ComboBox>(*editor,"root-note").isEnabled(),"Manual root field disabled");
        require(reachable("root-note")&&reachable("source-edit-reset")&&reachable("dialog-close"),"Source controls obscured");
        require(!bounds("source-remove").intersects(bounds("audition-original")),"Clear overlaps audition");
        auto& file=as<Label>(*editor,"source-file-name");
        require(file.getText()==h.s.names[0]&&file.getTooltip()==file.getText(),"Source filename lost at scaled size");
        capture("source");click(*editor,"edit-lane-dynamics");capture("dynamics");
        click(*editor,"edit-lane-attack");capture("attack");
        root.setSelectedId(1,sendNotificationSync);click(*editor,"dialog-close");
        auto warning=String("No single root could be confirmed for this recording. Choose a root note manually.");
        h.s.warnings[1]=warning;click(*editor,"source-root-1");
        auto& status=as<Label>(*editor,"source-warning");
        require(status.isVisible()&&status.getText()==warning&&status.getTooltip()==warning,"Import warning not preserved");
        capture("warning");click(*editor,"source-remove");
        require(!as<Component>(*editor,"source-contour").isEnabled(),"Empty source should not imply editable data");
        require(!as<Button>(*editor,"audition-original").isEnabled(),"Empty source should not audition");
        capture("empty-source");click(*editor,"dialog-close");h.s.names[1]="Room Tone.wav";h.s.sources[1].valid=true;
        h.s.exportMessage="Export queue full. Retry example.wav.";
        click(*editor,"export");auto& exportStatus=as<Label>(*editor,"export-status");
        require(exportStatus.isVisible()&&exportStatus.getParentComponent()->isVisible()&&exportStatus.getText()==h.s.exportMessage&&exportStatus.getTooltip()==h.s.exportMessage,"Export rejection hidden inside dialog");
        require(reachable("export-confirm")&&reachable("export-listen"),"Export actions obscured");
        capture("export");click(*editor,"dialog-close");
        click(*editor,"about-trigger");capture("about");about.keyPressed(KeyPress(KeyPress::escapeKey));
        click(*editor,"envelope-mode");require(env.isVisible(),"Result envelope not visible");
        capture("envelope");click(*editor,"wave-mode");
    }
}
