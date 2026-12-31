#include "performance.h"
#include "envelope.h"
#include "keybed.h"
#include "source-controls.h"
#include "instrument-about.h"
#include "preset-browser-layout.h"

namespace morph::instrument::ui {
class Source final:public Component,public FileDragAndDropTarget{
    const int id;
public:
    DigitalButton load,edit,root;TransportKey preview{skin::Cap::playSource,skin::Cap::stopSource};Scope wave;String name;std::function<void(const File&)> drop;
    explicit Source(int i):id(i),wave(i!=0,false){
        const auto suffix=String(i),letter=String(i?"B":"A");
        identify(wave,"source-wave-"+suffix,"Choose or drop source "+letter);wave.setTooltip("Drop an audio file or click to browse");
        load.setup("load-"+suffix,"Load","Choose a local audio file");
        edit.setup("source-edit-"+suffix,"Edit","Edit source pitch, dynamics or attack");
        root.setup("source-root-"+suffix,"Root","View or edit the root note for source "+letter);
        preview.setup("source-play-"+suffix,"Play","Listen to the original source");
        setName("Source "+letter);setTitle(getName());
        edit.setTitle("Source "+letter+" settings");edit.setName(edit.getTitle());
        load.setTitle("Load source "+letter);load.setName(load.getTitle());
        preview.setTitle("Audition source "+letter);preview.setName(preview.getTitle());
        for(auto*c:std::initializer_list<Component*>{&load,&edit,&root,&preview,&wave})addAndMakeVisible(c);
    }
    void resized()override{
        wave.setBounds(12,35,397,101);preview.setBounds(11,142,63,34);
        root.setBounds(309,5,99,22);edit.setBounds(245,147,77,24);load.setBounds(330,147,79,24);
    }
    void paint(Graphics& g)override{
        words(g,id?"B":"A",{12,2,27,24},18,ink::text,true);
        // Pixel-accurate ellipsis preserves a readable font and keeps Root independent.
        words(g,name.isEmpty()?"No sample":name,{44,2,251,24},16.5f,ink::text,true);}
    bool isInterestedInFileDrag(const StringArray& f)override{return f.size()==1&&!f[0].endsWithIgnoreCase(".morphpreset")&&!f[0].endsWithIgnoreCase(".morphbank");}
    void filesDropped(const StringArray& f,int,int)override{if(f.size()==1&&drop)drop(File(f[0]));}
};
class PocketShade final:public Component{
    void paint(Graphics& g)override{g.fillAll(ink::well.withAlpha(.30f));}
};
class Pocket final:public Component{
public:
    Component* page=nullptr;DigitalButton done;std::function<void()> close;
    Pocket(){setFocusContainerType(FocusContainerType::keyboardFocusContainer);done.setup("dialog-close","Done","Return to the instrument");addAndMakeVisible(done);done.onClick=[this]{if(close)close();};}
    void show(Component& p,int w,int h){if(page)page->setVisible(false);page=&p;addAndMakeVisible(p);setSize(w,h);done.toFront(false);resized();}
    void resized()override{if(page)page->setBounds(getLocalBounds().reduced(9));done.setBounds(getWidth()-79,12,65,28);}
    void paint(Graphics& g)override{
        const auto box=getLocalBounds().toFloat();
        g.setColour(ink::raised);g.fillRoundedRectangle(box,7.f);
        g.setColour(ink::line.withAlpha(.64f));g.drawRoundedRectangle(box.reduced(.5f),6.5f,1.f);
    }
    bool keyPressed(const KeyPress& k)override{if(k==KeyPress::escapeKey){if(close)close();return true;}return false;}
};
class LabelHit final:public Button{
public:
    explicit LabelHit(String name):Button(name){identify(*this,name,name);}
    void paintButton(Graphics& g,bool,bool)override{morphui::focus(*this,g);}
};
class Surface final:public Component{
    Image cabinet=raster("instrument-chassis.png");
public:
    Surface(){setOpaque(true);}
    float peak=-120;bool overloaded=false;
    void setMeter(float level,bool over){if(level!=peak||over!=overloaded){peak=level;overloaded=over;repaint(746,400,106,11);}}
    void paint(Graphics& g)override{
        g.fillAll(ink::shell);
        if(cabinet.isValid() && cabinet.getWidth()==1800 && cabinet.getHeight()==1488){
            // Preserve the original hardware header, metal corners and every
            // pixel above the performance insert. Extend only the featureless
            // lower casting while retaining the original footer at native size.
            constexpr int top=570,bottom=42;
            g.setImageResamplingQuality(Graphics::highResamplingQuality);
            g.drawImage(cabinet,0,0,900,top,0,0,1800,top*2);
            g.drawImage(cabinet,0,top,900,getHeight()-top-bottom,0,top*2,1800,1488-(top+bottom)*2);
            g.drawImage(cabinet,0,getHeight()-bottom,900,bottom,0,1488-2*bottom,1800,2*bottom);
        }
        else skin::cabinet(g,getLocalBounds(),false);
        // Current interface keeps real lighting and branding registered to one base coordinate space.
        const auto& badge=skin::image(skin::Part::badge);
        if(badge.isValid())g.drawImageWithin(badge,35,5,138,56,RectanglePlacement::xLeft|RectanglePlacement::yMid);
        skin::rail(g,{23,263,854,174});skin::rail(g,{23,445,854,133});
        words(g,"Result",{251,271,397,16},12.4f,ink::sub,true);
        words(g,"Align",{671,271,184,16},12.4f,ink::sub,true);
        g.setColour(ink::line.withAlpha(.44f));g.drawHorizontalLine(330,671,855);
        words(g,"Output",{671,339,110,16},12.4f,ink::sub,true);
        g.setColour(ink::line.withAlpha(.46f));g.fillRoundedRectangle(748,402,102,6,2);
        // dBFS: -60 at the left edge, 0 at the headroom mark, +12 at the right.
        const auto w=102.f*jlimit(0.f,1.f,(peak+60.f)/72.f);
        if(w>0){g.setColour(overloaded?ink::warning:ink::accent);g.fillRoundedRectangle(748,402,w,6,2);}
        g.setColour(ink::text.withAlpha(.57f));g.drawVerticalLine(833,402,408);
        words(g,"Tone",{43,454,300,16},12.4f,ink::sub,true);
        words(g,"Articulation",{389,454,330,16},12.4f,ink::sub,true);
        words(g,"Stereo Blend",{745,454,113,16},12.4f,ink::sub,true);
        deck::divider(g,367,454,569);deck::divider(g,731,454,569);
    }
};
// Every blend property owns one direct physical rotary control.
class InlineBlend final:public Component{
    String title,readout;
public:
    const size_t index;
    morphui::Dial dial{morphui::DialRole::morph};
    DigitalButton link;
    InlineBlend(Dimension dimension,const char* name):title(name),index(size_t(dimension)){
        const auto suffix=String(int(index));
        setComponentID("inline-blend-"+suffix);setName(title+" blend");setTitle(getName());
        identify(dial,"dimension-"+suffix,title+" blend");
        dial.setRange(0,100,.1);
        dial.textFromValueFunction=[](double v){return String(v,1)+"% B";};
        link.setup("link-"+suffix,"Linked","Use main Morph position for "+title);
        link.chainCaption=title;link.setClickingTogglesState(true);link.setTitle(title+" link");link.setName(link.getTitle());
        addAndMakeVisible(dial);addAndMakeVisible(link);
    }
    void resized() override{
        const auto cx=getWidth()/2;
        dial.setBounds(cx-32,0,64,64);
        link.setBounds(4,58,getWidth()-8,24);
    }
    void sync(const Settings& s,bool available){
        const auto& d=s.detail[index];
        const bool timeDriven=d.linked&&s.modulation.source!=ModSource::manual;
        const float amount=d.linked?s.morph:d.value;
        setValue(dial,100*amount);dial.setEnabled(available&&!d.linked);
        link.setEnabled(available);link.active(d.linked);
        link.setButtonText(d.linked?"Linked":"Custom");
        const auto tip=d.linked?"Linked to Morph. Click to set independently.":"Custom value. Click to follow Morph.";
        const auto accessible=title+(d.linked?" linked to Morph":" custom value");
        if(link.getTooltip()!=tip){link.setTooltip(tip);link.setDescription(tip);link.setTitle(accessible);link.setName(accessible);}
        dial.setTooltip(d.linked?"Click the chain icon to adjust "+title+" independently.":"Blend "+title+" from A to B. Drag up, shift-drag for precision; double-click for 50%.");
        dial.setDescription(dial.getTooltip());
        auto v=roundToInt(amount*100);
        auto next=timeDriven?String("Follows ")+std::array<String,4>{"Morph","time","velocity","note"}[size_t(s.modulation.source)]:
             "A "+String(100-v)+"% / B "+String(v)+"%";
        if(next!=readout){readout=std::move(next);repaint();}
    }
    void paint(Graphics& g) override{
        words(g,readout,{0,80,getWidth(),16},11.7f,ink::sub,false,Justification::centred);
    }
};
class Editor final:public AudioProcessorEditor,private Timer,public FileDragAndDropTarget{
    static constexpr int mainWidth=900,mainHeight=908;
    EditorHost& host;AutomationTouches touches;Surface surface;patch::Header presetHeader;patch::Browser presetBrowser;
    Source a{0},b{1};Scope result{false,true};Envelope env;Keybed piano;
    ChoiceStrip alignment,scopeView;DigitalButton save;TransportKey play{skin::Cap::playResult,skin::Cap::stopResult},stop{skin::Cap::stopResult,skin::Cap::stopResult};
    LabelHit lower{"Piano octave down"},upper{"Piano octave up"},logo{"About Morph"};
    InstrumentAbout about{JucePlugin_VersionString};
    morphui::Dial morph{morphui::DialRole::morph},out{morphui::DialRole::output};
    std::array<InlineBlend,7> quickBlend{{{Dimension::pitch,"Pitch"},{Dimension::timbre,"Timbre"},{Dimension::texture,"Texture"},
                                        {Dimension::timing,"Timing"},{Dimension::attack,"Attack"},{Dimension::dynamics,"Dynamics"},{Dimension::stereo,"Blend"}}};
    SourceControls sourcePage;ExportControls exportPage;Performance performance;
    Label morphLabel,morphDriver,morphA,morphB,outLabel,peakLabel,keysTitle,status;
    TooltipWindow tooltip;PocketShade shade;Pocket pocket;Component::SafePointer<Component> returnTo;
    std::unique_ptr<FileChooser> chooser;
    bool updating=false,overlay=true;
    struct PriorControl{Component* component;bool enabled,accessible;};
    std::vector<PriorControl> priorControls;
    UiState last;
    void label(Label& l,String title,float size,bool bold=false){surface.addAndMakeVisible(l);l.setText(title,dontSendNotification);l.setFont(font(size,bold));l.setColour(Label::textColourId,ink::text);l.setBorderSize({});l.setMinimumHorizontalScale(1.f);l.setInterceptsMouseClicks(false,false);}
    template<class F> void change(F f){if(updating)return;const auto before=host.readUI().settings;auto s=before;f(s);host.editSettings(before,s);refresh();}
public:
    Editor(AudioProcessor& processor,EditorHost& h):AudioProcessorEditor(processor),host(h),touches(h),presetBrowser(h,presetHeader),sourcePage(h),exportPage(h),performance(h,touches),tooltip(this,420){
        setName("QenTerra Morph Instrument");setOpaque(true);addAndMakeVisible(surface);surface.setSize(mainWidth,mainHeight);
        surface.setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        surface.addAndMakeVisible(presetHeader);presetHeader.setBounds(227,15,452,34);
        surface.addChildComponent(presetBrowser);presetBrowser.setBounds(surface.getLocalBounds());
        presetBrowser.enter=[this]{suspendSurface(presetHeader.browser);};
        presetBrowser.leave=[this]{resumeSurface();};
        for(auto*c:std::initializer_list<Component*>{&a,&b,&result,&env,&piano,&morph,&out,&lower,&upper,&logo,&performance,&alignment,&play,&save,&scopeView,&stop})surface.addAndMakeVisible(c);
        auto slot=[this](Source& s,int i){s.load.onClick=s.wave.load=[this,i]{browse(i);};
            s.drop=[this,i](const File& f){host.openSource(i,f);refresh();};
            s.edit.onClick=[this,i,&s]{sourcePage.open(i);open(sourcePage,775,465,s.edit);};
            s.root.onClick=[this,i,&s]{sourcePage.open(i);open(sourcePage,775,465,s.root);};
            s.preview.onClick=[this,i]{auto mode=i?Audition::originalB:Audition::originalA;host.audition(host.readUI().activeAudition==mode?Audition::stop:mode);};};
        slot(a,0);slot(b,1);
        alignment.setup("alignment","Source alignment",{{"Stretch",72},{"Loop",55},{"Free",57}});
        for(int i=0;i<3;++i){auto& option=alignment.option(i);
            option.setComponentID(option.getButtonText().toLowerCase());
            option.setTooltip(std::array<String,3>{"Align source timing to the blend","Cycle the shorter source","Let both sources run on their own clocks"}[size_t(i)]);}
        alignment.onChoice=[this](int i){change([&](auto& s){s.alignment=Alignment(i);});};
        performance.onSettingsEdited=[this]{refresh();};
        for(auto& q:quickBlend){
            surface.addAndMakeVisible(q);
            const auto idx=q.index;
            q.link.onClick=[this,idx]{change([&](auto& s){auto& d=s.detail[idx];if(d.linked)d.value=s.morph;d.linked=!d.linked;});};
            static constexpr const char* blendParams[]{"timbre","pitch","attackMix","dynamics","texture","timing","stereo"};
            q.dial.hostGesture=[this,&q,idx](bool down){if(down)touches.begin(q.dial,blendParams[idx]);else touches.end(q.dial);};
            q.dial.onValueChange=[this,idx,&q]{change([&](auto& s){if(!s.detail[idx].linked)s.detail[idx].value=float(q.dial.getValue())*.01f;});};
        }
        out.setRange(-60,6,.01);morph.setTooltip("0%: source A. 100%: source B. Shift-drag for precision.");out.setTooltip("Instrument output gain");
        morph.hostGesture=[this](bool down){if(down)touches.begin(morph,"morph");else touches.end(morph);};
        out.hostGesture=[this](bool down){if(down)touches.begin(out,"output");else touches.end(out);};
        morph.onValueChange=[this]{change([&](auto& s){s.morph=(float)morph.getValue()*.01f;});};
        out.onValueChange=[this]{change([&](auto& s){s.outputDb=(float)out.getValue();});};
        result.underEnvelope=overlay;identify(result,"result-wave","Result C waveform");result.setWantsKeyboardFocus(false);
        env.dragEnded=[this]{touches.end(env);};
        env.changed=[this](AHDSR previous,AHDSR next){if(updating)return;
            auto before=host.readUI().settings;before.envelope=previous;auto after=before;after.envelope=next;
            if(env.dragging)touches.beginChanged(env,before,after);
            host.editSettings(before,after);refresh();};
        play.setup("result-play","Play C","Audition C at the chosen export note, velocity and gate");play.onClick=[this]{host.audition(host.readUI().activeAudition==Audition::result?Audition::stop:Audition::result);};
        stop.setup("stop-audition","Stop","Stop source or result audition");stop.onClick=[this]{host.audition(Audition::stop);};
        save.setup("export","Export WAV","Choose MIDI note, velocity and gate, then save WAV");save.onClick=[this]{open(exportPage,477,305,save);};
        scopeView.setup("scope-view","Result view",{{"Wave",49},{"Envelope",79}});
        scopeView.option(0).setComponentID("wave-mode");scopeView.option(1).setComponentID("envelope-mode");
        scopeView.onChoice=[this](int i){overlay=i==1;env.setVisible(overlay);if(!overlay)touches.end(env);scopeView.select(i);result.underEnvelope=overlay;result.repaint();};
        piano.play=[this](int n,bool on,float v){host.keyboard(n,on,v);};lower.onClick=[this]{piano.octave(-1);};upper.onClick=[this]{piano.octave(1);};
        auto keyboardTitle=[this](int n){keysTitle.setText("Keyboard        "+noteName(n)+String::fromUTF8(" – ")+noteName(n+36),dontSendNotification);};
        piano.octaveChanged=keyboardTitle;
        auto member=[this](Label& l,String id,String name,float size,bool bold,Justification justification){
            label(l,name,size,bold);l.setComponentID(id);l.setJustificationType(justification);};
        member(morphLabel,"morph-dial-label","Morph",15.f,true,Justification::centred);
        member(morphDriver,"morph-driver","",12.f,false,Justification::centred);
        member(morphA,"morph-a-value","A",15.f,false,Justification::centred);member(morphB,"morph-b-value","B",15.f,false,Justification::centred);
        member(outLabel,"output-value","",16.f,true,Justification::centredLeft);
        member(peakLabel,"output-peak","",11.6f,false,Justification::centredLeft);peakLabel.setTitle("Output peak");
        peakLabel.setTooltip("Maximum output level in dBFS. Reduce Output if it exceeds zero.");peakLabel.setInterceptsMouseClicks(true,false);
        label(keysTitle,"",12.f,true);keyboardTitle(piano.base());label(status,"",12);status.setComponentID("instrument-status");
        a.setBounds(23,74,421,179);b.setBounds(456,74,421,179);result.setBounds(251,289,397,101);env.setBounds(result.getBounds());
        piano.setBounds(42,754,816,112);lower.setBounds(43,754,41,112);upper.setBounds(816,754,41,112);
        alignment.setBounds(671,297,184,24);
        morph.setBounds(96,285,110,110);morphA.setBounds(70,318,24,24);morphB.setBounds(208,318,24,24);
        morphLabel.setBounds(75,386,154,19);morphDriver.setBounds(40,405,223,17);
        out.setBounds(669,354,70,70);outLabel.setBounds(745,356,106,22);peakLabel.setBounds(745,380,112,16);
        const std::array<int,7> centres{82,193,304,430,544,659,802};
        for(size_t i=0;i<quickBlend.size();++i)quickBlend[i].setBounds(centres[i]-54,470,108,98);
        performance.setBounds(23,586,854,145);
        play.setBounds(249,393,64,32);stop.setBounds(314,393,64,32);scopeView.setBounds(382,397,128,23);save.setBounds(516,397,132,23);
        keysTitle.setBounds(48,735,335,19);status.setBounds(47,877,808,25);
        shade.setInterceptsMouseClicks(true,true);surface.addChildComponent(shade);shade.setBounds(surface.getLocalBounds());surface.addChildComponent(pocket);
        surface.addChildComponent(about);about.setBounds(surface.getLocalBounds());
        logo.setComponentID("about-trigger");logo.setTitle("About Morph");logo.setTooltip("About Morph");
        logo.setMouseCursor(MouseCursor::PointingHandCursor);logo.setBounds(31,4,148,55);
        logo.onClick=[this]{
            if(pocket.isVisible()||about.isVisible()||presetBrowser.isVisible())return;
            suspendSurface(logo);about.reveal();
        };
        about.onDismissed=[this]{resumeSurface();};
        pocket.close=[this]{close();};exportPage.browse=[this]{browse(-1);};
        setResizable(true,true);updateResizeLimits();setSize(mainWidth,mainHeight);
        refresh();startTimerHz(12);
    }
    ~Editor()override{stopTimer();cancelTouches();piano.release();chooser.reset();}
    void visibilityChanged()override{if(!isVisible())cancelTouches();}
    void resized()override{
        const int logicalWidth=mainWidth;const float k=displayScale();
        const float padX=(getWidth()-logicalWidth*k)*.5f,padY=(getHeight()-mainHeight*k)*.5f;
        const float offsetX=std::abs(padX)<.5f?0.f:padX,offsetY=std::abs(padY)<.5f?0.f:padY;
        surface.setTransform(AffineTransform::scale(k).translated(offsetX,offsetY));presetBrowser.scaleChanged(k);
    }
    bool isInterestedInFileDrag(const StringArray& f)override{return !pocket.isVisible()&&!about.isVisible()&&presetBrowser.isInterestedInFileDrag(f);}
    void filesDropped(const StringArray& f,int,int)override{if(isInterestedInFileDrag(f)){presetBrowser.open();presetBrowser.filesDropped(f,0,0);}}
    bool keyPressed(const KeyPress& k)override{
        if(!pocket.isVisible()&&!about.isVisible()&&!presetBrowser.isVisible()&&k.getModifiers().isCommandDown()&&k.getKeyCode()=='S'){
            presetBrowser.saveFromShortcut(k.getModifiers().isShiftDown());return true;}return false;
    }
    void paint(Graphics& g)override{g.fillAll(ink::shell);}
private:
    float displayScale()const noexcept{return jmin(getWidth()/float(mainWidth),getHeight()/float(mainHeight));}
    void updateResizeLimits(){
        if(auto*c=getConstrainer())c->setFixedAspectRatio(double(mainWidth)/mainHeight);
        setResizeLimits(roundToInt(mainWidth*.75),roundToInt(mainHeight*.75),roundToInt(mainWidth*1.75),roundToInt(mainHeight*1.75));
    }
    void cancelTouches(){env.cancelDrag();performance.cancelDrag();touches.endAll();}
    void suspendSurface(Component& trigger){
        cancelTouches();piano.release();returnTo=&trigger;priorControls.clear();
        for(auto* c:surface.getChildren()){
            if(c==&shade||c==&pocket||c==&about||c==&presetBrowser)continue;
            priorControls.push_back({c,c->isEnabled(),c->isAccessible()});
            c->setEnabled(false);c->setAccessible(false);
        }
    }
    void resumeSurface(){
        for(auto p:priorControls){p.component->setEnabled(p.enabled);p.component->setAccessible(p.accessible);}
        priorControls.clear();refresh();
        if(returnTo!=nullptr&&returnTo->isEnabled()&&returnTo->isShowing()&&getPeer()!=nullptr)returnTo->grabKeyboardFocus();
        returnTo=nullptr;
    }
    void open(Component& page,int w,int h,Component& trigger){
        if(pocket.isVisible()||about.isVisible()||presetBrowser.isVisible())return;
        suspendSurface(trigger);shade.setVisible(true);pocket.show(page,w,h);
        pocket.setCentrePosition(mainWidth/2,mainHeight/2);pocket.setVisible(true);pocket.toFront(false);
        if(getPeer()!=nullptr)pocket.done.grabKeyboardFocus();refresh();
    }
    void close(){
        pocket.setVisible(false);shade.setVisible(false);resumeSurface();
    }
    void browse(int i){
        if(chooser)return;bool exporting=i<0;
        chooser=std::make_unique<FileChooser>(exporting?"Export a note from Morph":"Load source "+String(i?"B":"A"),exporting?File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("morph-hybrid.wav"):File{},exporting?"*.wav":"*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.wv");
        int flags=exporting?FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting:FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles;
        chooser->launchAsync(flags,[safe=Component::SafePointer<Editor>(this),i](const FileChooser& fc){if(!safe)return;auto file=fc.getResult();if(file!=File{}){if(i<0){if(safe->host.readUI().ready)safe->host.exportWav(file);}else safe->host.openSource(i,file);}safe->chooser.reset();safe->refresh();});
    }
    void timerCallback()override{presetBrowser.tick();refresh();}
    void refresh(){
        updating=true;auto u=host.readUI();const auto& s=u.settings;const bool main=!pocket.isVisible()&&!about.isVisible()&&!presetBrowser.isVisible();
        auto syncWave=[](Scope& sc,const Wave& w,const String& msg,bool stale){
            if(sc.wave.valid!=w.valid||sc.wave.lo!=w.lo||sc.wave.hi!=w.hi||sc.message!=msg||sc.stale!=stale){sc.wave=w;sc.message=msg;sc.stale=stale;sc.repaint();}
        };
        for(int i=0;i<2;++i){auto& src=i?b:a;const auto& spec=s.roots[i];const auto n=u.detectedRoot[i];
            const auto pitch=spec.mode==RootMode::unpitched?String("Unpitched"):spec.mode==RootMode::manual?noteName(spec.midi):
                    n<0?String::fromUTF8("—"):noteName(n);
            const auto assignment=spec.mode==RootMode::manual?"Manual":spec.mode==RootMode::unpitched?"Unpitched":"Auto";
            src.root.setButtonText("Root  "+pitch);src.root.setTooltip("Root note: "+pitch+" ("+assignment+"). Click to edit.");
            src.root.setTitle("Source "+String(i?"B":"A")+" "+src.root.getTooltip());
            const auto hint=u.warnings[i].isNotEmpty()?u.warnings[i]:u.names[i];
            src.wave.setTooltip(hint.isEmpty()?"Drop an audio file or click to browse":hint);
            if(src.name!=u.names[i]){src.name=u.names[i];src.repaint();}
            syncWave(src.wave,u.sources[i],"Drop sample "+String(i?"B":"A"),false);
            src.load.setButtonText(u.names[i].isEmpty()?"Load":"Replace");src.preview.setEnabled(u.sources[i].valid);const bool sounding=u.activeAudition==(i?Audition::originalB:Audition::originalA);src.preview.active(sounding);src.preview.setButtonText(sounding?"Stop":"Play");
        }
        alignment.select(int(s.alignment));
        morph.setValue(s.morph*100,dontSendNotification);out.setValue(s.outputDb,dontSendNotification);
        auto motion=s.modulation.source;bool manual=motion==ModSource::manual;
        if(main)morph.setEnabled(manual);
        for(auto& q:quickBlend)q.sync(s,main);
        String modLabel=std::array<String,4>{"Manual","Time","Velocity","Note"}[(size_t)motion];
        const int percentB=roundToInt(100*s.morph);
        morphDriver.setText(manual?"A "+String(100-percentB)+"% / B "+String(percentB)+"%":modLabel,dontSendNotification);
        morph.setTooltip(manual?"0%: source A. 100%: source B. Shift-drag for precision.":"Controlled by "+modLabel+". Choose Manual under Morph Mod to use the dial.");
        outLabel.setText(signedDb(s.outputDb),dontSendNotification);
        surface.setMeter(u.outputPeakDb,u.overload);
        String peakReadout=(u.overload?String("OVER   "):String("Peak   "))+(u.outputPeakDb<=-119.9f?String("--"):String(u.outputPeakDb,1))+" dBFS";
        peakLabel.setText(peakReadout,dontSendNotification);
        const auto color=u.overload?ink::warning:ink::sub;
        if(peakLabel.findColour(Label::textColourId)!=color)peakLabel.setColour(Label::textColourId,color);
        String resultText;
        const bool gotA=u.sources[0].valid,gotB=u.sources[1].valid;
        if(u.busy) resultText="Preparing source models...";
        else if(gotA&&gotB&&u.ready)resultText=u.previewDirty?"Updating preview…":String();
        else if(gotA||gotB)resultText=gotA?"A only / load B to blend":"B only / load A to blend";
        else if(u.warnings[0].isNotEmpty()||u.warnings[1].isNotEmpty())resultText="Source unavailable / choose a file to relink";
        else resultText="Load a source to begin";
        syncWave(result,u.result,overlay?"":resultText,!u.ready||u.busy||u.previewDirty);
        env.sync(s.envelope);if(u.settings.envelope.attack!=last.settings.envelope.attack||u.settings.envelope.hold!=last.settings.envelope.hold||u.settings.envelope.decay!=last.settings.envelope.decay||u.settings.envelope.sustain!=last.settings.envelope.sustain||u.settings.envelope.release!=last.settings.envelope.release||u.settings.envelope.attackCurve!=last.settings.envelope.attackCurve||u.settings.envelope.decayCurve!=last.settings.envelope.decayCurve||u.settings.envelope.releaseCurve!=last.settings.envelope.releaseCurve)env.repaint();
        play.active(u.activeAudition==Audition::result);play.setButtonText(u.activeAudition==Audition::result?"Stop":"Play C");if(main){stop.setEnabled(u.activeAudition!=Audition::stop);play.setEnabled(u.ready&&!u.busy&&!u.previewDirty);save.setEnabled(u.ready&&!u.busy);}
        scopeView.select(overlay?1:0);piano.sync(u.held);
        String notice=u.status;
        if(notice=="Ready to play."||notice=="Load a source to begin.")notice.clear();
        if(notice.isEmpty()&&(u.busy||u.previewDirty))notice=resultText;
        if(notice.isEmpty())for(const auto& warning:u.warnings)if(warning.isNotEmpty()){notice=warning;break;}
        status.setText(notice,dontSendNotification);status.setVisible(notice.isNotEmpty());
        performance.sync(s);
        if(pocket.isVisible()){if(pocket.page==&sourcePage)sourcePage.sync(u);if(pocket.page==&exportPage)exportPage.sync(u);}
        last=std::move(u);touches.endInactive();updating=false;
    }
};
}
namespace morph::instrument{
juce::AudioProcessorEditor* makeInstrumentEditor(juce::AudioProcessor& p,EditorHost& h){return new ui::Editor(p,h);}
}
