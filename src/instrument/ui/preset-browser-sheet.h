#pragma once
#include "preset-browser-style.h"

namespace morph::instrument::ui::patch {
class Sheet final:public Component{
public:
    enum Mode { closed, edit, batch, duplicate, question };
    std::function<void()> dismiss;
    Mode mode=closed;
    TextEditor name,author,category,bank,tags,notes;
    Action cancel,secondary,accept;
    std::function<void(preset::Metadata)> submitForm;
    std::function<void(int)> decision;
    String title,message,issue;
    preset::Metadata source;
    bool changed=false;

    Sheet(){
        setComponentID("preset-sheet");setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        for(auto* e:fields())addAndMakeVisible(e);
        setField(name,"name","Preset name",160);setField(author,"author","Preset author",160);
        setField(category,"category","Preset type",96);setField(bank,"bank","Preset bank",128);
        setField(tags,"tags","Tags separated by commas",1100);setField(notes,"notes","Preset notes",2048);
        notes.setMultiLine(true,true);notes.setJustification(Justification::topLeft);notes.setIndents(9,7);notes.setReturnKeyStartsNewLine(true);notes.setSelectAllWhenFocused(false);
        for(auto* e:fields()){e->onTextChange=[this]{changed=true;issue.clear();repaint();};}
        for(auto* e:{&name,&author,&category,&bank,&tags})e->onReturnKey=[this]{apply();};
        cancel.init(*this,"cancel","Cancel","Cancel",Action::plain);
        secondary.init(*this,"secondary","Alternate action","",Action::soft);
        accept.init(*this,"confirm","Confirm","Save",Action::primary);
        accept.onClick=[this]{apply();};secondary.onClick=[this]{auto f=decision;if(mode==question&&f)f(1);};
        cancel.onClick=[this]{auto f=decision;if(mode==question&&f)f(2);else if(dismiss)dismiss();};
        setVisible(false);
    }
    std::array<TextEditor*,6> fields(){return {&name,&author,&category,&bank,&tags,&notes};}
    void openForm(Mode m,String heading,preset::Metadata data,String verb,std::function<void(preset::Metadata)> cb){
        mode=m;title=heading;source=data;issue.clear();message.clear();decision=nullptr;submitForm=std::move(cb);
        name.setText(data.name,false);author.setText(data.author,false);category.setText(data.category,false);bank.setText(data.bank,false);
        tags.setText(data.tags.joinIntoString(", "),false);notes.setText(data.notes,false);
        category.setTextToShowWhenEmpty(m==batch?"Leave unchanged":"e.g. Bass",quiet);
        tags.setTextToShowWhenEmpty(m==batch?"Leave unchanged":"e.g. Analog, Bright",quiet);
        bank.setTextToShowWhenEmpty("Optional",quiet);notes.setTextToShowWhenEmpty("Optional",quiet);
        for(auto* e:fields())e->setVisible(m==edit||(m==batch&&(e==&category||e==&tags))||(m==duplicate&&e==&name));
        secondary.setVisible(false);accept.setButtonText(verb);accept.setTitle(verb);cancel.setButtonText("Cancel");
        show();changed=false;if(isShowing()&&getPeer())(m==batch?category:name).grabKeyboardFocus();
    }
    void ask(String heading,String body,String affirmative,String alternate,std::function<void(int)> cb){
        mode=question;title=heading;message=body;issue.clear();submitForm=nullptr;decision=std::move(cb);
        for(auto*e:fields())e->setVisible(false);
        accept.setButtonText(affirmative);accept.setTitle(affirmative);cancel.setButtonText("Cancel");
        secondary.setButtonText(alternate);secondary.setTitle(alternate);secondary.setVisible(alternate.isNotEmpty());show();
        if(isShowing()&&getPeer())cancel.grabKeyboardFocus();
    }
    void hide(){mode=closed;setVisible(false);decision=nullptr;submitForm=nullptr;}
    void apply(){
        if(mode==question){auto f=decision;if(f)f(0);return;}
        if(mode==closed)return;
        auto m=source;m.name=name.getText().trim();m.author=author.getText().trim();m.category=category.getText().trim();
        m.bank=bank.getText().trim();m.notes=notes.getText().trim();m.tags=StringArray::fromTokens(tags.getText(),",","");m.tags.trim();m.tags.removeEmptyStrings();m.tags.removeDuplicates(true);
        if(mode!=batch&&m.name.isEmpty()){issue="Enter a preset name.";if(getPeer())name.grabKeyboardFocus();repaint();return;}
        if(mode==batch&&m.category.isEmpty()&&m.tags.isEmpty()){issue="Enter a type or tags to update.";repaint();return;}
        auto f=submitForm;if(f)f(std::move(m));
    }
    bool keyPressed(const KeyPress& k)override{if(k==KeyPress::escapeKey){auto f=cancel.onClick;if(f)f();return true;}return false;}
    void resized()override{
        const auto r=card();auto left=r.getX()+30,top=r.getY()+62,w=r.getWidth()-60;
        auto row=[&](TextEditor& e,int x,int y,int width,int h=34){e.setBounds(x,y+21,width,h);};
        if(mode==edit){row(name,left,top,w);row(author,left,top+63,w/2-8);row(category,left+w/2+8,top+63,w-w/2-8);
            row(bank,left,top+126,w/2-8);row(tags,left+w/2+8,top+126,w-w/2-8);row(notes,left,top+189,w,58);}
        if(mode==batch){row(category,left,top,w);row(tags,left,top+63,w);}
        if(mode==duplicate)row(name,left,top,w);
        auto footer=r.getBottom()-56;
        accept.setBounds(r.getRight()-150,footer,120,36);secondary.setBounds(r.getRight()-281,footer,120,36);
        cancel.setBounds(left,footer,86,36);
    }
    void paint(Graphics& g)override{
        g.fillAll(Colour(0xbc111013));auto r=card();g.setColour(rail);g.fillRoundedRectangle(r.toFloat(),8);outline(g,r.toFloat(),rule,8);
        text(g,title,r.reduced(30,0).withY(r.getY()+15).withHeight(35),22,type,true);
        if(mode==question){g.setColour(sub);g.setFont(font(16));g.drawFittedText(message,r.reduced(30,0).withY(r.getY()+83).withHeight(76),Justification::topLeft,3,1.f);}
        else{
            for(auto p:std::array<std::pair<TextEditor*,String>,6>{{{&name,"Name"},{&author,"Author"},{&category,"Type"},{&bank,"Bank"},{&tags,"Tags"},{&notes,"Notes"}}}){
                if(p.first->isVisible())text(g,p.second,p.first->getBounds().translated(0,-23).withHeight(20),13.5f,sub,true);}
        }
        if(issue.isNotEmpty())text(g,issue,{r.getX()+30,r.getBottom()-100,r.getWidth()-60,23},14,amber);
        else if(mode==edit)text(g,"Both source samples are stored with the preset.",{r.getX()+30,r.getBottom()-98,r.getWidth()-60,25},13,sub);
        g.setColour(rule);g.drawHorizontalLine(r.getBottom()-68,(float)r.getX()+30,(float)r.getRight()-30);
    }
private:
    Rectangle<int> card()const{
        int h=mode==edit?438:mode==batch?318:mode==question?224:234;
        return getLocalBounds().withSizeKeepingCentre(jmin(570,getWidth()-48),h);
    }
    void show(){setVisible(true);toFront(false);setName(title);setTitle(title);resized();repaint();}
};

class Header final:public Component{
public:
    Action browser,previous,next,favorite,save,menu;
    Header(){
        setComponentID("preset-header");setTitle("Presets");setName("Presets");
        browser.init(*this,"open","Open preset browser","Init",Action::deck,Glyph::library);
        previous.init(*this,"previous","Load previous preset","",Action::plain,Glyph::back);
        next.init(*this,"next","Load next preset","",Action::plain,Glyph::forward);
        favorite.init(*this,"header-favorite","Add current preset to favorites","",Action::plain,Glyph::star);
        save.init(*this,"header-save","Save current preset","Save",Action::deck);
        menu.init(*this,"header-menu","Preset options","",Action::plain,Glyph::menu);
        for(auto*b:{&browser,&previous,&next,&favorite,&save,&menu})b->light=true;
    }
    void resized()override{
        auto r=getLocalBounds();previous.setBounds(r.removeFromLeft(31));browser.setBounds(r.removeFromLeft(r.getWidth()-197).reduced(1,2));
        next.setBounds(r.removeFromLeft(31));favorite.setBounds(r.removeFromLeft(34));r.removeFromLeft(12);
        save.setBounds(r.removeFromLeft(68).reduced(1,2));menu.setBounds(r.removeFromLeft(35));
    }
};
} // namespace morph::instrument::ui::patch
