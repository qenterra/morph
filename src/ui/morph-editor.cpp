#include "surface.h"
#include "about-panel.h"
#include <vector>
#if JUCE_MAC
#include <objc/message.h>
#include <objc/runtime.h>
#endif

namespace morphui {
using Phase=MorphProcessor::Phase;
using art::Glyph;

namespace {
const String openMask="*.wav;*.wave;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.wv";

String direction(int i){return i?tr8("B → A"):tr8("A → B");}
String spokenDirection(int i){return i?"B to A":"A to B";}
String sourceLetter(int i){return i?"B":"A";}
String duration(double sec){
    if(sec<60.)return String(sec,sec<10.?2:1)+" s";
    const auto seconds=int(sec);
    return String(seconds/60)+":"+(seconds%60<10?"0":"")+String(seconds%60);
}
bool systemDisplayOption(const char* key){
#if JUCE_MAC
    const auto workspaceClass=objc_getClass("NSWorkspace");
    if(workspaceClass==nullptr)return false;
    const auto shared=reinterpret_cast<id (*)(id,SEL)>(objc_msgSend);
    const auto workspace=shared(reinterpret_cast<id>(workspaceClass),sel_registerName("sharedWorkspace"));
    const auto selector=sel_registerName(key);
    if(workspace==nullptr||!class_respondsToSelector(object_getClass(workspace),selector))return false;
    const auto query=reinterpret_cast<BOOL (*)(id,SEL)>(objc_msgSend);
    return query(workspace,selector)!=0;
#else
    (void)key;return false;
#endif
}

}

class Strip final : public Component {
public:
    const bool input;
    const int side;
    String headline,detail,dragHint;
    bool warning=false;
    Wave wave;
    KeyButton play,primary,clear;

