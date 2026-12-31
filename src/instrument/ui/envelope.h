#pragma once
#include "components.h"

namespace morph::instrument::ui {
// Each stage has its own time ruler. Instantaneous stages remain independently
// pickable and a long release cannot push the attack off the edge of the CRT.
class Envelope final:public Component,public SettableTooltipClient{
public:
    AHDSR values; std::function<void(AHDSR,AHDSR)> changed;
    std::function<void()> dragEnded;
    bool dragging=false;
    int selected=0;
    Envelope(){
        identify(*this,"amplitude-envelope","Result amplitude envelope");
        setDescription("Drag an envelope point. Shift-drag the sustain level for fine adjustment. Drag a hollow point to shape curvature. Use [ and ] to select, arrows to adjust.");
        setTooltip(getDescription());setRepaintsOnMouseActivity(true);
    }
    void sync(AHDSR e){if(!isMouseButtonDown())values=e;}
    static constexpr int count=7;
    String name(int i)const{static constexpr const char* a[]{"Attack","Hold","Decay / Sustain","Release","Attack curve","Decay curve","Release curve"};return a[i];}
    String value(int i)const{
        switch(i){case 0:return durationText(values.attack);case 1:return durationText(values.hold);case 2:return durationText(values.decay)+" / "+String(roundToInt(values.sustain*100))+"%";case 3:return durationText(values.release);
            default:return String(curve(i),2)+"x";}
    }
    float curve(int i)const{return i==4?values.attackCurve:i==5?values.decayCurve:values.releaseCurve;}
    float& curve(int i){return i==4?values.attackCurve:i==5?values.decayCurve:values.releaseCurve;}
    static float encode(float t){return std::log1p(std::clamp(t,0.f,30.f)*1000)/std::log1p(30000.f);}
    static float decode(float n){return std::expm1(std::clamp(n,0.f,1.f)*std::log1p(30000.f))*.001f;}
    using P=Point<float>;
    struct Geo{P start,a,h,d,off,r,ac,dc,rc;};
    optics::Lens lens()const{return {getLocalBounds().toFloat()};}
    static constexpr float graphTop=.145f,graphBottom=.81f;
    static Geo layout(const AHDSR& v){
        auto at=[](float x,float level){return P{x,graphBottom-level*(graphBottom-graphTop)};};
        Geo g;g.start=at(.008f,0);g.a=at(.035f+.15f*encode(v.attack),1);g.h=at(.22f+.12f*encode(v.hold),1);
        g.d=at(.38f+.18f*encode(v.decay),v.sustain);g.off=at(.68f,v.sustain);g.r=at(.74f+.25f*encode(v.release),0);
        auto mid=[](P a,P b,float c){return P{(a.x+b.x)*.5f,a.y+(b.y-a.y)*std::pow(.5f,c)};};
        g.ac=mid(g.start,g.a,v.attackCurve);g.dc=mid(g.h,g.d,v.decayCurve);g.rc=mid(g.off,g.r,v.releaseCurve);return g;
    }
    std::array<P,count> points()const{
        auto g=layout(values);auto l=lens();
        return {l.project(g.a),l.project(g.h),l.project(g.d),l.project(g.r),l.project(g.ac),l.project(g.dc),l.project(g.rc)};
    }
    bool hitTest(int x,int y)override{return lens().aperture().contains(float(x),float(y));}
    void paint(Graphics& gr)override{
        const auto l=lens();
        {
            Graphics::ScopedSaveState save(gr);
            gr.reduceClipRegion(l.aperture());
            const auto g=layout(values);Path p;p.startNewSubPath(l.project(g.start));
            auto segment=[&](P a,P b,float c){for(int i=1;i<=32;++i){auto t=i/32.f;p.lineTo(l.project({a.x+t*(b.x-a.x),a.y+std::pow(t,c)*(b.y-a.y)}));}};
            segment(g.start,g.a,values.attackCurve);segment(g.a,g.h,1);
            segment(g.h,g.d,values.decayCurve);segment(g.d,g.off,1);segment(g.off,g.r,values.releaseCurve);
            gr.setColour(Colours::black.withAlpha(.42f));gr.strokePath(p,PathStrokeType(2.8f));
            const Colour line(0xffdaeeb4);gr.setColour(line);gr.strokePath(p,PathStrokeType(1.45f));
            // Label glyphs stay undistorted. The key-off marker itself is optical.
            auto marker=l.project({g.off.x,.02f});
            auto end=l.project(g.off);
            gr.setColour(line.withAlpha(.58f));
            if(end.y>marker.y+8.f){
                Path guide;guide.startNewSubPath(marker.translated(0,7.f));guide.lineTo(end);
                gr.strokePath(guide,PathStrokeType(.8f));
            }
            gr.setFont(font(9.2f));gr.setColour(line);
            gr.drawText("Key off",Rectangle<float>(46,11).withCentre(marker),Justification::centred);
            auto pts=points();for(int i=0;i<count;++i){
                const bool active=(hasKeyboardFocus(false)||isMouseOverOrDragging())&&selected==i;
                auto r=i<4?3.7f:2.8f;
                auto dot=Rectangle<float>(r*2,r*2).withCentre(pts[i]);gr.setColour(Colour(0xff294737));gr.fillEllipse(dot);
                gr.setColour(line);if(i<4)gr.fillEllipse(dot.reduced(.7f));else gr.drawEllipse(dot,1.1f);
                if(active)gr.drawEllipse(dot.expanded(2.1f),1.05f);
            }
            const auto readout=Rectangle<float>(getWidth()*.69f,12.f).withCentre(l.onFrame(.5f,.785f));
            const bool editing=hasKeyboardFocus(false)||isMouseOverOrDragging();
            String text=editing?name(selected)+": "+value(selected)
                :"A "+durationText(values.attack)+"   H "+durationText(values.hold)
                +"   D "+durationText(values.decay)+"   S "+String(roundToInt(100.f*values.sustain))
                +"%   R "+durationText(values.release);
            gr.setColour(line);gr.setFont(font(10.65f,editing));gr.drawText(text,readout,Justification::centred);
        }
        // Keep real glass highlights in front of both the measured waveform
        // and the envelope. Scope deliberately omits this layer in envelope mode.
        skin::draw(gr,skin::Part::crtGlass,getLocalBounds().toFloat(),.47f);
    }
    void mouseDown(const MouseEvent& e)override{if(!e.mods.isLeftButtonDown())return;dragging=true;grabKeyboardFocus();selected=nearest(e.position);origin=values;anchor=lens().unproject(e.position);describe();}
    void mouseDrag(const MouseEvent& e)override{
        if(!dragging)return;
        const auto delta=lens().unproject(e.position)-anchor;
        const auto previous=values;const auto scale=e.mods.isShiftDown()?.2f:1.f;
        if(selected>=4){
            const auto geo=layout(origin);
            const P starts[]{geo.start,geo.h,geo.off}, ends[]{geo.a,geo.d,geo.r};
            const float initial[]{origin.attackCurve,origin.decayCurve,origin.releaseCurve};
            const auto k=selected-4;const auto height=ends[k].y-starts[k].y;
            if(std::abs(height)>.025f){
                // The handle sits at t=1/2: invert its actual level rather than
                // applying the same arbitrary mouse multiplier on rising/falling stages.
                auto fraction=std::pow(.5f,initial[k])+delta.y*scale/height;
                curve(selected)=std::log2(1.f/jlimit(std::exp2(-8.f),std::exp2(-.1f),fraction));
            }else{
                // Flat segments cannot express curvature geometrically. Still
                // allow the musician to set it before raising/lowering Sustain.
                curve(selected)=jlimit(.1f,8.f,initial[k]*std::exp(-delta.y*1.8f*scale));
            }
        }else{
            float* t[]{&values.attack,&values.hold,&values.decay,&values.release};
            const float initial[]{origin.attack,origin.hold,origin.decay,origin.release};
            static constexpr float spans[]{.15f,.12f,.18f,.25f};
            *t[selected]=decode(encode(initial[selected])+delta.x*scale/spans[selected]);
            if(selected==2)values.sustain=jlimit(0.f,1.f,origin.sustain-delta.y*scale/(graphBottom-graphTop));
        }emit(previous);
    }
    void cancelDrag(){if(!dragging)return;dragging=false;if(dragEnded)dragEnded();}
    void mouseUp(const MouseEvent&)override{cancelDrag();}
    void visibilityChanged()override{if(!isVisible())cancelDrag();}
    void enablementChanged()override{if(!isEnabled())cancelDrag();}
    void mouseMove(const MouseEvent& e)override{if(!hasKeyboardFocus(false)){selected=nearest(e.position);describe();}}
    bool keyPressed(const KeyPress& k)override{
        auto c=k.getKeyCode();auto ch=k.getTextCharacter();
        if(ch=='['||ch==']'){selected=(selected+(ch=='['?count-1:1))%count;describe();return true;}
        if(c!=KeyPress::leftKey&&c!=KeyPress::rightKey&&c!=KeyPress::upKey&&c!=KeyPress::downKey)return false;
        auto previous=values;
        int direction=c==KeyPress::leftKey||c==KeyPress::downKey?-1:1;float step=k.getModifiers().isShiftDown()?.0025f:.025f;
        if(selected>=4)curve(selected)=jlimit(.1f,8.f,curve(selected)*std::exp(direction*step*3));
        else if(selected==2&&(c==KeyPress::upKey||c==KeyPress::downKey))values.sustain=jlimit(0.f,1.f,values.sustain+direction*step);
        else{float* t[]{&values.attack,&values.hold,&values.decay,&values.release};*t[selected]=decode(encode(*t[selected])+direction*step);}emit(previous);return true;
    }
private:
    AHDSR origin;P anchor;
    int nearest(P p)const{auto pts=points();int result=0;float dist=1.e7f;for(int i=0;i<count;++i){auto d=p.getDistanceFrom(pts[i]);if(d<dist){dist=d;result=i;}}return result;}
    void emit(AHDSR previous){if(changed)changed(previous,values);describe();}
    void describe(){setTooltip(name(selected)+": "+value(selected));setTitle("Amplitude envelope, "+getTooltip());repaint();}
};
}
