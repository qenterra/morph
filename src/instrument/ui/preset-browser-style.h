#pragma once
#include "components.h"
#include "../presets/library.h"
#include <mutex>
#include <deque>
#include <set>

namespace morph::instrument::ui::patch {
using namespace juce;
inline const Colour ground{0xff201f22}, rail{0xff27262a}, field{0xff343238}, high{0xff423d47};
inline const Colour type{0xfff1ede5}, sub{0xffc7c1c6}, quiet{0xffada6ae}, rule{0xff49464c};
inline const Colour lavender{0xffd5b9df}, activeFill{0xff453c48}, amber{0xffe6b29a};
inline void text(Graphics& g,String s,Rectangle<int> r,float size,Colour colour,bool bold=false,Justification align=Justification::centredLeft){
    words(g,s,r,size,colour,bold,align);
}
inline constexpr float controlRadius=4.f;
inline void outline(Graphics& g,Rectangle<float> r,Colour c,float radius=4.f){
    g.setColour(c);g.drawRoundedRectangle(r.reduced(.5f),radius,1);
}
enum class Glyph { none, star, back, forward, menu, library, close, search, play, down, drag };
inline void glyph(Graphics& g,Glyph kind,Rectangle<float> rect,Colour tint,bool fill=false){
    if(kind==Glyph::none)return;
    Path p;
    switch(kind){
        case Glyph::star:p.addStar({8,8.5f},5,3.8f,7.f,0.f);break;
        case Glyph::back:p.startNewSubPath(10,3);p.lineTo(5,8);p.lineTo(10,13);break;
        case Glyph::forward:p.startNewSubPath(6,3);p.lineTo(11,8);p.lineTo(6,13);break;
        case Glyph::down:p.startNewSubPath(3,6);p.lineTo(8,11);p.lineTo(13,6);break;
        case Glyph::menu:for(float x:{3.f,8.f,13.f})p.addEllipse(x-1.1f,6.9f,2.2f,2.2f);fill=true;break;
        case Glyph::library:for(float x:{2.f,6.f,10.f}){p.startNewSubPath(x,2.5f);p.lineTo(x,13.3f);}p.startNewSubPath(12,3);p.lineTo(15.f,12.8f);break;
        case Glyph::close:p.startNewSubPath(3,3);p.lineTo(13,13);p.startNewSubPath(13,3);p.lineTo(3,13);break;
        case Glyph::search:p.addEllipse(1,1,10,10);p.startNewSubPath(10,10);p.lineTo(15,15);break;
        case Glyph::play:p.addTriangle(4,2,14,8,4,14);break;
        case Glyph::drag:for(float x:{5.f,11.f})for(float y:{3.f,8.f,13.f})p.addEllipse(x-1,y-1,2,2);fill=true;break;
        default:break;
    }
    p.applyTransform(AffineTransform::scale(rect.getWidth()/16.f,rect.getHeight()/16.f).translated(rect.getX(),rect.getY()));
    g.setColour(tint);
    if(fill)g.fillPath(p);else g.strokePath(p,PathStrokeType(1.45f,PathStrokeType::curved,PathStrokeType::rounded));
}

// Real JUCE buttons retain keyboard/accessibility actions; paint only their surface.
class Action final:public Button {
public:
    enum Style{plain,soft,primary,side,deck,heading};
    Style style=soft;Glyph icon=Glyph::none;bool selected=false,ascending=false,light=false;
    Action():Button({}){}
    void init(Component& parent,String id,String name,String caption,Style kind=soft,Glyph g=Glyph::none){
        style=kind;icon=g;identify(*this,"preset-"+id,name);setButtonText(caption);setTooltip(name);
        setMouseCursor(MouseCursor::PointingHandCursor);parent.addAndMakeVisible(*this);
    }
    void mark(bool value){if(selected!=value){selected=value;repaint();}}
    void paintButton(Graphics& g,bool over,bool pressed)override{
        const auto bounds=getLocalBounds().toFloat();
        bool hot=over||pressed;Colour fill=Colours::transparentBlack,fg=light?ink::text:type;
        if(style==primary){fill=lavender;fg=ground;}
        if(style==soft){fill=selected?activeFill:field;if(selected)fg=lavender;}
        if(style==deck)fill=light?Colour(0xffe8e2d9):field;
        if(style==side&&selected){fill=activeFill;fg=lavender;}
        if((style==plain||style==heading)&&selected)fg=light?ink::text:lavender;
        if(hot&&isEnabled())fill=fill.isTransparent()?(light?Colours::black:Colours::white).withAlpha(.07f):fill.brighter(.11f);
        if(!isEnabled()){
            if(style==primary){fill=field;fg=quiet;}
            else{fg=fg.withMultipliedAlpha(.44f);fill=fill.withMultipliedAlpha(.6f);}
        }
        g.setColour(fill);g.fillRoundedRectangle(bounds.reduced(.5f),style==heading?0.f:controlRadius);
        if(style==deck)outline(g,bounds,ink::line.withAlpha(.6f));
        auto r=getLocalBounds().reduced(8,0);
        const bool alignLeft=style==heading||style==side||icon==Glyph::library;
        float sz=style==deck?14.f:style==heading?13.f:14.5f;
        if(icon!=Glyph::none){
            const bool only=getButtonText().isEmpty();
            if(!only&&!alignLeft){
                // Center the glyph and caption together, not the glyph in one column and the text in another.
                const int captionWidth=GlyphArrangement::getStringWidthInt(font(sz,style==primary||selected),getButtonText());
                r=r.withSizeKeepingCentre(jmin(r.getWidth(),15+6+captionWidth+2),r.getHeight());
            }
            const auto iconBox=only?r:r.removeFromLeft(alignLeft?20:15);
            glyph(g,icon,iconBox.toFloat().withSizeKeepingCentre(15,15),fg,icon==Glyph::star&&selected);
            if(!only&&!alignLeft)r.removeFromLeft(6);
        }
        if(style==heading&&selected){auto arrow=r.removeFromRight(18);auto y=arrow.getCentreY();Path p;
            p.startNewSubPath((float)arrow.getX()+3,y+(ascending?2:-2));p.lineTo((float)arrow.getX()+7,y+(ascending?-2:2));p.lineTo((float)arrow.getX()+11,y+(ascending?2:-2));g.setColour(fg);g.strokePath(p,PathStrokeType(1.25f));}
        patch::text(g,getButtonText(),r,sz,fg,style==primary||style==heading||selected,alignLeft?Justification::centredLeft:Justification::centred);
        if(hasKeyboardFocus(true)){g.setColour(light?ink::text:style==primary?ground:lavender);g.drawRoundedRectangle(bounds.reduced(2),3,1.3f);}
    }
};
class Skin final:public LookAndFeel_V4 {
public:
    Skin(){
        setColour(TextEditor::backgroundColourId,field);setColour(TextEditor::outlineColourId,rule);
        setColour(TextEditor::focusedOutlineColourId,lavender);setColour(TextEditor::textColourId,type);
        setColour(TextEditor::highlightColourId,Colour(0xff6d5978));setColour(TextEditor::highlightedTextColourId,type);
        setColour(CaretComponent::caretColourId,lavender);setColour(ComboBox::backgroundColourId,field);
        setColour(ComboBox::outlineColourId,rule);setColour(ComboBox::textColourId,type);setColour(ComboBox::arrowColourId,sub);
        setColour(PopupMenu::backgroundColourId,rail);setColour(PopupMenu::textColourId,type);
        setColour(PopupMenu::highlightedBackgroundColourId,activeFill);setColour(PopupMenu::highlightedTextColourId,lavender);
        setColour(ScrollBar::thumbColourId,Colour(0xff726b76));setColour(ListBox::backgroundColourId,ground);
    }
    void fillTextEditorBackground(Graphics& g,int w,int h,TextEditor& e)override{
        g.setColour(e.findColour(TextEditor::backgroundColourId));
        g.fillRoundedRectangle(Rectangle<int>(w,h).toFloat().reduced(.5f),controlRadius);
    }
    void drawTextEditorOutline(Graphics& g,int w,int h,TextEditor& e)override{
        outline(g,Rectangle<int>(w,h).toFloat(),e.findColour(e.hasKeyboardFocus(true)
            ?TextEditor::focusedOutlineColourId:TextEditor::outlineColourId),controlRadius);
    }
    void drawComboBox(Graphics& g,int w,int h,bool down,int,int,int,int,ComboBox& box)override{
        auto bounds=Rectangle<int>(w,h).toFloat();
        g.setColour((down?high:field).withMultipliedAlpha(box.isEnabled()?1.f:.55f));
        g.fillRoundedRectangle(bounds.reduced(.5f),controlRadius);
        outline(g,bounds,box.hasKeyboardFocus(true)?lavender:rule,controlRadius);
        glyph(g,Glyph::down,bounds.removeFromRight(32).withSizeKeepingCentre(13,13),box.isEnabled()?sub:quiet);
    }
    void positionComboBoxText(ComboBox& box,Label& label)override{
        label.setBounds(9,0,jmax(0,box.getWidth()-39),box.getHeight());
        label.setBorderSize({});label.setMinimumHorizontalScale(1.f);label.setFont(getComboBoxFont(box));
    }
    Font getComboBoxFont(ComboBox&)override{return font(14);}
    Font getPopupMenuFont()override{return font(14);}
};
inline void setField(TextEditor& x,String id,String title,int maxChars){
    identify(x,"preset-"+id,title);x.setFont(font(15));x.setMultiLine(false);x.setInputRestrictions(maxChars);
    x.setJustification(Justification::centredLeft);x.setIndents(9,0);x.setSelectAllWhenFocused(true);x.setScrollbarsShown(true);
}
// The work queue owns no editor/processor lifetime. Completed closures execute
// only while the matching editor polls its live mailbox on the message thread.
struct Mailbox{std::mutex mutex;std::deque<std::function<void()>> results;};
inline ThreadPool& io(){static ThreadPool queue(1);return queue;}
template<class Work,class Done>
void schedule(const std::shared_ptr<Mailbox>& owner,Work work,Done done,bool committedWrite=false){
    io().addJob([mail=std::weak_ptr<Mailbox>(owner),job=std::move(work),completion=std::move(done),committedWrite]() mutable {
        // Explicit disk transactions must finish even when the host destroys its editor.
        // The worker never touches a destroyed processor or delivers into a closed UI.
        if(!committedWrite&&mail.expired())return;
        auto value=job();if(auto alive=mail.lock()){
            std::lock_guard lock(alive->mutex);
            alive->results.emplace_back([finish=std::move(completion),v=std::move(value)]()mutable{finish(std::move(v));});
        }
    });
}
inline void deliver(const std::shared_ptr<Mailbox>& box){
    std::deque<std::function<void()>> local;{std::lock_guard lock(box->mutex);local.swap(box->results);}
    for(auto& f:local)f();
}
} // namespace morph::instrument::ui::patch