    Strip(bool in,int index):input(in),side(index),wave(in),
        play("Play",String(in?"source-play-":"result-play-")+String(index),
             in?"Play source "+sourceLetter(index):"Play "+spokenDirection(index),
             in?"Preview the original.":"Preview this result.",KeyButton::Kind::action,Glyph::play),
        primary(in?"Load":"Save WAV",String(in?"load-":"export-")+String(index),
                in?"Load or relink source "+sourceLetter(index):"Save "+spokenDirection(index)+" as WAV",
                in?"Choose a local audio file.":"Save this WAV. The Output knob only affects preview.",in?KeyButton::Kind::action:KeyButton::Kind::primary,
                in?Glyph::folder:Glyph::download),
        clear("Clear","clear-"+String(index),"Clear source "+sourceLetter(index),"Clear this slot without deleting the file.",KeyButton::Kind::quiet,Glyph::clear){
        setName(in?"Source "+sourceLetter(index):spokenDirection(index)+" result");setTitle(getName());
        wave.setTitle(in?"Browse source "+sourceLetter(index):spokenDirection(index)+" result waveform");wave.setName(wave.getTitle());
        wave.setComponentID(String(in?"source-wave-":"result-wave-")+String(index));
        wave.setTooltip(in?"Drop a file here or press Enter to browse."
                          :"Drag the waveform out, or use Save WAV.");
        for(auto* c:std::initializer_list<Component*>{&wave,&play,&primary})addAndMakeVisible(c);
        if(input)addAndMakeVisible(clear);
    }
    void resized() override{
        const bool compact=getHeight()<174;
        auto r=getLocalBounds().reduced(12,compact?3:5);
        r.removeFromTop(compact?41:44);
        auto actions=r.removeFromBottom(31);
        r.removeFromBottom(compact?3:5);
        wave.setBounds(r);
        play.setBounds(actions.removeFromLeft(input?58:64));
        if(input){
            clear.setBounds(actions.removeFromRight(50));
            actions.removeFromRight(4);
            primary.setBounds(actions.removeFromRight(82));
        }else primary.setBounds(actions.removeFromRight(103));
    }
    void paint(Graphics& g) override{
        auto title=getLocalBounds().reduced(14,4).removeFromTop(25);
        if(input){
            words(g,sourceLetter(side),title.removeFromLeft(28),17.f,ink::text,true);
            words(g,headline.isNotEmpty()?headline:"No sample",title,15.f,ink::text,true);
        }else words(g,direction(side),title,22.f,ink::text,true);
        words(g,detail,{14,getHeight()<174?27:30,getWidth()-28,16},12.f,warning?ink::warning:ink::sub);
        if(!input&&dragHint.isNotEmpty()){
            const int x=play.getRight()+8, y=play.getY();
            if(wave.dragReady)art::drawGlyph(g,Glyph::drag,{float(x),float(y+8),15.f,15.f},ink::text);
            const int textX=x+(wave.dragReady?18:0);
            words(g,dragHint,{textX,y,jmax(0,primary.getX()-textX-6),play.getHeight()},12.5f,
                  wave.dragReady?ink::text:ink::sub);
        }
    }
};

class Editor final : public AudioProcessorEditor, public FileDragAndDropTarget,private Timer {
public:
    explicit Editor(MorphProcessor& proc):AudioProcessorEditor(proc),processor(proc),
        srcA(true,0),srcB(true,1),resA(false,0),resB(false,1),
        stretch("Stretch","stretch","Stretch the guide","Stretch or shorten the guide to fit.",KeyButton::Kind::segment),
        loop("Loop","loop","Loop the guide","Repeat a short guide or trim a long one to fit.",KeyButton::Kind::segment),
        morphDial(DialRole::morph),outDial(DialRole::output),tip(this,650){
        setName(tr8("QenTerra — Morph"));setOpaque(true);setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        for(auto* c:std::initializer_list<Component*>{&srcA,&srcB,&stretch,&loop,&morphDial,&outDial,&resA,&resB,&aboutButton})addAndMakeVisible(c);
        for(int i=0;i<2;++i){
            auto& s=source(i); auto& r=result(i);
            s.primary.onClick=s.wave.onClick=[this,i]{browse(i);};
            s.clear.onClick=[this,i]{localError={};processor.clearSource(i);refresh();};
            s.play.onClick=[this,i]{preview(i);};
            r.play.onClick=[this,i]{preview(2+i);};
            r.primary.onClick=[this,i]{save(i,processor.snapshot().results[i]);};
            r.wave.startDrag=[this,i](const auto& token){
                const auto f=processor.acquireDragFile(i,token);
                if(f==File()){err("This result is updating. Drag it when it's ready.");return;}
                if(!DragAndDropContainer::performExternalDragDropOfFiles({f.getFullPathName()},false,&result(i).wave))
                    err("Couldn't start the drag. Use Save WAV instead.");
            };
        }
        stretch.onClick=[this]{processor.setTiming(morph::Timing::stretch);refresh();};
        loop.onClick=[this]{processor.setTiming(morph::Timing::loop);refresh();};
        morphDial.hostGesture=[this](bool b){processor.gesture("morph",b);};
        outDial.hostGesture=[this](bool b){processor.gesture("output",b);};
        morphDial.onValueChange=[this]{processor.setMorphPercent(float(morphDial.getValue()));repaint(middle);};
        outDial.onValueChange=[this]{processor.setOutputDb(float(outDial.getValue()));repaint(middle);};
        tip.setColour(TooltipWindow::backgroundColourId,ink::raised);
        tip.setColour(TooltipWindow::textColourId,ink::text);
        tip.setColour(TooltipWindow::outlineColourId,ink::line);
        status.setName("Status");status.setTitle("Morph status");status.setComponentID("status");
        status.setFont(font(12.5f));status.setJustificationType(Justification::centredLeft);status.setBorderSize({0,0,0,0});
        addAndMakeVisible(status);
        addChildComponent(aboutPanel);
        aboutButton.onClick=[this]{openAbout();};
        aboutPanel.onDismiss=[this]{closeAbout();};
        aboutPanel.onDismissed=[this]{finishClosingAbout();};
        processor.enableDragPreparation(true);
        setResizable(true,true);setResizeLimits(720,520,1480,1000);setSize(900,600);
        readDisplayOptions();refresh();startTimerHz(15);
    }
    ~Editor() override{
        stopTimer();chooser.reset();processor.enableDragPreparation(false);
    }
    void paint(Graphics& g) override{
        paintCabinetBacking(g);
        if(const auto& decal=skin::image(skin::Part::badge);decal.isValid()){
            g.drawImageWithin(decal,margin+12,5,138,header-10,RectanglePlacement::xLeft|RectanglePlacement::yMid);
        }else{
            words(g,"QenTerra",{margin+12,4,126,16},11.5f,ink::sub,true,Justification::centred);
            words(g,"MORPH",{margin+12,17,126,header-20},25,ink::text,true,Justification::centred);
        }

        const int cy=middle.getCentreY();
        for(int x:controlSeams){
            g.setColour(ink::line.withAlpha(.41f));g.drawVerticalLine(x,float(cy-19),float(cy+21));
            g.setColour(Colours::white.withAlpha(.44f));g.drawVerticalLine(x+1,float(cy-19),float(cy+21));
        }
        words(g,"Guide",timingLabel,12.5f,ink::sub,true);
        words(g,"Morph",morphReadout.withHeight(17),12.5f,ink::sub,true);
        const auto mp=morphDial.getValue();
        words(g,String(mp,std::abs(mp-std::round(mp))<.04?0:1)+"%",morphReadout.withTrimmedTop(16),21.f,ink::text,true);
        words(g,"Output",outputReadout.withHeight(17),12.5f,ink::sub,true);
        const auto gain=std::abs(outDial.getValue())<.05?0.:outDial.getValue();
        const auto db=gain<=-72.?tr8("−∞ dB"):(gain>0?"+":"")+String(gain,1)+" dB";
        words(g,db,outputReadout.withTrimmedTop(16),17.f,ink::text,true);
        const int fy=getHeight()-footer;

        skin::draw(g,hasError()?skin::Part::ledError:snapshot.phase==Phase::ready?skin::Part::ledReady:skin::Part::ledOff,
                   {float(margin)+8.f,float(fy+footer/2)-4.5f,9.f,9.f});
    }
    void resized() override{
        const int w=getWidth(),h=getHeight();
        margin=jlimit(15,26,w/39);header=h<560?49:62;footer=h<560?35:39;
        const bool compact=h<560;
        const int gap=compact?5:8,section=compact?5:12,gutter=12;
        const int width=w-2*margin;
        const int usable=h-header-footer-section-2*gap;
        const int center=compact?70:jlimit(72,88,usable/5);
        const int top=(usable-center)/2,bottom=usable-center-top;
        const int y=header+section;
        const int half=(width-gutter)/2,xB=margin+half+gutter;
        srcA.setBounds(margin,y,half,top);srcB.setBounds(xB,y,w-margin-xB,top);
        middle={margin,y+top+gap,width,center};
        resA.setBounds(margin,middle.getBottom()+gap,half,bottom);
        resB.setBounds(xB,middle.getBottom()+gap,w-margin-xB,bottom);

        auto controls=middle.reduced(12,0);
        const auto guide=controls.removeFromLeft(150);
        const auto output=controls.removeFromRight(124);
        const int groupGap=jlimit(15,30,controls.getWidth()/13);
        controls.removeFromLeft(groupGap);
        controls.removeFromRight(groupGap);
        controlSeams={guide.getRight()+groupGap/2,output.getX()-groupGap/2};
        const int cy=middle.getCentreY(),gx=guide.getX()+3;
        timingLabel={gx,cy-24,72,17};
        stretch.setBounds(gx,cy-4,73,30);loop.setBounds(gx+75,cy-4,59,30);
        constexpr int dia=54, readWidth=65;
        const int mx=controls.getCentreX()-(dia+8+readWidth)/2;
        morphDial.setBounds(mx,cy-dia/2,dia,dia);
        morphReadout={mx+dia+8,cy-23,readWidth,39};
        constexpr int od=46;
        outDial.setBounds(output.getX(),cy-od/2,od,od);
        outputReadout={outDial.getRight()+6,cy-23,72,39};
        status.setBounds(margin+23,h-footer+2,width-23,footer-4);
        aboutButton.setBounds(w-margin-79,(header-32)/2,70,32);
        aboutPanel.setBounds(getLocalBounds());
    }
    bool keyPressed(const KeyPress& key) override{
        if(aboutPanel.isVisible()&&key==KeyPress::escapeKey){closeAbout();return true;}
        return AudioProcessorEditor::keyPressed(key);
    }
    bool isInterestedInFileDrag(const StringArray& files) override{return !aboutPanel.isVisible()&&files.size()==1;}
    void fileDragEnter(const StringArray&,int x,int y) override{mark(target(x,y));}
    void fileDragMove(const StringArray&,int x,int y) override{mark(target(x,y));}
    void fileDragExit(const StringArray&) override{mark(-1);}
    void filesDropped(const StringArray& files,int x,int y) override{
        const auto i=target(x,y);mark(-1);
        if(!aboutPanel.isVisible()&&i>=0&&files.size()==1)load(i,File(files[0]));
    }

private:
    MorphProcessor& processor;
    MorphProcessor::Snapshot snapshot{};
    Strip srcA,srcB,resA,resB;
    KeyButton stretch,loop;
    KeyButton aboutButton{"About","about","About Morph","How Morph works, who made it, and which version you're using.",KeyButton::Kind::action};
    AboutPanel aboutPanel{String(JucePlugin_VersionString)};
    struct BehindAbout {Component::SafePointer<Component> child;bool enabled,accessible;};
    std::vector<BehindAbout> behindAbout;
    Dial morphDial,outDial;
    TooltipWindow tip;
    Label status;
    std::shared_ptr<FileChooser> chooser;
    Rectangle<int> middle,timingLabel,morphReadout,outputReadout;
    std::array<int,2> controlSeams{};
    int margin=22,header=62,footer=42;
    struct CabinetBacking {Image image;int header=0;};
    std::array<CabinetBacking,2> cabinetry;
    void paintCabinetBacking(Graphics& g){
        const auto bounds=getLocalBounds();
        const auto deviceScale=jlimit(1.f,2.f,g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto area=float(jmax(1,bounds.getWidth()*bounds.getHeight()));
        // At the largest Retina host size keep an inexpensive backing rather
        // than resampling the entire cabinet on every narrow playhead repaint.
        // Live text, controls and traces still paint at true device scale.
        const auto scale=jmin(deviceScale,std::sqrt(2600000.f/area));
        const int w=roundToInt(float(bounds.getWidth())*scale),h=roundToInt(float(bounds.getHeight())*scale);
        auto paintSkin=[&](Graphics& target){
            paintCabinet(target,bounds,header);
            skin::rail(target,middle);
        };
        if(w<=0||h<=0)return;
        auto& cache=cabinetry[deviceScale>=1.5f?1:0];
        if(!cache.image.isValid()||cache.image.getWidth()!=w||cache.image.getHeight()!=h||cache.header!=header){
            cache.image=Image(Image::RGB,w,h,false);cache.header=header;
            Graphics backing(cache.image);backing.addTransform(AffineTransform::scale(scale));
            paintSkin(backing);
        }
        g.drawImage(cache.image,bounds.toFloat(),RectanglePlacement::stretchToFit);
    }

    std::array<String,2> selectedNames{};
    String localError;
    double localUntil=0.,nextDisplayOptions=0.;
    std::array<double,2> readyCueEnds{};
    bool reduceMotion=false,highContrast=false,reduceTransparency=false;

    void openAbout(){
        if(aboutPanel.isVisible()||chooser)return;
        behindAbout.clear();
        // Keep modality local to this editor; no process-global modal manager
        // is allowed to block another instance or the host's own windows.
        for(auto* c:getChildren()){
            if(c==&aboutPanel)continue;
            behindAbout.push_back({Component::SafePointer<Component>(c),c->isEnabled(),c->isAccessible()});
            c->setEnabled(false);c->setAccessible(false);
        }
        mark(-1);aboutPanel.reveal();
    }
    void closeAbout(){aboutPanel.dismissAnimated();}
    void finishClosingAbout(){
        if(!aboutPanel.isVisible())return;
        aboutPanel.setVisible(false);
        for(auto& state:behindAbout)if(auto* child=state.child.getComponent()){
            child->setEnabled(state.enabled);child->setAccessible(state.accessible);
        }
        behindAbout.clear();refresh();aboutButton.grabKeyboardFocus();
    }
    Strip& source(int i){return i?srcB:srcA;}
    Strip& result(int i){return i?resB:resA;}
    int target(int x,int y) const{
        return srcA.getBounds().contains(x,y)?0:srcB.getBounds().contains(x,y)?1:-1;
    }
    void mark(int i){
        if(aboutPanel.isVisible())i=-1;
        for(int j=0;j<2;++j){
            auto& w=source(j).wave;
            if(w.hoverDrop!=(j==i)){w.hoverDrop=j==i;w.repaint();}
        }
    }
    bool hasError() const{
        return localError.isNotEmpty()||snapshot.phase==Phase::error||
               snapshot.sources[0].error.isNotEmpty()||snapshot.sources[1].error.isNotEmpty();
    }
    void readDisplayOptions(){
        nextDisplayOptions=Time::getMillisecondCounterHiRes()+1000.;
        reduceMotion=systemDisplayOption("accessibilityDisplayShouldReduceMotion");
        highContrast=systemDisplayOption("accessibilityDisplayShouldIncreaseContrast");
        reduceTransparency=systemDisplayOption("accessibilityDisplayShouldReduceTransparency");
        aboutPanel.setDisplayOptions(reduceMotion,reduceTransparency||highContrast);
        for(auto* key:{&stretch,&loop,&aboutButton})key->setReduceMotion(reduceMotion);
        for(int i=0;i<2;++i){
            auto& s=source(i); auto& r=result(i);
            for(auto* key:{&s.play,&s.primary,&s.clear,&r.play,&r.primary})key->setReduceMotion(reduceMotion);
        }
    }
    void timerCallback() override{
        if(Time::getMillisecondCounterHiRes()>=nextDisplayOptions)readDisplayOptions();
        refresh();
    }
    String statusText() const{
        if(localError.isNotEmpty())return localError;
        for(int i=0;i<2;++i)if(snapshot.sources[i].error.isNotEmpty())
            return "Source "+sourceLetter(i)+": "+snapshot.sources[i].error;
        if(snapshot.phase==Phase::error)return snapshot.status;
        if(snapshot.previewId>=0){
            if(snapshot.previewId<2)return "Playing source "+sourceLetter(snapshot.previewId);
            return "Playing "+direction(snapshot.previewId-2);
        }
        if(snapshot.phase==Phase::loading){
            const auto both=snapshot.sources[0].loading&&snapshot.sources[1].loading;
            return both?"Reading both samples...":snapshot.sources[0].loading?"Reading source A...":"Reading source B...";
        }
        if(snapshot.renderActive)
            return "Rendering both directions...";
        if(snapshot.phase==Phase::processing||snapshot.phase==Phase::stale)
            return "Waiting to render updated settings...";
        if(snapshot.exportStatus.isNotEmpty())return snapshot.exportStatus;
        for(int i=0;i<2;++i)if(snapshot.sources[i].warning.isNotEmpty())
            return "Source "+sourceLetter(i)+": "+snapshot.sources[i].warning;
        return snapshot.phase==Phase::empty?"Load a sample into A and another into B.":snapshot.status;
    }
    void updateStatus(){
        const auto text=statusText();
        if(status.getText()!=text){status.setText(text,dontSendNotification);status.setTooltip(text);}
        const auto colour=hasError()?Colour(0xff702e22):Colour(0xff403c3d);
        if(status.findColour(Label::textColourId)!=colour)status.setColour(Label::textColourId,colour);
    }
    void err(const String& text){
        localError=text;localUntil=Time::getMillisecondCounterHiRes()+10000.;
        updateStatus();repaint();
    }
    void load(int i,const File& f){localError={};selectedNames[size_t(i)]=f.getFileName();processor.loadSource(i,f);refresh();}
    void preview(int i){
        const auto now=processor.snapshot();
        if(now.audition==i)processor.stopAudition();else processor.audition(i);
        refresh();
    }
    void refresh(){
        const auto prev=snapshot;
        snapshot=processor.snapshot();
        auto& v=snapshot;
        const auto now=Time::getMillisecondCounterHiRes();
        const bool expired=localError.isNotEmpty()&&now>localUntil;
        if(expired)localError={};
        const bool changed=expired||prev.phase!=v.phase||prev.status!=v.status||
            prev.exportStatus!=v.exportStatus||prev.timing!=v.timing||prev.audition!=v.audition||
            prev.exporting!=v.exporting||prev.canExport!=v.canExport||prev.dragReady!=v.dragReady||
            prev.dragError!=v.dragError||prev.outputDb!=v.outputDb||prev.morphPercent!=v.morphPercent||
            prev.renderActive!=v.renderActive;
        stretch.selected(v.timing==morph::Timing::stretch);loop.selected(v.timing==morph::Timing::loop);
        morphDial.setValue(v.morphPercent,dontSendNotification);outDial.setValue(v.outputDb,dontSendNotification);
        const bool ready=v.phase==Phase::ready;
        const bool exposed=isShowing()&&!aboutPanel.isVisible();
        const bool animatePilot=exposed&&!reduceMotion&&!highContrast&&!reduceTransparency;
        bool cueActive=false;
        for(int i=0;i<2;++i){
            auto& s=source(i);auto& r=result(i);const auto& f=v.sources[i];
            const bool loaded=bool(f.wave);
            const auto old=s.detail+s.headline+s.wave.empty+r.detail+r.dragHint+r.wave.empty;
            const auto oldWave=s.wave.data;const auto oldResult=r.wave.data;
            auto& candidate=selectedNames[size_t(i)];
            if(!f.loading)candidate.clear();
            s.headline=f.loading&&candidate.isNotEmpty()?candidate:f.filename;
            if(f.loading&&s.headline.isEmpty())s.headline="Source "+sourceLetter(i);
            s.detail=f.loading?(loaded?"Reading replacement...":String()):loaded?duration(f.seconds)+tr8("  ·  ")+String(f.sourceRate/1000.,f.sourceRate%1000?1:0)+" kHz"+tr8("  ·  ")
                            +(f.sourceChannels==1?"Mono":"Stereo")+tr8("  ·  ")+f.format
                           :f.missing?"File missing":String();
            s.warning=f.missing||f.error.isNotEmpty();s.wave.missing=f.missing;s.wave.data=f.wave;
            s.wave.empty=f.missing?"Click to find the missing file":f.loading?"Reading file...":"Drop a file or click to choose one";
            s.primary.setButtonText(f.missing?"Relink":loaded?"Replace":"Load");
            s.clear.setEnabled(loaded||f.missing||f.loading);
            const bool sourcePlaying=v.audition==i;
            s.play.setEnabled(loaded||sourcePlaying);s.play.setButtonText(sourcePlaying?"Stop":"Play");
            s.play.setTitle((sourcePlaying?String("Stop source "):String("Play source "))+sourceLetter(i));
            s.play.setTooltip(sourcePlaying?"Stop this preview.":loaded?"Preview the original.":"Load this source first.");
            s.setDescription("Source "+sourceLetter(i)+". "+s.headline+". "+s.detail+(f.error.isNotEmpty()?". "+f.error:""));
            s.wave.setTooltip(loaded?f.filename+tr8(" — click or drop to replace."):"Drop a file or click to choose one.");

            r.wave.data=v.results[i];r.wave.stale=!ready;r.wave.dragReady=ready&&v.dragReady[i];
            r.wave.setMouseCursor(r.wave.dragReady?MouseCursor::DraggingHandCursor:MouseCursor::NormalCursor);
            r.warning=v.phase==Phase::error;
            const auto role=sourceLetter(i)+" shaped by "+sourceLetter(1-i);
            r.detail=v.renderActive?(r.wave.data?"Previous waveform":role):
                ready&&r.wave.data?duration(double(r.wave.data->frames)/morph::rate)+tr8("  ·  ")+role
                :r.wave.data&&v.phase==Phase::stale?"Updating result":v.phase==Phase::error?"No current result":role;
            r.wave.empty=v.renderActive?"Rendering...":
                v.phase==Phase::processing?"Queued":v.phase==Phase::error?"No current result":"No result yet";
            r.dragHint=r.wave.dragReady?"Drag waveform":ready&&r.wave.data?
                (v.dragError.isNotEmpty()?"Use Save WAV":"Preparing WAV..."):String();
            r.wave.setDescription(r.detail+(r.dragHint.isNotEmpty()?". "+r.dragHint+".":""));
            r.wave.setTooltip(r.wave.dragReady?"Drag this WAV into a track or folder.":r.dragHint.isNotEmpty()?r.dragHint:"Drag is available when the WAV is ready.");
            r.primary.setTooltip(!r.wave.data?"Load both sources to save this result."
                :!ready?"This result is still rendering."
                :v.exporting?"Wait for the current export.":"Save "+spokenDirection(i)+" as WAV.");
            r.primary.setEnabled(ready&&v.canExport&&!v.exporting&&bool(r.wave.data));
            const bool resultPlaying=v.audition==2+i;
            r.play.setEnabled((ready&&bool(r.wave.data))||resultPlaying);
            r.play.setButtonText(resultPlaying?"Stop":"Play");
            r.play.setTitle((resultPlaying?String("Stop "):String("Play "))+spokenDirection(i));
            r.play.setTooltip(resultPlaying?"Stop this preview.":!r.wave.data?"Load both sources first.":!ready?"This result is still rendering.":"Preview this result.");
            s.wave.setActivity(f.loading?Wave::Activity::reading:Wave::Activity::none,now,animatePilot);
            r.wave.setActivity(v.renderActive?Wave::Activity::rendering:Wave::Activity::none,
                               now,animatePilot);
            s.wave.setPlayback(v.previewId==i?v.previewProgress:-1.,reduceMotion,highContrast,reduceTransparency,exposed);
            r.wave.setPlayback(v.previewId==i+2?v.previewProgress:-1.,reduceMotion,highContrast,reduceTransparency,exposed);
            if(ready&&v.results[i]&&oldResult!=v.results[i]&&!reduceMotion&&!highContrast)readyCueEnds[i]=now+170.;
            if(!ready||reduceMotion||highContrast)readyCueEnds[i]=0.;
            const auto fade=jlimit(0.f,1.f,float((readyCueEnds[i]-now)/170.));
            r.wave.setRenderCue(fade*fade);
            cueActive|=fade>0.f;
            if(old!=s.detail+s.headline+s.wave.empty+r.detail+r.dragHint+r.wave.empty||changed||
               oldWave!=s.wave.data||oldResult!=r.wave.data||prev.sources[i].error!=f.error||prev.sources[i].warning!=f.warning){
                s.repaint();r.repaint();
            }
        }
        if(changed||prev.sources[0].error!=v.sources[0].error||prev.sources[1].error!=v.sources[1].error)repaint();
        const auto rate=((v.previewId>=0&&!reduceMotion)||cueActive)&&exposed?30:
            (v.renderActive||v.sources[0].loading||v.sources[1].loading)&&animatePilot?20:15;
        if(getTimerInterval()>0&&getTimerInterval()!=1000/rate)startTimerHz(rate);
        updateStatus();
    }
    void browse(int i){
        if(chooser)return;
        const auto path=processor.snapshot().sources[i].path;
        chooser=std::make_shared<FileChooser>("Choose source "+sourceLetter(i),path.isEmpty()?File():File(path),openMask,true,false,this);
        Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,[safe,i](const FileChooser& fc){
            if(safe==nullptr)return;
            const auto f=fc.getResult();auto keep=std::move(safe->chooser);if(f!=File())safe->load(i,f);
        });
    }
    void save(int i,std::shared_ptr<const MorphProcessor::Wave> token){
        if(chooser)return;
        const auto v=processor.snapshot();
        if(!token||!v.canExport||v.results[i]!=token){err("This result is updating. Save it when it's ready.");return;}
        const String extension=".wav";
        auto initial=File::getSpecialLocation(File::userDocumentsDirectory).getChildFile(processor.suggestedFilename(i));
        chooser=std::make_shared<FileChooser>("Save "+spokenDirection(i)+" as WAV",initial,"*"+extension,true,false,this);
        Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::saveMode|FileBrowserComponent::canSelectFiles|FileBrowserComponent::warnAboutOverwriting,
             [safe,i,extension,token](const FileChooser& fc){
            if(safe==nullptr)return;
            auto f=fc.getResult();auto keep=std::move(safe->chooser);if(f==File())return;
            const auto now=safe->processor.snapshot();
            if(!now.canExport||now.results[i]!=token){safe->err("This result is updating. Save it when it's ready.");return;}
            bool overwriteAuthorized=f.existsAsFile();
            if(f.getFileExtension().isEmpty()){f=f.withFileExtension(extension);overwriteAuthorized=false;}
            if(!f.hasFileExtension(extension)){safe->err("Use .wav at the end of the filename.");return;}
            if(!safe->processor.exportResult(i,f,overwriteAuthorized,token))safe->err("Couldn't start saving. Check the filename and try again.");
            safe->refresh();
        });
    }
};
}
juce::AudioProcessorEditor* makeMorphEditor(MorphProcessor& p){return new morphui::Editor(p);}
