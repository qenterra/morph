#pragma once
#include "../engine/morph-processor.h"
#include "tactile-art.h"
#include "crt-optics.h"
#include "hardware-surface.h"
#include "blender-skin.h"
#include <cmath>

namespace morphui {
using namespace juce;
inline String tr8(const char* x) { return String::fromUTF8(x); }
namespace ink {
// Morph's warm instrument panel; controls and dark signal wells have separate roles.
inline const Colour shell(0xffd8d5cc), face(0xffe2ded4), raised(0xffeeeae1), well(0xff262329),
    line(0xff8a8386), softLine(0xffbcb6af), text(0xff302e31), sub(0xff5b5658),
    dim(0xff635e61), mute(0xff746d70), accent(0xff716080), activeFace(0xffd9cedd),
    warning(0xff853c2e), scopeLine(0xff686168), scopeShadow(0xff17161a),
    scopeLabel(0xffbeb4c1), sourceTrace(0xffd1c9b9), phosphor(0xffc7b4ca),
    scopeHover(0xffe8dded);
}
inline Font font(float px, bool bold=false) { return Font(FontOptions(px, bold?Font::bold:Font::plain)); }
inline void words(Graphics& g, String s, Rectangle<int> r, float px=13, Colour c=ink::text, bool bold=false, Justification j=Justification::centredLeft) {
    g.setColour(c); g.setFont(font(px,bold)); g.drawText(s,r,j,true);
}
inline void rule(Graphics& g,int x,int y,int w){
    if(w<=0)return;
    g.setColour(Colours::white.withAlpha(.42f));g.drawHorizontalLine(y+1,float(x),float(x+w));
    g.setColour(ink::line.withAlpha(.52f));g.drawHorizontalLine(y,float(x),float(x+w));
}
inline void finish(Graphics& g,Rectangle<float> r,Colour top,Colour bottom,float radius){
    auto ramp=ColourGradient(top,r.getX(),r.getY(),bottom,r.getX()+jmin(16.f,r.getWidth()*.30f),r.getBottom(),false);
    g.setGradientFill(ramp);g.fillRoundedRectangle(r,radius);
}
inline void paintCabinet(Graphics& g,Rectangle<int> area,int header){
    Graphics::ScopedSaveState cabinetState(g);
    skin::cabinet(g,area,header<60);
}

inline void focus(Component& c, Graphics& g, float radius=5.f) {
    if(c.hasKeyboardFocus(false)){
        const auto r=c.getLocalBounds().toFloat().reduced(1.25f);
        g.setColour(c.getComponentID().endsWith("-wave")?ink::scopeHover:ink::text);g.drawRoundedRectangle(r,radius,1.7f);
    }
}
struct KeyButton final:TextButton, private Timer {
    enum class Kind{quiet,action,primary,segment}; Kind kind; bool active=false;
    art::Glyph glyph=art::Glyph::none;
    KeyButton(String text,String id,String a11y,String tip,Kind k=Kind::quiet,art::Glyph mark=art::Glyph::none)
        :TextButton(text),kind(k),glyph(mark){
        setComponentID(id);setTitle(a11y);setName(a11y);setTooltip(tip);setWantsKeyboardFocus(true);setMouseClickGrabsKeyboardFocus(true);
        setRepaintsOnMouseActivity(true);
        if(k==Kind::segment)setToggleable(true);
    }
    void selected(bool v){if(active!=v){active=v;setToggleState(v,dontSendNotification);repaint();}}
    void focusGained(FocusChangeType) override{repaint();} void focusLost(FocusChangeType) override{repaint();}
    void setReduceMotion(bool reduce){
        if(reduceMotion==reduce)return;
        reduceMotion=reduce;
        syncTravel();repaint();
    }
    void buttonStateChanged() override {syncTravel();}
    void enablementChanged() override {TextButton::enablementChanged();syncTravel();}
    void visibilityChanged() override {TextButton::visibilityChanged();if(!isVisible())syncTravel();}
    void paintButton(Graphics& g,bool over,bool down) override {
        const auto downNow=isEnabled()&&down;
        const auto depth=reduceMotion?(downNow?1.f:0.f):travel.depthAt(Time::getMillisecondCounterHiRes());
        const auto finish=!isEnabled()?skin::Finish::disabled:
                              active?skin::Finish::selected:skin::Finish::normal;
        skin::drawCap(g,getLocalBounds(),cap(),finish,depth);
        // Only non-material UI affordances are painted here. The label, icon
        // and latch lamp are part of the photographed cap in every pose.
        if(over&&isEnabled()&&!downNow){
            g.setColour(Colours::white.withAlpha(.35f));
            g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(3.2f),4.5f,.85f);
        }
        focus(*this,g);
    }
private:
    skin::Cap cap() const {
        using C=skin::Cap;
        const auto& text=getButtonText();
        if(text=="Play"||text=="Stop"){
            const bool result=getComponentID().startsWith("result-");
            return text=="Play"?(result?C::playResult:C::playSource):(result?C::stopResult:C::stopSource);
        }
        if(text=="Load")return C::load;
        if(text=="Replace")return C::replace;
        if(text=="Relink")return C::relink;
        if(text=="Clear")return C::clear;
        if(text=="Save WAV")return C::save;
        if(text=="Stretch")return C::stretch;
        if(text=="Loop")return C::loop;
        if(text=="Close")return C::close;
        jassert(text=="About");
        return C::about;
    }
    hardware::KeyTravel travel;
    bool reduceMotion=false;
    void syncTravel(){
        const auto now=Time::getMillisecondCounterHiRes();
        travel.aim(isEnabled()&&isDown()?1.f:0.f,now,reduceMotion||!isVisible()||!isEnabled());
        if(travel.moving(now)){if(!isTimerRunning())startTimerHz(60);}else stopTimer();
    }
    void timerCallback() override {
        repaint();
        if(!travel.moving(Time::getMillisecondCounterHiRes()))stopTimer();
    }

};
enum class DialRole { morph, output };
class Dial final:public Slider {
    float resetValue; bool armed=false; int lastY=0; double carry=0;
    float angle() {return float(jmap(valueToProportionOfLength(getValue()),0.,1.,-2.37,2.37));}
public:
    const DialRole role; std::function<void(bool)> hostGesture;
    explicit Dial(DialRole dialRole):resetValue(dialRole==DialRole::morph?50.f:0.f),role(dialRole){
        const bool morph=role==DialRole::morph;
        setSliderStyle(RotaryVerticalDrag);setTextBoxStyle(NoTextBox,false,0,0);
        setRange(morph?0.:-72.,morph?100.:6.,.1);setValue(resetValue,dontSendNotification);
        setWantsKeyboardFocus(true);setMouseClickGrabsKeyboardFocus(true);setRepaintsOnMouseActivity(true);
        setComponentID(morph?"morph":"output");setName(morph?"Morph amount":"Output level");setTitle(getName());
        setTooltip(morph?"Blend in the other sample's character. Shift-drag to fine-tune; double-click to reset."
            :"Set preview level without changing WAV exports. Double-click for 0 dB.");
        setDescription(getTooltip());
        onDragStart=[this]{if(hostGesture)hostGesture(true);};
        onDragEnd=[this]{if(hostGesture)hostGesture(false);};
        textFromValueFunction=[morph](double v){if(morph)return String(v,1)+"%";return v<=-72?tr8("−∞ dB"):String(v,1)+" dB";};
    }
    void mouseDown(const MouseEvent& e) override {if(!e.mods.isLeftButtonDown())return;grabKeyboardFocus();armed=e.getNumberOfClicks()<2;lastY=e.getScreenY();carry=getValue();if(armed&&hostGesture)hostGesture(true);repaint();}
    void mouseDrag(const MouseEvent& e) override {if(!armed)return;const int now=e.getScreenY();const int dy=lastY-now;lastY=now;if(dy!=0){carry=jlimit(getMinimum(),getMaximum(),carry+dy*(getMaximum()-getMinimum())/(e.mods.isShiftDown()?1550.:185.));setValue(carry,sendNotificationSync);}}
    void mouseUp(const MouseEvent&) override{if(armed&&hostGesture)hostGesture(false);armed=false;repaint();}
    void mouseDoubleClick(const MouseEvent&) override{change(resetValue);}
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& w) override{if(w.deltaY!=0)change(getValue()+(w.deltaY>0?1:-1)*(role==DialRole::output?.5:1.));}
    void change(double v){if(hostGesture)hostGesture(true);setValue(v,sendNotificationSync);if(hostGesture)hostGesture(false);}
    bool keyPressed(const KeyPress& k)override{const int c=k.getKeyCode();if(c==KeyPress::homeKey){change(resetValue);return true;}if(c==KeyPress::upKey||c==KeyPress::rightKey||c==KeyPress::downKey||c==KeyPress::leftKey){change(getValue()+(c==KeyPress::upKey||c==KeyPress::rightKey?1.:-1.)*(k.getModifiers().isShiftDown()?.1:role==DialRole::output?.5:1.));return true;}return Slider::keyPressed(k);}
    void focusGained(FocusChangeType)override{repaint();}void focusLost(FocusChangeType)override{repaint();}
    void paint(Graphics& g)override{
        const bool main=role==DialRole::morph;
        const auto bounds=getLocalBounds().toFloat().reduced(main?3.5f:4.f);
        const auto centre=bounds.getCentre();
        const float radius=jmin(bounds.getWidth(),bounds.getHeight())*.465f;
        const float ang=angle(), start=-2.37f, end=2.37f;
        auto at=[&](float a,float r){return Point<float>(centre.x+std::sin(a)*r,centre.y-std::cos(a)*r);};
        Path track;track.addCentredArc(centre.x,centre.y,radius*.98f,radius*.98f,0,start,end,true);
        g.setColour(Colours::white.withAlpha(.66f));g.strokePath(track,PathStrokeType(1.15f),AffineTransform::translation(0,.65f));
        g.setColour(ink::line);g.strokePath(track,PathStrokeType(.9f));
        const float origin=start;
        if(std::abs(origin-ang)>.001f){
            Path value;value.addCentredArc(centre.x,centre.y,radius*.98f,radius*.98f,0,jmin(origin,ang),jmax(origin,ang),true);
            g.setColour(ink::accent);g.strokePath(value,PathStrokeType(main?1.55f:1.26f,PathStrokeType::curved,PathStrokeType::rounded));
        }
        if(main){
            g.setColour(ink::dim);
            for(float tick:{start,end})g.drawLine(Line<float>(at(tick,radius*1.03f),at(tick,radius*1.14f)),.9f);
        }
        const auto size=radius*1.82f;
        // A genuine fixed-light pose: knurl, knob body and filled indicator
        // rotate together, while the collar, stage shadows and light stay put.
        skin::drawDial(g,Rectangle<float>(size,size).withCentre(centre),
                       main?skin::Part::morphDial:skin::Part::outputDial,
                       valueToProportionOfLength(getValue()),isEnabled()?1.f:.65f);
        focus(*this,g,7);
    }
};
class Wave final:public Button {
public:
    bool source,hoverDrop=false,stale=false,missing=false; String empty; std::shared_ptr<const MorphProcessor::Wave> data;
    bool dragReady=false,attempted=false;
    std::shared_ptr<const MorphProcessor::Wave> grabbed;
    std::function<void(const std::shared_ptr<const MorphProcessor::Wave>&)> startDrag;
    void mouseDown(const MouseEvent& e) override{
        if(source){Button::mouseDown(e);return;}
        attempted=false;grabbed=dragReady && e.mods.isLeftButtonDown()?data:nullptr;
    }
    void mouseDrag(const MouseEvent& e) override{
        if(source){Button::mouseDrag(e);return;}
        if(!attempted && grabbed && e.getDistanceFromDragStart()>=5 && startDrag){
            attempted=true;auto held=grabbed;startDrag(held);
        }
    }
    void mouseUp(const MouseEvent& e) override{
        if(source){Button::mouseUp(e);return;} grabbed.reset();attempted=false;
    }
    Wave(bool src):Button(src?"Browse source":"Result waveform"),source(src){setWantsKeyboardFocus(src);setInterceptsMouseClicks(true,false);setRepaintsOnMouseActivity(true);}
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        if(source)return Button::createAccessibilityHandler();
        return std::make_unique<AccessibilityHandler>(*this,AccessibilityRole::image);
    }
    void setPlayback(double position,bool reduceMotion,bool highContrast,bool reduceTransparency=false,bool exposed=true) {
        const double measured=position>=0.&&std::isfinite(position)?jlimit(0.,1.,position):-1.;
        progress=data&&!stale&&!reduceMotion?measured:-1.;
        if(contrast!=highContrast||opaqueGlass!=reduceTransparency){
            contrast=highContrast;opaqueGlass=reduceTransparency;scopeCaches={};repaint();
        }
        // A 10 Hz phosphor exposure is clocked by the actual audition, not
        // wall time. Stopping, a stalled audio clock, hiding the editor and
        // macOS accessibility modes cannot leave an independent loop running.
        const auto nextGrain=exposed&&data&&!stale&&progress>=0.&&!highContrast&&!reduceTransparency
            ? ((int(std::floor(progress*double(data->frames)*10./morph::rate))+(source?0:7)+(rightTube()?5:0))&15):-1;
        if(grain!=nextGrain){grain=nextGrain;repaint();}
        const auto next=scopeX(progress),nextRoll=rollY(progress);
        if(next!=cursorPixel){
            if(cursorPixel>=0)repaint({cursorPixel-9,0,19,getHeight()});
            cursorPixel=next;
            if(cursorPixel>=0)repaint({cursorPixel-9,0,19,getHeight()});
        }
        const auto phase=interferencePhase(progress);
        if(nextRoll!=interferencePixel||phase!=edgeStrength){
            if(interferencePixel>=0)repaintEdges(interferencePixel);
            interferencePixel=nextRoll;edgeStrength=phase;
            if(interferencePixel>=0)repaintEdges(interferencePixel);
        }
    }
    enum class Activity { none, reading, rendering };
    // Not a completion gauge or a synthetic waveform. A narrow pilot below the
    // waveform travels back and forth while a real worker owns this source/result.
    void setActivity(Activity next,double now,bool animate){
        if(next!=activityKind) { activityKind=next; activityStart=now; }
        const auto elapsed=std::max(0.,now-activityStart);
        const int f=next==Activity::none||!animate?-1:int(std::fmod(elapsed,1800.)/60.);
        if(f!=activityFrame || activityPainted!=next){
            activityFrame=f;activityPainted=next;repaint(pilotBounds().getSmallestIntegerContainer().expanded(3));
            repaint(lockBand().getSmallestIntegerContainer().expanded(2));
        }
    }
    Activity displayedActivity() const noexcept {return activityKind;}
    int displayedActivityFrame() const noexcept {return activityFrame;}
    void setRenderCue(float amount){
        amount=jlimit(0.f,1.f,amount);
        if(amount==cue)return;
        cue=amount;repaint();
    }
    float displayedRenderCue() const noexcept {return cue;}
    int displayedPlayheadX() const noexcept {return cursorPixel;}
    int displayedInterferenceY()const noexcept{return interferencePixel;}
    int displayedPhosphorFrame()const noexcept{return grain;}
    void resized() override{
        scopeCaches={};
        cursorPixel=scopeX(progress);interferencePixel=rollY(progress);
    }
    void paintButton(Graphics& g,bool over,bool) override {
        const auto frame=getLocalBounds().toFloat().reduced(.6f);
        const auto glass=glassBounds();
        const auto lens=crt::scopeLens(glass);
        const auto activeBorder=hoverDrop||(!source && over && dragReady);
        const auto scale=jlimit(1.f,2.f,g.getInternalContext().getPhysicalPixelScaleFactor());
        const auto pixels=Rectangle<int>(0,0,roundToInt(float(getWidth())*scale),roundToInt(float(getHeight())*scale));
        if(pixels.isEmpty())return;
        if(lastWave!=data||lastEmpty!=empty||lastStale!=stale){
            scopeCaches={};lastWave=data;lastEmpty=empty;lastStale=stale;
        }
        // A Retina peer and a lower-scale host thumbnail/snapshot can paint
        // alternately. Neither evicts the other complete CRT backing image.
        auto& scopeCache=scopeCaches[scale>=1.5f?1:0];
        if(!scopeCache.still.isValid()||scopeCache.still.getBounds()!=pixels){
            scopeCache={};
            auto canvas=[&]{return Image(Image::ARGB,pixels.getWidth(),pixels.getHeight(),true);};
            scopeCache.still=canvas();
            {
                Graphics cg(scopeCache.still);cg.addTransform(AffineTransform::scale(scale));
                renderGlass(cg,frame,glass,lens);
            }
            scopeCache.rear=scopeCache.still.createCopy();
            Graphics cg(scopeCache.still);
            if(data){
                scopeCache.trace=canvas();
                {Graphics fg(scopeCache.trace);fg.addTransform(AffineTransform::scale(scale));
                 crt::signal(fg,lens,data->lo,data->hi,source,stale,contrast);}
                cg.drawImageAt(scopeCache.trace,0,0);
            }
            if((!contrast&&!opaqueGlass)||(!data&&empty.isNotEmpty())){
                scopeCache.front=canvas();
                {Graphics fg(scopeCache.front);fg.addTransform(AffineTransform::scale(scale));
                 if(!contrast&&!opaqueGlass)skin::draw(fg,frontMaterial(),glass,source?1.f:.82f);
                 if(!data&&empty.isNotEmpty())words(fg,empty,getLocalBounds().reduced(8,0),12.5f,
                     contrast?Colours::white:crt::emptyLabel(),false,Justification::centred);}
                cg.drawImageAt(scopeCache.front,0,0);
            }
        }
        const bool moving=(grain>=0||cursorPixel>=0||interferencePixel>=0)&&!stale&&bool(data);
        const bool activeOptics=moving||activityFrame>=0;
        const auto dest=getLocalBounds().toFloat();
        g.setOpacity(1.f);
        g.drawImage(activeOptics&&scopeCache.rear.isValid()?scopeCache.rear:scopeCache.still,
                    dest,RectanglePlacement::stretchToFit);
        if(activeOptics){
            if(grain>=0)skin::drawPhosphor(g,glass,grain);
            paintActivity(g);
            if(scopeCache.trace.isValid())g.drawImage(scopeCache.trace,dest,RectanglePlacement::stretchToFit);
        }
        if(activeBorder||(cue>0.f && !stale && data && !contrast)){
            g.setColour(crt::highlight().withAlpha(activeBorder?.96f:.29f*cue));
            g.drawRoundedRectangle(frame.reduced(1.0f),10.2f,activeBorder?(hoverDrop?1.35f:1.04f):.86f);
        }
        // One fading edge anomaly near the real start of a preview. No
        // full-field flashes, random tick, motion in idle, or signal changes.
        if(interferencePixel>=0&&!stale&&data&&!contrast&&edgeStrength>0){
            Graphics::ScopedSaveState save(g);
            g.reduceClipRegion(crt::aperture(glass.reduced(2.0f)));
            const auto y=float(interferencePixel),a=.09f*float(edgeStrength)/12.f;
            const auto w=glass.getWidth();
            const auto edge=[&](float at,float fade){
                const auto tint=crt::highlight();
                const auto cx=at+fade*.36f;
                ColourGradient track(tint.withAlpha(a),at,y,tint.withAlpha(0.f),at+fade,y,false);
                track.addColour(.37,tint.withAlpha(a*.80f));
                g.setGradientFill(track);g.drawLine(jmin(at,at+fade),y,jmax(at,at+fade),y+.30f,1.9f);
                g.setColour(tint.withAlpha(a*.61f));g.drawLine(jmin(at,cx),y+2.1f,jmax(at,cx),y+2.2f,.67f);
            };
            edge(glass.getX()+w*.063f,w*.12f);
            edge(glass.getRight()-w*.063f,-w*.092f);
        }
        if(cursorPixel>=0 && !stale && data){
            const auto cursor=lens.beam(float(progress)*2.f-1.f);
            if(!contrast){
                g.setColour(crt::highlight().withAlpha(.085f));
                g.strokePath(cursor,PathStrokeType(2.f),AffineTransform::translation(-2.2f,0.f));
                g.setColour(crt::highlight().withAlpha(.13f));g.strokePath(cursor,PathStrokeType(3.1f));
            }
            g.setColour(contrast?Colours::white:crt::highlight());g.strokePath(cursor,PathStrokeType(1.f));
        }
        if(activeOptics&&scopeCache.front.isValid()){
            g.setOpacity(1.f);g.drawImage(scopeCache.front,getLocalBounds().toFloat(),RectanglePlacement::stretchToFit);
        }
        if(source)focus(*this,g);
    }
