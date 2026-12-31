#pragma once
#include "source-curve.h"
#include "dialog-controls.h"
namespace morph::instrument::ui{
class SourceControls final:public Component{
    EditorHost& host;int slot=0;UiState state;
    dialog::FormLook look; dialog::Button original,rebuilt,clear;std::array<dialog::Button,3> solos;
    Label fileName, warning;
    static constexpr Audition parts[2][3]={{Audition::attackA,Audition::bodyA,Audition::noiseA},{Audition::attackB,Audition::bodyB,Audition::noiseB}};
    void preview(Audition modeToHear){host.audition(host.readUI().activeAudition==modeToHear?Audition::stop:modeToHear);}
    ComboBox mode,pitch,octave;
    bool syncing=false; Lane lane=Lane::pitch;dialog::Button reset;std::array<dialog::Button,3> lanes;
    CurvePlot graph;Slider pointTime,offset,attackDb,fade;SourceEdit draft;
    void write(){if(syncing||draft==state.sourceEdits[(size_t)slot])return;host.editSource(slot,draft);sync(host.readUI());}
    SourceCurve& selectedCurve(){return lane==Lane::pitch?draft.pitch:draft.dynamics;}
    void pointFields(){
        auto was=syncing;syncing=true;auto i=graph.index();pointTime.setEnabled(i>0&&i+1<graph.lane.time.size());setValue(pointTime,100*graph.lane.time[i]);setValue(offset,graph.lane.value[i]);syncing=was;
    }
    void switchLane(Lane next){
        syncing=true;lane=next;bool edits=lane!=Lane::attack;for(int i=0;i<3;++i)lanes[(size_t)i].active(i==(int)lane);
        pointTime.setVisible(edits);offset.setVisible(edits);attackDb.setVisible(!edits);fade.setVisible(!edits);
        offset.setRange(lane==Lane::pitch?-12:-18,lane==Lane::pitch?12:18,.1);offset.setTextValueSuffix(lane==Lane::pitch?" st":" dB");
        graph.setWantsKeyboardFocus(edits);sync(host.readUI());
    }
    void assign(int field){if(syncing)return;const auto before=host.readUI().settings;auto s=before;
        auto& root=s.roots[slot];const int n=jlimit(0,127,root.midi);
        if(field==0)root.mode=RootMode(mode.getSelectedId()-1);
        else if(field==1)root.midi=jlimit(0,127,n/12*12+pitch.getSelectedId()-1);
        else root.midi=jlimit(0,127,(octave.getSelectedId()-1)*12+n%12);
        host.editSettings(before,s);sync(host.readUI());}
public:
    SourceControls(EditorHost& h):host(h){
        fileName.setComponentID("source-file-name");fileName.setFont(font(14.5f));
        fileName.setBorderSize({});fileName.setMinimumHorizontalScale(1.f);fileName.setColour(Label::textColourId,ink::sub);
        addAndMakeVisible(fileName);
        warning.setComponentID("source-warning");warning.setBorderSize({});warning.setFont(font(13.5f));
        warning.setMinimumHorizontalScale(1.f);warning.setJustificationType(Justification::topLeft);
        warning.setColour(Label::textColourId,ink::warning);addChildComponent(warning);
        original.setup("audition-original","Original","Hear the imported recording");
        rebuilt.setup("audition-rebuilt","Resynth","Hear only this source rebuilt by the instrument");
        clear.setup("source-remove","Clear source","Remove this slot, without deleting the original audio file");
        configure(mode,"root-mode","Pitch interpretation",{"Auto","Manual","Unpitched"});
        configure(pitch,"root-note","Root pitch class",{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"});
        StringArray oct;for(int i=-1;i<=9;++i)oct.add(String(i));configure(octave,"root-octave","Root octave",oct);
        for(auto* c:std::initializer_list<Component*>{&original,&rebuilt,&clear,&mode,&pitch,&octave})addAndMakeVisible(c);
        for(auto* box : {&mode,&pitch,&octave})box->setLookAndFeel(&look);
        mode.onChange=[this]{assign(0);};pitch.onChange=[this]{assign(1);};octave.onChange=[this]{assign(2);};
        original.onClick=[this]{preview(slot?Audition::originalB:Audition::originalA);};
        rebuilt.onClick=[this]{preview(slot?Audition::rebuiltB:Audition::rebuiltA);};
        for(int i=0;i<3;++i){
            auto& key=solos[(size_t)i];String part=std::array<String,3>{"Attack","Body","Noise"}[(size_t)i];
            key.setup("solo-"+part.toLowerCase(),part,"Hear only the "+part.toLowerCase()+" component extracted from this source");
            key.setTitle("Solo "+part+" component");key.setName(key.getTitle());addAndMakeVisible(key);key.onClick=[this,i]{preview(parts[slot][i]);};
        }
        clear.onClick=[this]{host.removeSource(slot);sync(host.readUI());};
        for(int i=0;i<3;++i){
            const auto title=std::array<String,3>{"Pitch","Dynamics","Attack"}[(size_t)i];
            lanes[(size_t)i].setup("edit-lane-"+title.toLowerCase(),title,"Edit "+title.toLowerCase()+" of this source");
            lanes[(size_t)i].setTitle("Edit "+title+" lane");lanes[(size_t)i].setName(lanes[(size_t)i].getTitle());addAndMakeVisible(lanes[(size_t)i]);lanes[(size_t)i].onClick=[this,i]{switchLane((Lane)i);};
        }
        reset.setup("source-edit-reset","Reset lane","Restore only the selected source edit to its original shape");
        reset.onClick=[this]{if(lane==Lane::attack){draft.attackDb=0;draft.fadeInMs=0;}else selectedCurve()={};write();};
        configure(pointTime,"source-point-time","Selected point's source time",0,100,.1);pointTime.setTextValueSuffix("%");
        configure(offset,"source-point-offset","Selected point's correction",-12,12,.1);
        configure(attackDb,"source-attack-gain","Extracted attack level",-24,12,.1);attackDb.setTextValueSuffix(" dB");
        configure(fade,"source-attack-fade","Source fade-in",0,500,1);fade.setTextValueSuffix(" ms");
        for(auto*c:std::initializer_list<Component*>{&reset,&graph,&pointTime,&offset,&attackDb,&fade})addAndMakeVisible(c);
        graph.picked=[this]{pointFields();};graph.commit=[this]{selectedCurve()=graph.lane;write();};
        auto bind=[this](Slider& slider,auto fn){auto act=[this,&slider,fn]{if(!syncing)fn((float)slider.getValue());};
            slider.onValueChange=[&slider,act]{if(!slider.isMouseButtonDown())act();};slider.onDragEnd=act;};
        bind(pointTime,[this](float v){graph.setPointTime(v/100);});
        bind(offset,[this](float v){graph.setPointOffset(v);});
        bind(attackDb,[this](float v){draft.attackDb=v;write();});
        bind(fade,[this](float v){draft.fadeInMs=v;write();});
        for(auto* slider : {&pointTime,&offset,&attackDb,&fade}) look.apply(*slider);
        switchLane(Lane::pitch);
    }
    void open(int source){slot=source;switchLane(Lane::pitch);}
    void sync(const UiState& ui){
        syncing=true;state=ui;
        const auto file=ui.names[slot].isEmpty()?String("No sample loaded"):ui.names[slot];
        fileName.setText(file,dontSendNotification);fileName.setTooltip(file);
        warning.setText(ui.warnings[slot],dontSendNotification);warning.setTooltip(ui.warnings[slot]);warning.setVisible(ui.warnings[slot].isNotEmpty());
        draft=ui.sourceEdits[(size_t)slot];graph.sync(ui.sourceProfiles[(size_t)slot],lane,selectedCurve());pointFields();
        setValue(attackDb,draft.attackDb);setValue(fade,draft.fadeInMs);
        const bool available=ui.sources[(size_t)slot].valid||ui.names[(size_t)slot].isNotEmpty();
        reset.setEnabled(available);graph.setEnabled(available);pointTime.setEnabled(available&&graph.index()>0&&graph.index()+1<graph.lane.time.size());offset.setEnabled(available);attackDb.setEnabled(available);fade.setEnabled(available);
        auto r=ui.settings.roots[slot];mode.setSelectedId(1+(int)r.mode,dontSendNotification);
        auto n=jlimit(0,127,r.midi);pitch.setSelectedId(1+n%12,dontSendNotification);octave.setSelectedId(1+n/12,dontSendNotification);
        for(int i=1;i<=12;++i)pitch.setItemEnabled(i,n/12<10||i<=8);
        pitch.setEnabled(r.mode==RootMode::manual);octave.setEnabled(pitch.isEnabled());
        original.active(ui.activeAudition==(slot?Audition::originalB:Audition::originalA));rebuilt.active(ui.activeAudition==(slot?Audition::rebuiltB:Audition::rebuiltA));
        original.setEnabled(ui.sources[slot].valid);rebuilt.setEnabled(ui.sources[slot].valid&&!ui.busy);clear.setEnabled(ui.names[slot].isNotEmpty());for(int i=0;i<3;++i){solos[(size_t)i].active(ui.activeAudition==parts[slot][i]);solos[(size_t)i].setEnabled(rebuilt.isEnabled());}syncing=false;repaint();
    }
    void resized()override{
        constexpr int left=20, right=345, keyW=90, gap=6;
        fileName.setBounds(left,44,640,23);warning.setBounds(left,301,282,95);
        original.setBounds(left,101,138,31);rebuilt.setBounds(left+144,101,138,31);
        clear.setBounds(left,405,104,29);
        for(int i=0;i<3;++i){solos[(size_t)i].setBounds(left+i*(keyW+gap),167,keyW,31);
            lanes[(size_t)i].setBounds(right+i*133,101,125,31);}
        mode.setBounds(left,258,110,30);pitch.setBounds(138,258,82,30);octave.setBounds(228,258,74,30);
        graph.setBounds(right,139,391,152);pointTime.setBounds(439,328,297,28);offset.setBounds(439,364,297,28);
        attackDb.setBounds(pointTime.getBounds());fade.setBounds(offset.getBounds());reset.setBounds(639,405,97,29);
    }
    void paint(Graphics& g)override{
        constexpr int left=20, right=345;
        words(g,"Source "+String(slot?"B":"A"),{left,9,500,35},24,ink::text,true);
        const auto heading=[&](String title,int x,int y){words(g,title,{x,y,290,21},14.5f,ink::text,true);};
        heading("Audition",left,76);heading("Solo component",left,142);heading("Root note",left,211);
        words(g,"Mode",{left,236,108,20},13,ink::sub);words(g,"Note",{138,236,76,20},13,ink::sub);words(g,"Octave",{228,236,74,20},13,ink::sub);
        const bool hasSource=!state.names[slot].isEmpty()||state.sources[slot].valid;
        const auto n=state.detectedRoot[slot];
        const String explain=state.settings.roots[slot].mode==RootMode::unpitched?"Unpitched: no forced tuning.":
            n<0?"No single root detected. Choose Manual to set one.":"Detected "+noteName(n)+" ("+String(roundToInt(state.confidence[slot]*100))+"% confidence)";
        g.setColour(ink::sub);g.setFont(font(13.5f));if(hasSource&&state.warnings[slot].isEmpty())g.drawFittedText(explain,{left,301,282,43},Justification::topLeft,3,1.f);
        heading("Source shaping",right,76);
        if(hasSource){
            const auto& pitchTrace=state.sourceProfiles[(size_t)slot].pitchMidi;
            const bool detected=std::any_of(pitchTrace.begin(),pitchTrace.end(),[](float v){return std::isfinite(v)&&v>=0;});
            const auto key=[&](int x,int width,Colour colour,String caption){
                g.setColour(colour);g.fillRoundedRectangle(float(x),302.f,12.f,2.f,1.f);
                words(g,caption,{x+18,291,width-18,24},12.5f,ink::sub);
            };
            const auto measured=lane==Lane::attack?"Onset strength":lane==Lane::pitch?(detected?"Detected pitch":"No pitch detected"):"Original level (-60 to 0 dBFS)";
            key(right,188,Colour(0xff789083),measured);
            if(lane!=Lane::attack)key(right+190,201,Colour(0xff385c43),lane==Lane::pitch?"Pitch correction":"Level correction");
        }
        words(g,lane==Lane::attack?"Attack level":"Point time",{right,328,90,28},13.5f,ink::text,true);
        words(g,lane==Lane::attack?"Fade-in":"Offset",{right,364,90,28},13.5f,ink::text,true);
        const String help=lane==Lane::attack?"Fade-in shapes the start of the sample.":"Drag a point or enter its values above.";
        if(hasSource)words(g,help,{right,405,283,29},12.5f,ink::sub);
    }
};
class ExportControls final:public Component{
    EditorHost& host;dialog::FormLook look; Slider note,velocity,gate;dialog::Button listen,save;Label notice;bool sync_=false;
public:
    std::function<void()> browse;
    ExportControls(EditorHost& h):host(h){
        notice.setComponentID("export-status");notice.setFont(font(13.f));notice.setColour(Label::textColourId,ink::sub);
        notice.setBorderSize({});notice.setMinimumHorizontalScale(1.f);addAndMakeVisible(notice);
        configure(note,"export-note","Export MIDI note",0,127,1);note.textFromValueFunction=[](double n){return noteName((int)n)+" / "+String((int)n);};
        configure(velocity,"export-velocity","Export velocity",1,127,1);configure(gate,"export-gate","Time until key release",.015,30,.005);gate.setTextValueSuffix(" s");
        for(auto* slider : {&note,&velocity,&gate}) look.apply(*slider);
        save.primary=true;
        listen.setup("export-listen","Audition","Audition the selected note, velocity and gate, including release");
        save.setup("export-confirm","Save WAV...","Choose where to write this rendered note");
        for(auto*c:std::initializer_list<Component*>{&note,&velocity,&gate,&listen,&save})addAndMakeVisible(c);
        note.onValueChange=velocity.onValueChange=gate.onValueChange=[this]{if(!sync_)host.exportSettings((int)note.getValue(),(float)velocity.getValue()/127.f,(float)gate.getValue());};
        listen.onClick=[this]{host.audition(Audition::result);};save.onClick=[this]{if(browse)browse();};
    }
    void sync(const UiState& s){const String text=s.exportMessage.isEmpty()?"Render one MIDI note, including its release.":s.exportMessage;
        if(notice.getText()!=text){notice.setText(text,dontSendNotification);notice.setTooltip(text);}
        sync_=true;setValue(note,s.note);setValue(velocity,std::max(1,roundToInt(s.velocity*127)));setValue(gate,s.gateSeconds);save.setEnabled(s.ready&&!s.busy);listen.setEnabled(s.ready&&!s.previewDirty&&!s.busy);sync_=false;}
    void resized()override{notice.setBounds(20,47,418,34);note.setBounds(132,86,306,28);velocity.setBounds(132,129,306,28);gate.setBounds(132,172,306,28);listen.setBounds(20,235,102,34);save.setBounds(307,235,131,34);}
    void paint(Graphics& g)override{words(g,"Export WAV",{20,15,350,34},24,ink::text,true);
        for(int i=0;i<3;++i)words(g,std::array<String,3>{"MIDI note","Velocity","Gate length"}[(size_t)i],{20,86+i*43,108,28},14,ink::text,true);}
};
}
