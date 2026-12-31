#include "../src/instrument/ui/keybed.h"
#include "../src/instrument/ui/digital-controls.h"
#include "../src/instrument/ui/instrument-about.h"
#include "../src/instrument/ui/envelope.h"
#include "../src/instrument/parameters.h"
#include "../src/instrument/ui/preset-browser-layout.h"
#include "../src/instrument/processor.h"
#include <chrono>
#include <thread>
#include "instrument-optics-checks.h"
#include <iostream>
#include <stdexcept>
using namespace juce;namespace mi=morph::instrument;namespace ui=mi::ui;
namespace {
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
void envelopeDragOwnership(){
    ui::Envelope env;env.setSize(400,130);
    auto anchor=env.points()[0];auto now=Time::getCurrentTime();
    auto mouse=[&](Point<float> p,bool drag){
        return MouseEvent(Desktop::getInstance().getMainMouseSource(),p,
            ModifierKeys(ModifierKeys::leftButtonModifier),1,0,0,0,0,
            &env,&env,now,anchor,now,1,drag);
    };
    mi::AHDSR before,after;
    env.changed=[&](mi::AHDSR x,mi::AHDSR y){before=x;after=y;};
    env.mouseDown(mouse(anchor,false));env.mouseDrag(mouse(anchor+Point<float>{6,0},true));
    float attack=env.values.attack;
    // Simulate an unrelated DAW-driven Release refresh while Attack drag
    // remains anchored to the original mouseDown values.
    env.values.release=.83f;
    env.mouseDrag(mouse(anchor+Point<float>{10,0},true));
    require(after.attack>attack&&before.release==.83f&&after.release==.83f,"Attack drag overwrote DAW Release");
}
class Shell final:public AudioProcessor{
public:
    const String getName()const override{return "Editor test";}
    bool acceptsMidi()const override{return true;}bool producesMidi()const override{return false;}
    double getTailLengthSeconds()const override{return 0;}
    void prepareToPlay(double,int)override{}void releaseResources()override{}
    void processBlock(AudioBuffer<float>&,MidiBuffer&)override{}
    AudioProcessorEditor* createEditor()override{return nullptr;}bool hasEditor()const override{return false;}
    int getNumPrograms()override{return 1;}int getCurrentProgram()override{return 0;}
    void setCurrentProgram(int)override{}const String getProgramName(int)override{return {};}
    void changeProgramName(int,const String&)override{}
    void getStateInformation(MemoryBlock&)override{}void setStateInformation(const void*,int)override{}
};
struct Host:mi::EditorHost{
    mi::UiState s;
    struct Played{int n;bool on;float v;};std::vector<Played> played;
    mi::UiState readUI()const override{return s;}
    void changeSettings(const mi::Settings& v)override{s.settings=v;}
    void editSettings(const mi::Settings& before,const mi::Settings& after)override{
        const auto old=mi::pack(before),next=mi::pack(after);auto live=mi::pack(s.settings);
        for(size_t i=0;i<live.size();++i)if(old[i]!=next[i])live[i]=next[i];s.settings=mi::unpack(live);
    }
    void parameterTouch(std::string_view,bool)override{}
    void editSource(int i,const mi::SourceEdit& e)override{s.sourceEdits[(size_t)i]=e;}
    void openSource(int i,const File& f)override{s.names[i]=f.getFileName();s.sources[i].valid=true;}
    void removeSource(int i)override{s.names[i]={};s.sources[i].valid=false;}
    void audition(mi::Audition a)override{s.activeAudition=a;}
    void keyboard(int n,bool on,float v)override{played.push_back({n,on,v});s.held[(size_t)n]=on;}
    void exportSettings(int n,float v,float g)override{s.note=n;s.velocity=v;s.gateSeconds=g;}
    void exportWav(const File&)override{}
};
Component* find(Component& parent,const String& id){if(parent.getComponentID()==id)return &parent;for(auto*c:parent.getChildren())if(auto* match=find(*c,id))return match;return nullptr;}
template<class T> T& as(Component& p,String id){auto* c=dynamic_cast<T*>(find(p,id));require(c!=nullptr,"Missing required control");return *c;}
void click(Component& p,String id){auto& b=as<Button>(p,id);if(!b.isEnabled())throw std::runtime_error(("Disabled action: "+id).toStdString());b.onClick();}
#include "instrument-gesture-checks.h"
void shot(Component& c,const File& path,float scale=1.f){
    auto image=c.createComponentSnapshot(c.getLocalBounds(),true,scale);auto stream=path.createOutputStream();
    require(stream!=nullptr,"Screenshot permission");stream->setPosition(0);stream->truncate();require(PNGImageFormat().writeImageToStream(image,*stream),"Screenshot encoding");}
void exercise(const StringArray& cli){
    // Native controls use embedded Blender artwork, not runtime source paths.
    struct Sheet { const char* file; int width, height; };
    for (auto sheet : {Sheet{"instrument-chassis.png",1800,1488},
                       Sheet{"instrument-fader-track.png",312,44},
                       Sheet{"instrument-fader-cap.png",36,46},
                       Sheet{"instrument-fader-cap-pressed.png",36,46}}) {
        const auto image=ui::raster(sheet.file);
        require(image.isValid() && image.hasAlphaChannel() &&
                image.getWidth()==sheet.width && image.getHeight()==sheet.height,
                sheet.file);
    }
    Shell shell;Host h;
    h.s.names={"Source A test","Source B test"};h.s.detectedRoot={60,-1};h.s.confidence={.94f,0};h.s.ready=true;h.s.status="Ready to play.";h.s.outputPeakDb=1.6f;h.s.overload=true;
    for(size_t i=0;i<256;++i){for(int n=0;n<3;++n){auto& w=n<2?h.s.sources[n]:h.s.result;w.valid=true; // Deliberately identifiable non-audio test graph.
        w.hi[i]=float((i*(n+1))%67)/67.f*.65f;w.lo[i]=-.66f*w.hi[i];}}
    std::unique_ptr<AudioProcessorEditor> e(mi::makeInstrumentEditor(shell,h));e->setVisible(true);
    for(auto size:{Point<int>{675,681},Point<int>{900,908},Point<int>{1350,1362},Point<int>{1050,760}}){
        e->setSize(size.x,size.y);auto box=[&](String id){auto*c=find(*e,id);require(c,"Missing CRT");return e->getLocalArea(c,c->getLocalBounds());};
        auto a=box("source-wave-0"),b=box("source-wave-1"),c=box("result-wave");require(std::abs(a.getWidth()-c.getWidth())<=1&&std::abs(a.getHeight()-c.getHeight())<=1,"Result CRT mismatch");
        if(size.x==900)require(a.getWidth()==397&&a.getHeight()==101&&b.getWidth()==397&&b.getHeight()==101&&c.getWidth()==397&&c.getHeight()==101,"Wrong native CRT raster aspect");
        require(a.getY()==b.getY()&&c.getY()>a.getBottom()&&std::abs(c.getCentreX()-size.x/2)<=2,"CRT registration");
        require(e->getLocalBounds().contains(box("piano")),"Keyboard clipped");
    }e->setSize(900,908);
    require(!as<Label>(*e,"instrument-status").isVisible(),"Idle text must not occupy the chassis");
    h.s.previewDirty=true;click(*e,"stretch");
    require(as<Label>(*e,"instrument-status").getText()==String::fromUTF8("Updating preview…"),"Preview status must decode as UTF-8");
    h.s.previewDirty=false;click(*e,"stretch");
    // Interacting with the display is presentation-only, including repeated clicks on its selected tab.
    auto hostValues=mi::pack(h.s.settings);
    for(auto scale:{.75,1.,1.75}){
        e->setSize(roundToInt(900*scale),roundToInt(908*scale));
        auto hit=[&](String id){auto& child=as<Component>(*e,id);auto centre=e->getLocalPoint(&child,child.getLocalBounds().getCentre());
            auto* target=e->getComponentAt(centre);return target==&child||child.isParentOf(target);};
        for(auto id:{"source-root-0","source-edit-1","stretch","wave-mode","envelope-mode","export","mod-source-2","playback-1","voices-0","poly-headroom-0","link-6"})
            if(!hit(id))throw std::runtime_error(std::string("Covered at ")+std::to_string(scale)+": "+id);
        for(int i=0;i<7;++i){
            auto& lane=as<Component>(*e,"inline-blend-"+String(i));auto& link=as<Button>(*e,"link-"+String(i));
            for(auto dx:{-12,18}){ // left part of the caption and the chain to its right
                auto point=e->getLocalPoint(&lane,Point<int>{lane.getWidth()/2+dx,70});
                require(e->getComponentAt(point)==&link,"Blend label and link must share a target");
            }
        }
        auto& knob=as<Slider>(*e,"morph");auto& aMark=as<Label>(*e,"morph-a-value");auto& bMark=as<Label>(*e,"morph-b-value");
        require(aMark.getWidth()==bMark.getWidth()
                &&aMark.getBounds().getCentreX()+bMark.getBounds().getCentreX()==2*knob.getBounds().getCentreX(),
                "Source endpoints must flank the Morph dial symmetrically");
        click(*e,"wave-mode");click(*e,"wave-mode");
        require(!as<Component>(*e,"amplitude-envelope").isVisible()&&as<Button>(*e,"wave-mode").getToggleState(),"Wave tab must stay selected");
        click(*e,"envelope-mode");require(as<Component>(*e,"amplitude-envelope").isVisible(),"Envelope tab must explicitly select its view");
    }e->setSize(900,908);require(mi::pack(h.s.settings)==hostValues,"Scope selection changed an audio parameter");
    auto originalName=h.s.names[0];h.s.names[0]=String::repeatedString(String::fromUTF8("long-unicode-α-"),20)+".wav";click(*e,"stretch");
    require(as<ui::Scope>(*e,"source-wave-0").getTooltip()==h.s.names[0],"Truncated filenames must remain available");
    click(*e,"source-root-0");require(as<Component>(*e,"root-mode").isEnabled(),"Root shortcut did not activate import settings");click(*e,"dialog-close");
    h.s.names[0]=originalName;click(*e,"stretch");
    h.s.status="Unable to decode sample";click(*e,"loop");
    require(as<Label>(*e,"instrument-status").isVisible()&&as<Label>(*e,"instrument-status").getText()==h.s.status,"Error text was hidden with idle copy");
    h.s.status="Ready to play.";click(*e,"stretch");
    auto& meter=as<Label>(*e,"output-peak");require(meter.getText().contains("OVER")&&meter.getText().contains("1.6 dBFS"),"Actual host peak warning missing");
    auto fixed=meter.getBounds();h.s.outputPeakDb=-120;h.s.overload=false;click(*e,"free");require(meter.getText().contains("-- dBFS")&&!meter.getText().contains("OVER")&&meter.getBounds()==fixed,"Peak meter failed to reset without layout shift");
    auto& p=as<ui::Keybed>(*e,"piano");require(p.offsetAt({74,40})==1&&p.offsetAt({74,90})==0&&p.offsetAt({10,50})<0,"Black key priority or white tail");
    p.setContact(0,60,.75f);p.setContact(1,60,.4f);p.setContact(0,-1,0);require(h.played.size()==1,"Unbalanced duplicate contact");p.release();require(h.played.size()==2&&!h.played.back().on,"Lost focus must release");
    p.setContact(4,64,.55f);p.octave(1);require(!h.played.back().on&&p.base()==60,"Octave switch releases previous notes");
    auto& env=as<ui::Envelope>(*e,"amplitude-envelope");for(float t:{0.f,.001f,.25f,7.f,30.f})require(std::abs(env.decode(env.encode(t))-t)<.0001f,"Envelope time mapping not reversible");
    float orig=h.s.settings.envelope.attack;env.keyPressed(KeyPress(KeyPress::rightKey));require(h.s.settings.envelope.attack>orig,"Envelope not bound");env.selected=2;env.keyPressed(KeyPress(KeyPress::downKey));require(h.s.settings.envelope.sustain<1,"Sustain is a level");
    click(*e,"free");require(h.s.settings.alignment==mi::Alignment::free,"Free alignment not bound");click(*e,"voices-0");require(h.s.settings.mono&&as<Slider>(*e,"glide").isEnabled(),"Mono glide missing");
    click(*e,"source-edit-0");auto& mode=as<ComboBox>(*e,"root-mode");mode.setSelectedId(2,sendNotificationSync);as<ComboBox>(*e,"root-note").setSelectedId(8,sendNotificationSync);as<ComboBox>(*e,"root-octave").setSelectedId(6,sendNotificationSync);
    require(h.s.settings.roots[0].mode==mi::RootMode::manual&&h.s.settings.roots[0].midi==67,"Manual source root/octave");
    as<Slider>(*e,"source-point-time").setValue(61,sendNotificationSync);as<Slider>(*e,"source-point-offset").setValue(5.5,sendNotificationSync);require(std::abs(h.s.sourceEdits[0].pitch.time[2]-.61f)<.001f&&std::abs(h.s.sourceEdits[0].pitch.value[2]-5.5f)<.001f,"Source pitch timing or offset not bound");
    click(*e,"edit-lane-dynamics");as<Slider>(*e,"source-point-offset").setValue(-7,sendNotificationSync);require(h.s.sourceEdits[0].dynamics.value[2]==-7&&h.s.sourceEdits[0].pitch.value[2]==5.5f,"Independent source level correction");
    click(*e,"edit-lane-attack");as<Slider>(*e,"source-attack-gain").setValue(-12,sendNotificationSync);as<Slider>(*e,"source-attack-fade").setValue(65,sendNotificationSync);require(h.s.sourceEdits[0].attackDb==-12&&h.s.sourceEdits[0].fadeInMs==65,"Source attack not bound");
    click(*e,"source-edit-reset");require(h.s.sourceEdits[0].attackDb==0&&h.s.sourceEdits[0].fadeInMs==0&&h.s.sourceEdits[0].dynamics.value[2]==-7&&h.s.sourceEdits[1]==mi::SourceEdit{},"Lane reset isolation");click(*e,"edit-lane-pitch");
    if(cli.size()>2)shot(*e,File(cli[2]));
    click(*e,"audition-rebuilt");require(h.s.activeAudition==mi::Audition::rebuiltA,"Source resynth audition");for(auto [id,part]:std::array<std::pair<const char*,mi::Audition>,3>{{{"solo-attack",mi::Audition::attackA},{"solo-body",mi::Audition::bodyA},{"solo-noise",mi::Audition::noiseA}}}){click(*e,id);require(h.s.activeAudition==part,"Wrong source component audition");}
    click(*e,"dialog-close");click(*e,"source-edit-1");click(*e,"solo-noise");require(h.s.activeAudition==mi::Audition::noiseB,"Wrong source B component audition");click(*e,"solo-noise");require(h.s.activeAudition==mi::Audition::stop,"Solo should stop");click(*e,"dialog-close");
    auto bounds=[&](String id){auto*c=find(*e,id);require(c,"Missing control");return e->getLocalArea(c,c->getLocalBounds());};
    auto& dial=as<Slider>(*e,"morph");dial.setValue(25,sendNotificationSync);
    require(as<Label>(*e,"morph-a-value").getText()=="A"&&as<Label>(*e,"morph-b-value").getText()=="B"&&as<Label>(*e,"morph-driver").getText()=="A 75% / B 25%","Morph endpoint proportions");
    require(bounds("morph-a-value").getRight()<=bounds("morph").getX()&&bounds("morph-b-value").getX()>bounds("morph").getRight()&&bounds("morph-dial-label").getY()>bounds("morph").getCentreY(),"Morph label and endpoint registration");
    const std::array<int,7> direct{1,0,4,6,5,2,3};
    auto blendId=[](int i){return "dimension-"+String(i);};
    auto linkId=[](int i){return "link-"+String(i);};
    auto groupId=[](int i){return "inline-blend-"+String(i);};
    for(int i:direct){
        auto& control=as<morphui::Dial>(*e,blendId(i));
        auto& link=as<Button>(*e,linkId(i));
        require(control.isVisible()&&!control.isEnabled()&&link.getButtonText()=="Linked"&&control.getValue()==25,"Linked physical control should follow the global dial");
        require(link.getToggleState()&&link.getClickingTogglesState()&&link.getWantsKeyboardFocus()&&link.getTooltip().contains("Linked to Morph")&&link.getName().contains("linked to Morph"),"Chain toggle must expose its initial state and keyboard affordance");
        require(control.getParentComponent()==find(*e,groupId(i))&&link.getParentComponent()==find(*e,groupId(i)),"Direct lane is not in the compact surface");
        click(*e,linkId(i));
        require(!link.getToggleState()&&link.getTooltip().contains("Custom value")&&link.getName().contains("custom value"),"Independent chain state must remain accessible");
        require(control.isEnabled()&&link.getButtonText()=="Custom"&&std::abs(h.s.settings.detail[i].value-.25f)<.001f,"Unlink should start at current Morph");
        control.keyPressed(KeyPress(KeyPress::upKey));
        require(std::abs(h.s.settings.detail[i].value-.26f)<.001f,"Rotary keyboard input failed");
        control.setValue(83,sendNotificationSync);
        require(std::abs(h.s.settings.detail[i].value-.83f)<.001f&&h.s.settings.morph==.25f,"Custom rotary must only edit its own dimension");
        dial.setValue(40,sendNotificationSync);
        require(control.getValue()==83,"Custom control drifted with main Morph");
        click(*e,linkId(i));
        require(!control.isEnabled()&&control.getValue()==40&&h.s.settings.detail[i].linked,"Relink must restore Morph following");
        dial.setValue(25,sendNotificationSync);
    }
    require(!find(*e,"advanced")&&!find(*e,"blend-detail-panel"),"Main window must not have a drawer");
    for(double scale:{.75,1.,1.5,1.75}){
        e->setSize(roundToInt(900*scale),roundToInt(908*scale));
        auto k=bounds("piano"),c=bounds("result-wave"),perf=bounds("performance-strip");std::array<Rectangle<int>,7> groups;
        require(e->getLocalBounds().contains(perf)&&!perf.intersects(k)&&!perf.intersects(c),"Performance strip clips or overlaps");
        for(size_t j=0;j<direct.size();++j){
            int i=direct[j];auto g=bounds(groupId(i));groups[j]=g;
            const auto icon=bounds(linkId(i));
            require(g.contains(icon)&&icon.getWidth()>=roundToInt(32*scale)&&icon.getHeight()>=roundToInt(23*scale),"Chain toggle hit target clipped or undersized");
            require(e->getLocalBounds().contains(g)&&!g.intersects(c)&&!g.intersects(k)&&!g.intersects(perf),"Direct control overlaps result, keyboard or performance");
            require(g.getY()>c.getBottom()&&g.getBottom()<perf.getY(),"Blend control is outside the dedicated rotary bank");
            if(j!=0)require(g.getY()==groups[0].getY(),"All seven controls must share one row");
            for(size_t prev=0;prev<j;++prev)require(!g.intersects(groups[prev]),"Direct blend controls overlap each other");
        }
        require(as<Button>(*e,"source-edit-0").isEnabled(),"Performance controls blocked main instrument");
        p.setContact(0,60,.75f);require(h.played.back().on,"Performance strip blocked MIDI");p.release();require(!h.played.back().on,"MIDI release");
    }e->setSize(900,908);
    click(*e,"source-edit-0");require(!as<Component>(*e,"performance-strip").isEnabled()&&!as<Button>(*e,"link-0").isEnabled(),"Modal source edit must suspend front controls");
    click(*e,"dialog-close");require(as<Component>(*e,"performance-strip").isEnabled(),"Performance strip remained blocked");
    click(*e,"link-0");as<Slider>(*e,"dimension-0").setValue(83,sendNotificationSync);require(!h.s.settings.detail[0].linked&&std::abs(h.s.settings.detail[0].value-.83f)<.001f&&h.s.settings.detail[1].linked,"Independent blend");
    auto& slide=as<Slider>(*e,"velocity-sensitivity");
    require(dynamic_cast<ui::NumberField*>(&slide)!=nullptr,"Performance field must allow direct entry without a miniature fader");
    click(*e,"mod-source-1");require(h.s.settings.modulation.source==mi::ModSource::time&&as<Slider>(*e,"mod-time").isVisible()&&as<Slider>(*e,"dimension-1").isVisible()&&!as<Slider>(*e,"dimension-1").isEnabled()&&as<Slider>(*e,"dimension-0").isVisible()&&as<Slider>(*e,"dimension-0").isEnabled()&&!as<Slider>(*e,"dimension-4").isEnabled(),"Time mapping vs individually unlinked blend");
    require(!dial.isEnabled()&&as<Label>(*e,"morph-dial-label").getText()=="Morph"&&as<Label>(*e,"morph-driver").getText()=="Time"&&
            as<Label>(*e,"morph-a-value").getText()=="A"&&as<Label>(*e,"morph-b-value").getText()=="B",
            "Performance control must refresh the main instrument immediately, before the next timer tick");
    auto& time=as<Slider>(*e,"mod-time");time.setValue(2.5,sendNotificationSync);
    require(h.s.settings.modulation.seconds==2.5f&&as<Component>(*e,"mod-plot").isVisible(),"Time controls not bound");
    click(*e,"mod-source-2");
    require(h.s.settings.modulation.source==mi::ModSource::velocity&&!time.isVisible()&&as<Component>(*e,"mod-plot").isVisible(),"Velocity mode missing");
    click(*e,"mod-source-3");auto& low=as<Slider>(*e,"mod-lo-note");auto& high=as<Slider>(*e,"mod-hi-note");
    require(low.isVisible()&&high.isVisible()&&!time.isVisible(),"Note mapping controls missing");
    low.setValue(42,sendNotificationSync);high.setValue(76,sendNotificationSync);require(h.s.settings.modulation.lowNote==42&&h.s.settings.modulation.highNote==76,"Note mapping not bound");
    click(*e,"mod-source-0");require(dial.isEnabled()&&!as<Component>(*e,"mod-plot").isEnabled()&&!low.isVisible()&&!high.isVisible(),"Manual mode must restore the main Morph dial");
    click(*e,"mod-source-1");
    require(h.s.settings.polyHeadroom,"Headroom defaults on");click(*e,"poly-headroom-0");require(!h.s.settings.polyHeadroom,"Disable chord headroom");click(*e,"poly-headroom-1");require(h.s.settings.polyHeadroom,"Restore chord headroom");
    click(*e,"playback-1");require(h.s.settings.playback==mi::Playback::oneShot&&!as<Slider>(*e,"sustain-loop-start").isVisible(),"One-shot playback missing");click(*e,"playback-2");require(as<Slider>(*e,"sustain-loop-end").isVisible(),"Loop end missing");as<Slider>(*e,"sustain-loop-start").setValue(20,sendNotificationSync);require(std::abs(h.s.settings.loopStart-.2f)<.001f,"Sustain region");
    as<Slider>(*e,"bend-range").setValue(12,sendNotificationSync);as<Slider>(*e,"velocity-sensitivity").setValue(42,sendNotificationSync);require(h.s.settings.bendSemitones==12&&std::abs(h.s.settings.velocitySensitivity-.42f)<.001f&&h.s.settings.modulation.source==mi::ModSource::time,"Pitch bend / velocity volume independent of morph modulation");
    if(cli.size()>1)shot(*e,File(cli[1]));require(!as<Slider>(*e,"morph").isEnabled(),"Manual dial must not misrepresent dynamic morph");click(*e,"export");
    as<Slider>(*e,"export-note").setValue(74,sendNotificationSync);as<Slider>(*e,"export-gate").setValue(2,sendNotificationSync);require(h.s.note==74&&h.s.gateSeconds==2,"Explicit export");
    click(*e,"dialog-close");
    // Host-driven change must round-trip to every digital selector and the independent trait value.
    const auto actor=h.s.settings;auto recall=mi::pack(actor);h.s.settings=mi::unpack(recall);click(*e,"free");
    require(as<Button>(*e,"poly-headroom-1").getToggleState()&&as<Button>(*e,"playback-2").getToggleState()
            &&as<Button>(*e,"mod-source-1").getToggleState()&&std::abs(as<Slider>(*e,"dimension-0").getValue()-83)<.001,
            "Restored host state failed to populate digital controls");
    if(cli.size()>0)shot(*e,File(cli[0]));
    auto& about=as<ui::InstrumentAbout>(*e,"instrument-about");
    about.setDisplayOptions(true,false);
    for(auto scale:{.75,1.,1.75}){
        e->setSize(roundToInt(900*scale),roundToInt(908*scale));auto held=h.played.size();
        p.setContact(0,60,.75f);auto state=mi::pack(h.s.settings);
        click(*e,"about-trigger");
        require(about.isVisible()&&!as<Button>(*e,"free").isEnabled()&&!as<Button>(*e,"about-trigger").isAccessible(),"About failed to suspend the deck");
        require(h.played.size()==held+2&&!h.played.back().on,"About left a UI note hanging");
        auto& control=as<Button>(*e,"free");auto point=e->getLocalPoint(&control,control.getLocalBounds().getCentre());
        auto* hit=e->getComponentAt(point);require(hit==&about||about.isParentOf(hit),"About allowed clicks through the overlay");
        if(cli.size()>5&&scale==1.)shot(*e,File(cli[5]));
        if(cli.size()>6&&scale==.75)shot(*e,File(cli[6]));
        about.keyPressed(KeyPress(KeyPress::escapeKey));
        require(!about.isVisible()&&as<Button>(*e,"about-trigger").isEnabled()&&as<Button>(*e,"about-trigger").isAccessible(),"About did not release its input shield");
        require(mi::pack(h.s.settings)==state,"Opening About changed audio parameters");
    }
    if(cli.size()>3){e->setSize(675,681);shot(*e,File(cli[3]));}
    if(cli.size()>4){e->setSize(1575,1589);shot(*e,File(cli[4]));}
}
// Optional captures use the actual instrument source-analysis/render worker,
// never the geometry fixture. No source audio, external paths or images ship.
void captureRealSources(const File& a,const File& b,const File& output){
    require(a.existsAsFile()&&b.existsAsFile(),"Capture source missing");
    require(output.createDirectory().wasOk(),"Capture destination unavailable");
    mi::InstrumentProcessor host;host.prepareToPlay(48000,256);
    host.openSource(0,a);host.openSource(1,b);
    auto s=host.readUI().settings;s.modulation.source=mi::ModSource::note;
    s.modulation.lowNote=36;s.modulation.highNote=84;s.playback=mi::Playback::sustainLoop;
    s.bendSemitones=12;s.velocitySensitivity=.44f;
    const std::array<float,7> traits{.87f,.67f,.73f,.27f,.33f,.31f,.34f};
    for(size_t i=0;i<traits.size();++i)s.detail[i]={false,traits[i]};
    host.changeSettings(s);
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
    for(;;){
        auto u=host.readUI();
        if(u.ready&&!u.previewDirty&&u.result.valid&&u.sources[0].valid&&u.sources[1].valid)break;
        require(std::chrono::steady_clock::now()<deadline,"Timed out waiting for real C waveform");
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    std::unique_ptr<AudioProcessorEditor> editor(host.createEditor());editor->setVisible(true);
    auto& about=as<ui::InstrumentAbout>(*editor,"instrument-about");about.setDisplayOptions(true,false);
    for(auto scale:{.75,1.,1.75}){
        auto suffix=String(roundToInt(100*scale));editor->setSize(roundToInt(900*scale),roundToInt(908*scale));
        shot(*editor,output.getChildFile("morph-precision-deck-"+suffix+".png"),scale==1?2.f:1.f);
        click(*editor,"about-trigger");
        shot(*editor,output.getChildFile("morph-about-"+suffix+".png"),scale==1?2.f:1.f);
        about.keyPressed(KeyPress(KeyPress::escapeKey));
    }
}

#include "instrument-preset-browser-checks.h"
#include "instrument-dialog-polish-checks.h"
}
int main(int argc,char** argv){try{ScopedJuceInitialiser_GUI gui;nativeAutomationGestures();morphOpticsChecks();envelopeDragOwnership();StringArray paths;for(int i=1;i<argc;++i)paths.add(String::fromUTF8(argv[i]));if(paths.size()==2&&paths[0]=="--dialog-shots"){checkDialogPresentation(File(paths[1]));return 0;}if(paths.isEmpty())checkDialogPresentation();if(paths.size()>=1&&paths[0]=="--preset-browser"){presetUiChecks(paths.size()>1?File(paths[1]):File{});return 0;} PresetUiScratch isolation;if(paths.size()==4&&paths[0]=="--capture-sources")captureRealSources(File(paths[1]),File(paths[2]),File(paths[3]));else {exercise(paths);if(paths.isEmpty())presetUiChecks();}std::cout<<"Instrument editor: control wiring, geometry, MIDI lifecycle and envelope checks passed.\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
