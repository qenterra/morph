#pragma once
#include "components.h"
#include "../../ui/assets/instrument-keyboard-layout.h"
#include <map>
namespace morph::instrument::ui {
class Keybed final:public Component,public SettableTooltipClient{
    Image neutral=raster("instrument-keyboard.png"),down=raster("instrument-keys-down.png");
    std::array<bool,128> held{};
    std::map<int,int> contacts;
    int base_=48,cursor_=12;
    bool typing=false;
    static constexpr int typingId=-10;
public:
    std::function<void(int,bool,float)> play;
    std::function<void(int)> octaveChanged;
    Keybed(){identify(*this,"piano","Playable piano keyboard");setDescription("Left and right select a key; Space holds the selected note until released. Page Up or Down changes octave.");setTooltip(getDescription());setMouseClickGrabsKeyboardFocus(true);}
    ~Keybed()override{release();}
    void sync(const std::array<bool,128>& bits){if(bits!=held){held=bits;repaint();}}
    void octave(int delta){release();const int b=std::clamp(base_+12*delta,0,84);if(base_!=b){base_=b;if(octaveChanged)octaveChanged(base_);repaint();}}
    int base()const{return base_;}
    int offsetAt(Point<float> p)const{
        for(bool sharp:{true,false})for(const auto& k:morph::instrumentArt::keys)
            if(k.black==sharp && Rectangle<float>((float)k.hit.x,(float)k.hit.y,(float)k.hit.w,(float)k.hit.h).contains(p))return k.midiOffset;
        return -1;
    }
    void paint(Graphics& g)override{
        const auto bounds=getLocalBounds().toFloat();
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        if(neutral.isValid())g.drawImage(neutral,bounds,RectanglePlacement::stretchToFit);
        for(bool sharp:{false,true})for(const auto& k:morph::instrumentArt::keys){
            if(k.black!=sharp)continue;int n=base_+k.midiOffset;
            if(held[size_t(n)]||contactHolds(n))
                g.drawImage(down,k.dest.x,k.dest.y,k.dest.w,k.dest.h,k.atlas.x,k.atlas.y,k.atlas.w,k.atlas.h);
            if(k.midiOffset%12==0){
                words(g,noteName(n),{k.hit.x+1,90,k.hit.w-2,12},9,ink::dim,false,Justification::centred);
            }
            if(hasKeyboardFocus(false)&&k.midiOffset==cursor_){g.setColour(ink::accent);g.fillRoundedRectangle((float)k.hit.x+3,sharp?63.f:101.f,float(k.hit.w)-6,2,1);}
        }
    }
    void mouseDown(const MouseEvent& e)override{if(!e.mods.isLeftButtonDown())return;grabKeyboardFocus();pointer(e);}
    void mouseDrag(const MouseEvent& e)override{pointer(e);}
    void mouseUp(const MouseEvent& e)override{setContact(e.source.getIndex(),-1,0);}
    void focusLost(FocusChangeType)override{release();repaint();}
    void visibilityChanged()override{if(!isShowing())release();}
    void release(){
        auto active=contacts;contacts.clear();typing=false;
        std::array<bool,128> sent{};for(auto [id,n]:active){(void)id;if(!sent[size_t(n)]&&play){sent[size_t(n)]=true;play(n,false,0);}}
        if(!active.empty())repaint();
    }
    bool keyPressed(const KeyPress& k)override{
        if(k==KeyPress::pageUpKey||k==KeyPress::pageDownKey){octave(k==KeyPress::pageUpKey?1:-1);return true;}
        if(k==KeyPress::leftKey||k==KeyPress::rightKey){cursor_=jlimit(0,36,cursor_+(k==KeyPress::rightKey?1:-1));setTitle("Piano, "+noteName(base_+cursor_));repaint();return true;}
        if(k==KeyPress::spaceKey){if(!typing){typing=true;setContact(typingId,base_+cursor_,.8f);}return true;}return false;
    }
    bool keyStateChanged(bool)override{if(typing && !KeyPress::isKeyCurrentlyDown(KeyPress::spaceKey)){typing=false;setContact(typingId,-1,0);return true;}return false;}
    void setContact(int id,int note,float velocity){
        auto it=contacts.find(id);int old=it==contacts.end()?-1:it->second;if(note==old)return;
        if(old>=0){contacts.erase(id);if(!contactHolds(old)&&play)play(old,false,0);}
        if(note>=0&&note<=127){bool already=contactHolds(note);contacts[id]=note;if(!already&&play)play(note,true,jlimit(.04f,1.f,velocity));}
        repaint();
    }
private:
    bool contactHolds(int note)const{for(auto [id,n]:contacts){(void)id;if(n==note)return true;}return false;}
    void pointer(const MouseEvent& e){int off=offsetAt(e.position);if(off>=0)cursor_=off;
        bool black=off>=0&&(off%12==1||off%12==3||off%12==6||off%12==8||off%12==10);
        setContact(e.source.getIndex(),off<0?-1:base_+off,(e.position.y-14)/(black?53.f:90.f));}
};
}
