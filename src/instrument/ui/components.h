#pragma once
#include "../editor-host.h"
#include "scope-optics.h"
#include "../../ui/surface.h"
#include "MorphSkinData.h"
#include <cstring>
#include <map>

namespace morph::instrument::ui {
using namespace juce;
namespace skin=morphui::skin;
namespace crt=morphui::crt;
namespace ink=morphui::ink;
using morphui::font;
using morphui::words;
inline String noteName(int n){return MidiMessage::getMidiNoteName(jlimit(0,127,n),true,true,4);}
inline String durationText(float s){return s<1?String(s*1000,s<.01f?1:0)+" ms":String(s,2)+" s";}
inline String signedDb(float db){return (db>0?"+":"")+String(db,1)+" dB";}
inline String mixText(float v){return String(roundToInt(100.f*(1-v)))+"% A : "+String(roundToInt(100.f*v))+"% B";}
inline const char* data(const char* name,int& size){
    for(int i=0;i<MorphSkinData::namedResourceListSize;++i)
        if(std::strcmp(MorphSkinData::originalFilenames[i],name)==0)
            return MorphSkinData::getNamedResource(MorphSkinData::namedResourceList[i],size);
    size=0;return nullptr;
}
inline Image raster(const char* name){int n=0;if(auto* raw=data(name,n))return ImageCache::getFromMemory(raw,n);return {};}
inline void identify(Component& c,const String& id,const String& name){
    c.setComponentID(id); c.setName(name);c.setTitle(name);c.setWantsKeyboardFocus(true);
}
class Key final: public TextButton, private Timer{
    morphui::hardware::KeyTravel travel;
    void timerCallback()override{repaint();if(!travel.moving(Time::getMillisecondCounterHiRes()))stopTimer();}
    void buttonStateChanged()override{auto t=Time::getMillisecondCounterHiRes();travel.aim(isEnabled()&&isDown()?1.f:0.f,t,!isShowing());if(travel.moving(t)&&!isTimerRunning())startTimerHz(50);repaint();}
    static const Image& cached(const String& name){
        static std::map<String,Image> imgs;auto i=imgs.find(name);
        if(i==imgs.end())i=imgs.emplace(name,raster(name.toRawUTF8())).first;return i->second;
    }
    // Compact chain symbol has two independent cues: the connected centre
    // stroke versus separated chain ends, and the existing physical selected cap.
    static void linkSymbol(Graphics& g,Rectangle<float> area,bool linked,bool enabled,int depth){
        const auto centre=area.getCentre().translated(0.f,float(depth));
        auto loop=[](float shift,bool right){
            const auto x=[&](float v){return right?-v-shift:v+shift;};
            Path p;p.startNewSubPath(x(-.8f),-3.4f);
            p.lineTo(x(-3.9f),-3.4f);
            p.cubicTo(x(-8.f),-3.4f,x(-8.f),3.4f,x(-3.9f),3.4f);
            p.lineTo(x(-.8f),3.4f);return p;
        };
        Path glyph=loop(linked?0.f:-1.3f,false);
        glyph.addPath(loop(linked?0.f:-1.3f,true));
        if(linked){glyph.startNewSubPath(-3.4f,0);glyph.lineTo(3.4f,0);}
        else{
            glyph.startNewSubPath(-1.6f,-.5f);glyph.lineTo(-.5f,-2.f);
            glyph.startNewSubPath(.5f,2.f);glyph.lineTo(1.6f,.5f);
        }
        auto tr=AffineTransform::rotation(-.52f).translated(centre.x,centre.y);
        g.setColour(enabled?ink::text:ink::mute);
        g.strokePath(glyph,PathStrokeType(1.55f,PathStrokeType::curved,PathStrokeType::rounded),tr);
    }
public:
    Key()=default;
    void setup(String id,String text,String tip){
        setButtonText(text);identify(*this,id,text);setTooltip(tip);setDescription(tip);setRepaintsOnMouseActivity(true);
    }
    void paintButton(Graphics& g,bool over,bool down) override{
        auto r=getLocalBounds().toFloat().reduced(1.f);const auto selected=getToggleState();
        String kind="blank"; const auto id=getComponentID(),legend=getButtonText();
        if(id=="stretch"||id=="loop"||id=="free"||id=="advanced")kind=id;
        else if(id.startsWith("load-"))kind=legend=="Load"?"load":"replace";
        else if(id.startsWith("source-play-"))kind=legend=="Stop"?"stop-source":"play-source";
        else if(id=="result-play")kind=legend=="Stop"?"stop-result":"play-result";
        else if(id=="stop-audition")kind="stop-result";
        const bool blank=kind=="blank",isLink=id.startsWith("link-");
        auto finish=String(!isEnabled()?"disabled":selected?"selected":"normal");
        auto key="cap-"+kind+"-"+finish+".png";auto& requested=cached(key);
        const auto& sheet=requested.isValid()?requested:cached("cap-"+kind+"-normal.png");
        if(sheet.isValid()){
            const bool single=(!isEnabled()&&requested.isValid());int frames=single?1:5,w=sheet.getWidth()/frames,h=sheet.getHeight();
            int pose=roundToInt(travel.depthAt(Time::getMillisecondCounterHiRes())*(frames-1));
            const int dx=getWidth(),dy=getHeight(),ox=w*pose;
            g.setImageResamplingQuality(Graphics::highResamplingQuality);
            if(blank&&(dx>=36||isLink)){
                // Keep beveled ends fixed; small changes in title width should not stretch the entire cap.
                int side=jmin(12,dx/3),ss=jmin(w/3,roundToInt(float(side)*h/dy));
                g.drawImage(sheet,0,0,side,dy,ox,0,ss,h);g.drawImage(sheet,side,0,dx-2*side,dy,ox+ss,0,w-2*ss,h);
                g.drawImage(sheet,dx-side,0,side,dy,ox+w-ss,0,ss,h);
                if(!isLink){g.setColour(isEnabled()?ink::text:ink::mute);g.setFont(font(12.4f,selected));
                    g.drawFittedText(legend,getLocalBounds().reduced(5,1).translated(0,pose>2?1:0),Justification::centred,1);}
            }else g.drawImage(sheet,0,0,dx,dy,ox,0,w,h);
            if(isLink)linkSymbol(g,getLocalBounds().toFloat(),selected,isEnabled(),pose>2?1:0);
            if(over&&isEnabled()&&!down){g.setColour(Colours::white.withAlpha(.35f));g.drawRoundedRectangle(r.reduced(2),3.7f,.8f);}
            morphui::focus(*this,g);return;
        }
        auto cb=isEnabled()?(selected?ink::activeFace:ink::face):ink::shell;
        auto y=down?1.f:0.f;
        g.setColour(ink::well.withAlpha(.55f));g.fillRoundedRectangle(r.translated(0,.8f),4);
        r=r.withTrimmedBottom(1.7f).translated(0,y);
        morphui::finish(g,r,cb.brighter(over?.19f:.11f),cb.darker(down?.12f:.08f),3.7f);
        g.setColour(ink::line);g.drawRoundedRectangle(r,3.7f,.8f);
        if(isLink)linkSymbol(g,getLocalBounds().toFloat(),selected,isEnabled(),down?1:0);
        else{g.setColour(isEnabled()?ink::text:ink::mute);g.setFont(font(12.5f,selected));
            g.drawFittedText(getButtonText(),r.reduced(3,0).toNearestInt(),Justification::centred,1);}
        morphui::focus(*this,g);
    }
    void active(bool active){setToggleState(active,dontSendNotification);}
};
class Scope final: public Component, public SettableTooltipClient {
public:
    using Loader=std::function<void()>;
    Scope(bool right,bool result):right_(right),result_(result){setWantsKeyboardFocus(!result);}
    Loader load;
    Wave wave; String message; bool stale=false,underEnvelope=false;
    void paint(Graphics& g) override{
        auto r=getLocalBounds().toFloat();
        auto part=right_?(wave.valid?skin::Part::crtBodyRight:skin::Part::crtEmptyRight):(wave.valid?skin::Part::crtBody:skin::Part::crtEmpty);
        skin::draw(g,part,r);
        if(wave.valid)optics::signal(g,{r},wave.lo,wave.hi,stale||underEnvelope);
        // The visible result envelope draws this same glass once, above its trace.
        if(!underEnvelope)skin::draw(g,right_?skin::Part::crtGlassRight:skin::Part::crtGlass,r,.47f);
        if(!wave.valid && message.isNotEmpty())
            words(g,message,getLocalBounds().reduced(24,7),12,crt::emptyLabel(),false,Justification::centred);
        morphui::focus(*this,g);
    }
    void mouseUp(const MouseEvent& e) override{if(load&&getLocalBounds().contains(e.getPosition())&&!e.mouseWasDraggedSinceMouseDown())load();}
    bool keyPressed(const KeyPress& k)override{if(load&&(k==KeyPress::returnKey||k==KeyPress::spaceKey)){load();return true;}return false;}
private: bool right_,result_;
};
inline void panel(Graphics& g,Rectangle<int> r){skin::plate(g,r);}
inline void setValue(Slider& s,double value){if(!s.isMouseButtonDown()) s.setValue(value,dontSendNotification);}
// Own the physical track coordinate space as well as its rendering. The JUCE
// Slider's native value, drag and keyboard handlers use the exact same travel.
class FaderLooks final:public LookAndFeel_V4{
    Image track=raster("instrument-fader-track.png");
    Image cap=raster("instrument-fader-cap.png");
    Image pressed=raster("instrument-fader-cap-pressed.png");
    int inset()const noexcept{return track.isValid()&&track.getWidth()==312?8:10;}
public:
    Slider::SliderLayout getSliderLayout(Slider& s)override{
        const int right=jmin(s.getTextBoxWidth(),jmax(0,s.getWidth()/2));
        auto a=s.getLocalBounds();auto text=a.removeFromRight(right).withSizeKeepingCentre(right,jmin(s.getTextBoxHeight(),s.getHeight()));
        a.removeFromRight(jmin(5,a.getWidth()/7));const int margin=jmin(inset(),a.getWidth()/4);
        return {a.reduced(margin,0),text};
    }
    Label* createSliderTextBox(Slider& s)override{
        auto* l=LookAndFeel_V4::createSliderTextBox(s);l->setFont(font(11.9f));l->setJustificationType(Justification::centred);return l;
    }
    void drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float lo,float hi,Slider::SliderStyle style,Slider& s)override{
        if(!track.isValid()||!cap.isValid()){
            LookAndFeel_V4::drawLinearSlider(g,x,y,w,h,pos,lo,hi,style,s);return;}
        const float cy=y+h*.5f,hh=jmin(float(track.getHeight())*.5f,float(h-2));
        const int edge=jmin(inset(),x),edgePx=edge*2;
        const float half=cap.getWidth()*.25f,ch=jmin(float(cap.getHeight())*.5f,float(h));
        const auto trackBox=Rectangle<float>(float(x-edge),cy-hh*.5f,float(w+2*edge),hh);
        Graphics::ScopedSaveState save(g);g.setOpacity(s.isEnabled()?1.f:.64f);g.setImageResamplingQuality(Graphics::highResamplingQuality);
        // Nine-slice horizontally: preserve rounded metal end-caps. Long rails
        // and shorter auxiliary controls share the same mechanically guided cap.
        auto tr=trackBox.toNearestInt();int source=track.getWidth(),height=track.getHeight();
        if(edge>0&&tr.getWidth()>2*edge){
            g.drawImage(track,tr.getX(),tr.getY(),edge,tr.getHeight(),0,0,edgePx,height);
            g.drawImage(track,tr.getX()+edge,tr.getY(),tr.getWidth()-2*edge,tr.getHeight(),edgePx,0,source-2*edgePx,height);
            g.drawImage(track,tr.getRight()-edge,tr.getY(),edge,tr.getHeight(),source-edgePx,0,edgePx,height);
        }else g.drawImage(track,trackBox,RectanglePlacement::stretchToFit);
        const auto& thumb=s.isMouseButtonDown()&&pressed.isValid()?pressed:cap;
        g.drawImage(thumb,Rectangle<float>(pos-half,cy-ch*.5f,half*2,ch),RectanglePlacement::stretchToFit);
        g.setOpacity(1.f);morphui::focus(s,g);
    }
};
inline FaderLooks& physicalFaders(){static FaderLooks look;return look;}
inline void configure(Slider& s,String id,String name,double low,double high,double step=0){
    identify(s,id,name);s.setRange(low,high,step);s.setSliderStyle(Slider::LinearHorizontal);
    s.setTextBoxStyle(Slider::TextBoxRight,false,63,22);s.setLookAndFeel(&physicalFaders());s.setSliderSnapsToMousePosition(true);s.setMouseClickGrabsKeyboardFocus(true);s.setRepaintsOnMouseActivity(true);
    s.setColour(Slider::trackColourId,ink::accent);s.setColour(Slider::thumbColourId,ink::well);
    s.setColour(Slider::backgroundColourId,ink::softLine);s.setColour(Slider::textBoxTextColourId,ink::text);
    s.setColour(Slider::textBoxBackgroundColourId,ink::raised);s.setColour(Slider::textBoxOutlineColourId,ink::softLine);
}
inline void configure(ComboBox& c,String id,String name,StringArray values){
    identify(c,id,name);int i=1;for(auto& t:values)c.addItem(t,i++);
    c.setColour(ComboBox::backgroundColourId,ink::raised);c.setColour(ComboBox::textColourId,ink::text);
    c.setColour(ComboBox::arrowColourId,ink::text);c.setColour(ComboBox::outlineColourId,ink::line);
}
} // namespace
