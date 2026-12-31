#pragma once
#include "components.h"

namespace morph::instrument::ui {
// Digital ink is drawn at the control's logical resolution, never baked into the
// chassis or scaled to squeeze a string into a smaller rectangle.
namespace deck {
inline const Colour field {0xfff0ece3}, line {0xffaaa394}, active {0xff675076}, selected {0xffcebed4};
inline void plate(Graphics& g,Rectangle<float> box,float radius=3.5f){
    g.setColour(field.withAlpha(.82f));g.fillRoundedRectangle(box,radius);
    g.setColour(line);g.drawRoundedRectangle(box.reduced(.45f),radius,.9f);
}
inline void divider(Graphics& g,int x,int y,int bottom){
    g.setColour(ink::line.withAlpha(.44f));g.drawVerticalLine(x,(float)y,(float)bottom);
}
}
class DigitalButton:public TextButton {
public:
    bool segment=false;
    // The full caption is the link target. Paint label and chain from the same
    // rectangle so the optical centre and effective target cannot drift apart.
    String chainCaption;
    void setup(String id,String text,String tip){
        identify(*this,id,text);setButtonText(text);setTooltip(tip);setDescription(tip);
        setMouseClickGrabsKeyboardFocus(true);setRepaintsOnMouseActivity(true);
    }
    void active(bool on){setToggleState(on,dontSendNotification);}
    void paintButton(Graphics& g,bool over,bool down)override {
        auto b=getLocalBounds().toFloat();
        if(chainCaption.isNotEmpty()){
            const bool joined=getToggleState();
            const auto face=font(13.f);
            const float nameWidth=GlyphArrangement::getStringWidth(face,chainCaption);
            constexpr float gap=5.f,iconWidth=17.f;
            const float x=b.getCentreX()-(nameWidth+gap+iconWidth)*.5f;
            const auto centre=Point<float>{x+nameWidth+gap+iconWidth*.5f,b.getCentreY()};
            if((over||down)&&isEnabled()){
                g.setColour(deck::active.withAlpha(down?.15f:.08f));
                g.fillRoundedRectangle(b.reduced(1.f),4.f);
            }
            g.setColour(isEnabled()?ink::text:ink::mute);g.setFont(face);
            g.drawText(chainCaption,Rectangle<float>{x-1,b.getY(),nameWidth+2,b.getHeight()},
                       Justification::centred,false);
            Path end;
            end.startNewSubPath(-.75f,-3);end.lineTo(-4,-3);
            end.cubicTo(-8,-3,-8,3,-4,3);end.lineTo(-.75f,3);
            const float split=joined?0.f:1.55f;
            Path links;links.addPath(end,AffineTransform::translation(-split,0.f));
            links.addPath(end,AffineTransform::scale(-1.f,1.f).translated(split,0.f));
            if(joined){links.startNewSubPath(-3.2f,0);links.lineTo(3.2f,0);}
            g.setColour(!isEnabled()?ink::mute:joined?deck::active:ink::sub);
            g.strokePath(links,PathStrokeType(1.6f,PathStrokeType::curved,PathStrokeType::rounded),
                         AffineTransform::rotation(-.57f).translated(centre.x,centre.y));
        }else{
            if(!segment)deck::plate(g,b.reduced(.5f));
            if(getToggleState()||down||(over&&isEnabled())){
                g.setColour(getToggleState()?deck::selected:ink::text.withAlpha(down?.12f:.055f));
                g.fillRoundedRectangle(b.reduced(1.3f),2.6f);
            }
            words(g,getButtonText(),getLocalBounds().reduced(3,0),12.8f,
                  !isEnabled()?ink::mute:getToggleState()?deck::active:ink::text,false,Justification::centred);
        }
        morphui::focus(*this,g,3);
    }
};
class ChoiceStrip final:public Component {
    OwnedArray<DigitalButton> buttons;
    std::vector<int> weights;
public:
    // Each option is a real keyboard- and accessibility-operable button.
    void setup(String id,String title,std::initializer_list<std::pair<String,int>> options){
        setComponentID(id);setName(title);setTitle(title);
        int i=0;
        for(auto& [caption,weight]:options){
            auto& b=*buttons.add(new DigitalButton);weights.push_back(weight);b.segment=true;
            b.setup(id+"-"+String(i),caption,title+": "+caption);b.setToggleable(true);
            b.setTitle(title+": "+caption);addAndMakeVisible(b);
            b.onClick=[this,index=i]{if(onChoice)onChoice(index);};++i;
        }
    }
    DigitalButton& option(int i){return *buttons[i];}
    std::function<void(int)> onChoice;
    void select(int selected){for(int i=0;i<buttons.size();++i)buttons[i]->active(i==selected);}
    void resized()override{
        int sum=0,past=0,left=0;for(int w:weights)sum+=w;
        for(int i=0;i<buttons.size();++i){past+=weights[(size_t)i];auto right=roundToInt(double(getWidth())*past/sum);
            buttons[i]->setBounds(left,0,right-left,getHeight());left=right;}
    }
    void paint(Graphics& g)override{
        deck::plate(g,getLocalBounds().toFloat().reduced(.3f));
        for(int i=1;i<buttons.size();++i)deck::divider(g,buttons[i]->getX(),4,getHeight()-4);
    }
};
// Numeric fields support drag, mouse wheel, keyboard steps and typed entry. A
// plain numeric editor edits the underlying unit (e.g. MIDI note), not its label.
class NumberField final:public Slider {
    Label entry;
    void beginEntry(){
        if(!isEnabled()||entry.isBeingEdited())return;
        entry.setText(String(getValue(),getNumDecimalPlacesToDisplay()),dontSendNotification);
        entry.setVisible(true);entry.showEditor();
    }
public:
    void setup(String id,String title,double low,double high,double step){
        identify(*this,id,title);setRange(low,high,step);setSliderStyle(Slider::RotaryVerticalDrag);
        setTextBoxStyle(NoTextBox,false,0,0);setMouseClickGrabsKeyboardFocus(true);
        setTooltip(title+". Drag to adjust, double-click or press Return for numeric entry.");
        setDescription(getTooltip());setRepaintsOnMouseActivity(true);
        addChildComponent(entry);entry.setJustificationType(Justification::centred);entry.setEditable(false,true,false);
        entry.setTitle(title+" numeric value");entry.setFont(font(12.8f));entry.setMinimumHorizontalScale(1);
        entry.onEditorShow=[this]{if(auto* e=entry.getCurrentTextEditor()){e->setInputRestrictions(16,"0123456789.+-");e->selectAll();}};
        entry.onTextChange=[this]{auto t=entry.getText().trim();if(t.isNotEmpty()&&t.containsAnyOf("0123456789"))setValue(t.getDoubleValue(),sendNotificationSync);};
        entry.onEditorHide=[this]{entry.setVisible(false);if(isShowing())grabKeyboardFocus();};
    }
    void resized()override{Slider::resized();entry.setBounds(getLocalBounds());}
    void mouseDoubleClick(const MouseEvent&)override{beginEntry();}
    bool keyPressed(const KeyPress& k)override{
        if(k==KeyPress::returnKey){beginEntry();return true;}return Slider::keyPressed(k);
    }
    void paint(Graphics& g)override{
        deck::plate(g,getLocalBounds().toFloat().reduced(.4f),3);
        if(!isEnabled()){g.setColour(ink::line.withAlpha(.25f));g.fillRoundedRectangle(getLocalBounds().toFloat(),3);}
        words(g,getTextFromValue(getValue()),getLocalBounds().reduced(2,0),12.8f,isEnabled()?ink::text:ink::mute,true,Justification::centred);
        morphui::focus(*this,g,3);
    }
};
}
