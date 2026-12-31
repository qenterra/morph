#pragma once
#include "digital-controls.h"
#include "automation-touch.h"
namespace morph::instrument::ui {
class Mapping:public Component,public SettableTooltipClient{
public:
    std::function<void()> dragEnded;bool dragging=false;
    Modulation m; std::function<void(Modulation,Modulation)> change;
    Mapping(){identify(*this,"mod-plot","Morph mapping curve");setTooltip("Drag the left / right point to set A-B limits or the middle point to shape. [ and ] select points; arrows adjust.");setDescription(getTooltip());}
    Rectangle<float> box()const{return getLocalBounds().toFloat().reduced(12,10);}
    Point<float> at(float x,float y)const{auto b=box();return {b.getX()+x*b.getWidth(),b.getBottom()-y*b.getHeight()};}
    float y(float x)const{return m.low+(m.high-m.low)*std::pow(x,m.curve);}
    void paint(Graphics& g)override{
        auto b=getLocalBounds().toFloat().reduced(1);g.setColour(Colour(0xff24342b));g.fillRoundedRectangle(b,5);
        auto grid=Colour(0xff6a8071);Path p;p.startNewSubPath(at(0,y(0)));for(int i=1;i<=60;++i)p.lineTo(at(i/60.f,y(i/60.f)));
        g.setColour(grid.withAlpha(.4f));for(int i=1;i<4;++i){auto u=i/4.f;g.drawLine({at(u,0),at(u,1)},.6f);g.drawLine({at(0,u),at(1,u)},.6f);}
        // Keep the panel surface opaque; a dormant control dims only its
        // signal and omits the handles that invite direct manipulation.
        g.setColour(Colour(0xffd0deaf).withAlpha(isEnabled()?1.f:.46f));g.strokePath(p,PathStrokeType(1.6f));
        if(!isEnabled())return;
        for(int i=0;i<3;++i){auto dot=Rectangle<float>(7,7).withCentre(at(i*.5f,y(i*.5f)));if(i==1)g.drawEllipse(dot,1.3f);else g.fillEllipse(dot);if(hasKeyboardFocus(false)&&i==picked)g.drawEllipse(dot.expanded(2),1);}
    }
    void mouseDown(const MouseEvent&e)override{if(!e.mods.isLeftButtonDown())return;dragging=true;grabKeyboardFocus();auto b=box();float x=(e.position.x-b.getX())/b.getWidth();picked=x<.25?0:(x>.75?2:1);mouseDrag(e);}
    void mouseDrag(const MouseEvent&e)override{if(!dragging)return;auto previous=m;auto b=box();float v=jlimit(0.f,1.f,(b.getBottom()-e.position.y)/b.getHeight());if(picked==0)m.low=v;else if(picked==2)m.high=v;else if(std::abs(m.high-m.low)>.01f)m.curve=jlimit(.1f,8.f,std::log(jlimit(.003f,.997f,(v-m.low)/(m.high-m.low)))/std::log(.5f));send(previous);}
    void cancelDrag(){if(!dragging)return;dragging=false;if(dragEnded)dragEnded();}
    void mouseUp(const MouseEvent&)override{cancelDrag();}
    void visibilityChanged()override{if(!isVisible())cancelDrag();}
    void enablementChanged()override{if(!isEnabled())cancelDrag();}
    bool keyPressed(const KeyPress& k)override{
        if(k.getTextCharacter()=='['||k.getTextCharacter()==']'){picked=(picked+(k.getTextCharacter()==']'?1:2))%3;repaint();return true;}
        if(k!=KeyPress::upKey&&k!=KeyPress::downKey)return false;auto previous=m;float d=k==KeyPress::upKey?.02f:-.02f;
        if(picked==0)m.low=jlimit(0.f,1.f,m.low+d);else if(picked==2)m.high=jlimit(0.f,1.f,m.high+d);else m.curve=jlimit(.1f,8.f,m.curve*std::exp(-d*3));send(previous);return true;
    }
private:int picked=1;void send(Modulation previous){if(change)change(previous,m);repaint();}
};
class Performance final:public Component{
    EditorHost& host;AutomationTouches& touches;
    ChoiceStrip driver,playback,voices,headroom; Mapping plot;
    NumberField seconds,start,end,loNote,hiNote,bend,sensitivity,glide;
    bool syncing=false;
    template<class F> void edit(F f){
        if(syncing)return;const auto before=host.readUI().settings;auto after=before;f(after);
        host.editSettings(before,after);if(onSettingsEdited)onSettingsEdited();else sync(after);
    }
    void label(Graphics& g,String text,int x,int y,int w,int h,bool bold=false,Colour c=ink::text){
        words(g,text,{x,y,w,h},bold?12.4f:12.3f,c,bold);
    }
public:
    std::function<void()> onSettingsEdited;
    Performance(EditorHost& h,AutomationTouches& t):host(h),touches(t){
        setComponentID("performance-strip");setName("Morph modulation, playback and performance");
        setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        driver.setup("mod-source","Morph modulation",{{"Manual",59},{"Time",49},{"Velocity",66},{"Note",48}});
        playback.setup("playback","Note playback",{{"Gate",46},{"One-shot",66},{"Sustain loop",100}});
        voices.setup("voices","Voice mode",{{"Mono",64},{"Poly",64}});
        headroom.setup("poly-headroom","Polyphonic headroom",{{"Off",34},{"On",37}});
        headroom.option(0).setTooltip("Use the normal gain for every new voice");
        headroom.option(1).setTooltip("Reserve gain for chords; notes already playing are unaffected");
        seconds.setup("mod-time","Modulation time",.001,120,.001);
        seconds.textFromValueFunction=[](double n){return durationText(float(n));};
        start.setup("sustain-loop-start","Sustain loop start",0,99,.1);
        end.setup("sustain-loop-end","Sustain loop end",1,100,.1);
        for(auto* s:{&start,&end})s->textFromValueFunction=[](double n){return String(n,1).trimCharactersAtEnd("0").trimCharactersAtEnd(".")+"%";};
        loNote.setup("mod-lo-note","First MIDI note",0,126,1);hiNote.setup("mod-hi-note","Last MIDI note",1,127,1);
        for(auto* s:{&loNote,&hiNote})s->textFromValueFunction=[](double n){return noteName((int)n);};
        glide.setup("glide","Mono glide in seconds",0,5,.001);glide.textFromValueFunction=[](double n){return durationText((float)n);};
        bend.setup("bend-range","Pitch bend range in semitones",0,48,.01);
        bend.textFromValueFunction=[](double n){return String::fromUTF8("±")+String(n,2).trimCharactersAtEnd("0").trimCharactersAtEnd(".")+" st";};
        sensitivity.setup("velocity-sensitivity","Velocity to level",0,100,.1);sensitivity.setNumDecimalPlacesToDisplay(1);sensitivity.setTextValueSuffix("%");
        for(auto* c:std::initializer_list<Component*>{&driver,&playback,&voices,&headroom,&plot,&seconds,&start,&end,&loNote,&hiNote,&bend,&sensitivity,&glide})addAndMakeVisible(c);
        driver.onChoice=[this](int i){edit([&](auto& s){s.modulation.source=ModSource(i);});};
        playback.onChoice=[this](int i){edit([&](auto& s){s.playback=Playback(i);});};
        voices.onChoice=[this](int i){edit([&](auto& s){s.mono=i==0;});};
        headroom.onChoice=[this](int i){edit([&](auto& s){s.polyHeadroom=i!=0;});};
        touches.bind(glide,"glide");touches.bind(bend,"bend");touches.bind(sensitivity,"velocitySensitivity");
        touches.bind(seconds,"modSeconds");touches.bind(start,"loopStart");touches.bind(end,"loopEnd");
        touches.bind(loNote,"modLowNote");touches.bind(hiNote,"modHighNote");
        plot.dragEnded=[this]{touches.end(plot);};
        plot.change=[this](Modulation old,Modulation next){if(syncing)return;auto before=host.readUI().settings;
            before.modulation=old;auto after=before;after.modulation=next;
            if(plot.dragging)touches.beginChanged(plot,before,after);
            host.editSettings(before,after);if(onSettingsEdited)onSettingsEdited();};
        glide.onValueChange=[this]{edit([&](auto& s){s.glideSeconds=(float)glide.getValue();});};
        bend.onValueChange=[this]{edit([&](auto& s){s.bendSemitones=(float)bend.getValue();});};
        sensitivity.onValueChange=[this]{edit([&](auto& s){s.velocitySensitivity=(float)sensitivity.getValue()*.01f;});};
        seconds.onValueChange=[this]{edit([&](auto& s){s.modulation.seconds=(float)seconds.getValue();});};
        start.onValueChange=[this]{edit([&](auto& s){s.loopStart=std::min(s.loopEnd-.01f,(float)start.getValue()*.01f);});};
        end.onValueChange=[this]{edit([&](auto& s){s.loopEnd=std::max(s.loopStart+.01f,(float)end.getValue()*.01f);});};
        loNote.onValueChange=[this]{edit([&](auto& s){s.modulation.lowNote=std::min(s.modulation.highNote-1,(int)loNote.getValue());});};
        hiNote.onValueChange=[this]{edit([&](auto& s){s.modulation.highNote=std::max(s.modulation.lowNote+1,(int)hiNote.getValue());});};
    }
    void cancelDrag(){plot.cancelDrag();}
    void sync(const Settings& s){
        syncing=true;driver.select(int(s.modulation.source));playback.select(int(s.playback));voices.select(s.mono?0:1);headroom.select(s.polyHeadroom?1:0);
        const bool automatic=s.modulation.source!=ModSource::manual;
        // A dormant mapping remains a visible graph rather than an explanatory
        // paragraph or a dead patch of hardware. Only driven modes can edit it.
        plot.setEnabled(automatic);if(!plot.isMouseButtonDown())plot.m=s.modulation;
        seconds.setVisible(s.modulation.source==ModSource::time);
        loNote.setVisible(s.modulation.source==ModSource::note);hiNote.setVisible(loNote.isVisible());
        start.setVisible(s.playback==Playback::sustainLoop);end.setVisible(start.isVisible());glide.setEnabled(s.mono);
        setValue(glide,s.glideSeconds);setValue(bend,s.bendSemitones);setValue(sensitivity,100*s.velocitySensitivity);
        setValue(seconds,s.modulation.seconds);setValue(start,100*s.loopStart);setValue(end,100*s.loopEnd);setValue(loNote,s.modulation.lowNote);setValue(hiNote,s.modulation.highNote);
        syncing=false;repaint();
    }
    void resized()override{
        driver.setBounds(18,31,222,22);plot.setBounds(19,60,186,66);
        seconds.setBounds(264,61,47,20);loNote.setBounds(264,61,47,20);hiNote.setBounds(264,87,47,20);
        playback.setBounds(342,31,212,22);start.setBounds(386,63,55,20);end.setBounds(496,63,58,20);
        voices.setBounds(426,89,128,22);glide.setBounds(426,113,128,21);
        bend.setBounds(755,39,71,22);sensitivity.setBounds(755,69,71,22);headroom.setBounds(755,103,71,23);
    }
    void paint(Graphics& g)override{
        skin::rail(g,getLocalBounds());deck::divider(g,327,13,133);deck::divider(g,572,13,133);
        label(g,"Morph Mod",19,11,190,16,true,ink::sub);label(g,"Playback",342,11,190,16,true,ink::sub);
        label(g,"Performance",588,11,220,16,true,ink::sub);
        if(seconds.isVisible())label(g,"Time",216,61,47,20);
        if(loNote.isVisible()){label(g,"From",216,61,42,19);label(g,"To",216,87,42,19);}
        if(plot.isEnabled())words(g,String(roundToInt(100*plot.m.low))+"% "+String::fromUTF8("→")+" "+String(roundToInt(100*plot.m.high))+"% B",{211,112,101,17},10.8f,ink::sub,false,Justification::centredRight);
        if(start.isVisible()){label(g,"Start",342,63,42,19);label(g,"End",454,63,39,19);}
        label(g,"Voices",342,88,64,23);label(g,"Glide",342,113,70,21,false,glide.isEnabled()?ink::text:ink::mute);
        label(g,"Pitch Bend",588,39,151,22);label(g,String::fromUTF8("Velocity → Level"),588,69,151,22);
        label(g,"Poly Headroom",588,103,151,23);
    }
};
}