private:
    // Only the UI thread touches these cache objects. In steady playback the
    // old/new cursor and narrow edge regions repaint; static optics are cached.
    struct ScopeSkin { Image still,rear,trace,front; };
    std::array<ScopeSkin,2> scopeCaches;
    std::shared_ptr<const MorphProcessor::Wave> lastWave;
    String lastEmpty;
    bool lastStale=false,contrast=false,opaqueGlass=false;
    double progress=-1.;
    float cue=0.f;
    int cursorPixel=-1,interferencePixel=-1,edgeStrength=0,grain=-1;
    Activity activityKind=Activity::none,activityPainted=Activity::none;
    double activityStart=0.;
    int activityFrame=-1;
    Rectangle<float> pilotBounds() const{
        const float w=jlimit(32.f,65.f,float(getWidth())*.19f), h=float(getHeight());
        return {(float(getWidth())-w)*.5f,h*.77f-2.f,w,4.f};
    }
    Rectangle<float> lockBand() const{
        const float h=float(getHeight()),w=float(getWidth()),span=w*.105f;
        return {rightTube()?w*.935f-span:w*.065f,h*.24f,span,jmax(3.f,h*.14f)};
    }
    void paintActivity(Graphics& g)const{
        if(activityFrame<0||activityKind==Activity::none)return;
        const auto rail=pilotBounds();
        const auto y=rail.getCentreY();
        const float osc=.5f-.5f*std::cos(float(activityFrame)*(MathConstants<float>::twoPi/30.f));
        const auto tone=crt::highlight();
        auto spot=[&](float x,float a){
            g.setColour(tone.withAlpha(a*.09f));g.fillRoundedRectangle(x-4.9f,y-2.f,9.8f,4.f,2.f);
            g.setColour(tone.withAlpha(a*.61f));g.fillRoundedRectangle(x-3.1f,y-.70f,6.2f,1.4f,.70f);
        };
        g.setColour(tone.withAlpha(.15f));
        g.drawHorizontalLine(roundToInt(y),rail.getX(),rail.getRight());
        const float t=rightTube() ? 1.f-osc : osc;
        spot(rail.getX()+3.4f+t*(rail.getWidth()-6.8f),1.f);

        // A faint raster-lock ripple at the edge hides behind the real trace
        // and the cover glass. No full-field flicker, random jumps or idle timer.
        const auto band=lockBand();
        const int phase=(activityFrame+(source?7:0)+(rightTube()?15:0))%30;
        if(phase<=18){
            const auto time=float(phase)/18.f;
            const auto strength=.085f*std::pow(std::sin(MathConstants<float>::pi*time),2.f);
            const auto yLine=band.getY()+time*band.getHeight();
            const auto x=rightTube()?band.getRight():band.getX(), end=rightTube()?band.getX():band.getRight();
            g.setGradientFill(ColourGradient(tone.withAlpha(strength),x,yLine,tone.withAlpha(0.f),end,yLine,false));
            g.drawLine(x,yLine,end,yLine+.55f,.95f);
        }
    }
    Rectangle<float> glassBounds() const {
        return getLocalBounds().toFloat();
    }
    int scopeX(double position) const {
        const auto lens=crt::scopeLens(glassBounds());
        return position>=0.&&!lens.area.isEmpty()?roundToInt(lens.project(float(position)*2.f-1.f,0.f).x):-1;
    }
    int rollY(double position) const {
        const auto area=crt::scopeLens(glassBounds()).area;
        if(contrast||position<.026||position>.215||area.getHeight()<18.f)return -1;
        return roundToInt(area.getY()+area.getHeight()*(.20f+.60f*float((position-.026)/.189)));
    }
    int interferencePhase(double position) const{
        if(rollY(position)<0)return 0;
        const auto t=jlimit(0.f,1.f,float((position-.026)/.189));
        return roundToInt(12.f*4.f*t*(1.f-t));
    }
    void repaintEdges(int y){
        const auto w=jmax(10,getWidth()/5);
        repaint({0,y-3,w,8});repaint({getWidth()-w,y-3,w,8});
    }
    bool rightTube() const noexcept {return getComponentID().endsWithChar('1');}
    skin::Part frontMaterial() const noexcept {return rightTube()?skin::Part::crtGlassRight:skin::Part::crtGlass;}
    void renderGlass(Graphics& g,Rectangle<float> frame,Rectangle<float> glass,const crt::Lens& lens){
        if(contrast){
            g.setColour(Colours::black);g.fillRoundedRectangle(frame,8.f);
            g.setColour(Colours::white);g.drawRoundedRectangle(frame.reduced(1.f),7.f,1.f);
            crt::field(g,lens,true,bool(data));
        }else{
            const auto body=rightTube()?(data?skin::Part::crtBodyRight:skin::Part::crtEmptyRight):
                                          (data?skin::Part::crtBody:skin::Part::crtEmpty);
            skin::draw(g,body,glass);
        }

    }
};
}
