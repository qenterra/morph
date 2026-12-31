#pragma once
#include "components.h"
namespace morph::instrument::ui{
enum class Lane {pitch,dynamics,attack};
class CurvePlot final:public Component,public SettableTooltipClient{
    bool dragging=false; std::size_t selected=2; SourceProfile measured; SourceCurve atPress;
public:
    SourceCurve lane;Lane type=Lane::pitch;
    std::function<void()> picked,commit;
    CurvePlot(){identify(*this,"source-contour","Source pitch correction");setDescription("Drag points to reshape this source. Left/right select a point, up/down edit its offset. Shift for fine steps; Delete resets a point. Use the time and offset fields for exact entry.");setTooltip(getDescription());}
    void sync(const SourceProfile& profile,Lane t,const SourceCurve& values){
        measured=profile;type=t;if(!dragging)lane=values;setTitle(t==Lane::pitch?"Source pitch correction":t==Lane::dynamics?"Source level correction":"Measured attack strength");repaint();}
    float limit()const{return type==Lane::pitch?12.f:18.f;}
    String unit()const{return type==Lane::pitch?" st":" dB";}
    size_t index()const{return selected;}
    void setPointTime(float normalized){const auto i=selected;if(i==0||i+1==lane.time.size())return;
        lane.time[i]=jlimit(lane.time[i-1]+.01f,lane.time[i+1]-.01f,normalized);send();}
    void setPointOffset(float value){lane.value[selected]=jlimit(-limit(),limit(),value);send();}
    void paint(Graphics& g)override{
        const auto all=getLocalBounds().toFloat().reduced(.6f);g.setColour(Colour(0xff26392e));g.fillRoundedRectangle(all,5.5f);
        if(!isEnabled()){
            words(g,"No source loaded",getLocalBounds(),14.f,Colour(0xffc7d7c5),false,Justification::centred);
            return;
        }
        const auto b=plot();const auto fg=Colour(0xffd5ecbc),grid=Colour(0xffb5c3a9);
        g.setColour(grid.withAlpha(.22f));for(int i=0;i<5;++i){auto x=b.getX()+b.getWidth()*i*.25f;g.drawLine(x,b.getY(),x,b.getBottom(),.65f);}
        auto zero=pos(0,0).y;float dash[]{3,3};g.setColour(grid.withAlpha(.56f));if(type!=Lane::attack)g.drawDashedLine({b.getX(),zero,b.getRight(),zero},dash,2,.75f);
        drawMeasurement(g,b,grid);
        if(type!=Lane::attack){
            g.setColour(grid);g.setFont(font(10));g.drawText("+"+String(limit(),0),2,(int)b.getY()-7,22,14,Justification::centredRight);g.drawText("0",2,(int)zero-7,22,14,Justification::centredRight);g.drawText(String(-limit(),0),2,(int)b.getBottom()-7,22,14,Justification::centredRight);
            Path line;for(size_t i=0;i<lane.time.size();++i){auto pt=pos(lane.time[i],lane.value[i]);if(i==0)line.startNewSubPath(pt);else line.lineTo(pt);}
            g.setColour(fg);g.strokePath(line,PathStrokeType(1.7f));
            for(size_t i=0;i<lane.time.size();++i){auto dot=Rectangle<float>(7,7).withCentre(pos(lane.time[i],lane.value[i]));g.fillEllipse(dot);if(i==selected)g.drawEllipse(dot.expanded(2.7f),1.35f);}
            words(g,"Point "+String((int)selected+1)+"   "+String(lane.time[selected]*100,1)+"%   /   "+String(lane.value[selected],1)+unit(),
                {43,getHeight()-20,getWidth()-86,17},12.f,fg,true,Justification::centred);
        }
        words(g,"Start",{(int)b.getX(),getHeight()-20,40,17},11.5f,grid);words(g,"End",{(int)b.getRight()-40,getHeight()-20,40,17},11.5f,grid,false,Justification::centredRight);
        if(hasKeyboardFocus(false)){
            g.setColour(fg);g.drawRoundedRectangle(all.reduced(1.7f),4.f,1.35f);
        }
    }
    void mouseDown(const MouseEvent& e)override{if(type==Lane::attack||!e.mods.isLeftButtonDown())return;
        grabKeyboardFocus();dragging=true;atPress=lane;float best=1.e7f;for(size_t i=0;i<lane.time.size();++i){float d=e.position.getDistanceFrom(pos(lane.time[i],lane.value[i]));if(d<best){best=d;selected=i;}}
        if(e.getNumberOfClicks()>1)lane.value[selected]=0;select();}
    void mouseDrag(const MouseEvent& e)override{if(!dragging||e.getDistanceFromDragStart()<2)return;auto b=plot();float time=(e.position.x-b.getX())/b.getWidth();
        if(selected>0&&selected+1<lane.time.size())lane.time[selected]=jlimit(lane.time[selected-1]+.01f,lane.time[selected+1]-.01f,time);
        lane.value[selected]=std::round(jlimit(-limit(),limit(),limit()*(1-2*(e.position.y-b.getY())/b.getHeight()))*10)*.1f;select();}
    void mouseUp(const MouseEvent&)override{if(dragging){dragging=false;if(lane!=atPress)send();else select();}}
    bool keyPressed(const KeyPress& k)override{if(type==Lane::attack)return false;int code=k.getKeyCode();
        if(code==KeyPress::leftKey||code==KeyPress::rightKey){selected=(size_t)jlimit(0,(int)lane.time.size()-1,(int)selected+(code==KeyPress::leftKey?-1:1));select();return true;}
        if(code==KeyPress::deleteKey||code==KeyPress::backspaceKey){setPointOffset(0);return true;}
        if(code==KeyPress::upKey||code==KeyPress::downKey){float step=k.getModifiers().isShiftDown()?.1f:1.f;setPointOffset(lane.value[selected]+(code==KeyPress::upKey?step:-step));return true;}return false;}
private:
    Rectangle<float> plot()const{return getLocalBounds().toFloat().withTrimmedLeft(33).withTrimmedRight(16).withTrimmedTop(12).withTrimmedBottom(22);}
    Point<float> pos(float time,float v)const{auto b=plot();return {b.getX()+b.getWidth()*time,b.getCentreY()-v*b.getHeight()/(2*limit())};}
    void select(){if(picked)picked();repaint();}
    void send(){if(commit)commit();select();}
    void drawMeasurement(Graphics& g,Rectangle<float> b,Colour tint)const{
        auto& v=type==Lane::pitch?measured.pitchMidi:type==Lane::dynamics?measured.levelDb:measured.onset;
        float min=type==Lane::dynamics?-60.f:0.f,max=type==Lane::pitch?127.f:type==Lane::dynamics?0.f:1.f;
        if(type==Lane::pitch){float lo=128,hi=-1;for(auto val:v)if(val>=0&&std::isfinite(val)){lo=jmin(lo,val);hi=jmax(hi,val);}
            min=lo-2;max=std::max(lo+2,hi+2);if(hi<0)return;}
        Path trace;bool start=true;for(size_t i=0;i<v.size();++i){
            if(!std::isfinite(v[i])||(type==Lane::pitch&&v[i]<0)){start=true;continue;}
            Point<float> p{b.getX()+b.getWidth()*(float)i/(float)(v.size()-1),b.getBottom()-b.getHeight()*jlimit(0.f,1.f,(v[i]-min)/(max-min))};
            if(start)trace.startNewSubPath(p);else trace.lineTo(p);start=false;
        }g.setColour(tint.withAlpha(type==Lane::attack?.88f:.45f));g.strokePath(trace,PathStrokeType(type==Lane::attack?1.7f:1.15f));
    }
};
}
