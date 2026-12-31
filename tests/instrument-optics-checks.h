#pragma once
#include "../src/instrument/ui/envelope.h"
#include <stdexcept>

inline void morphOpticsChecks(juce::File output = {}) {
    using namespace juce;
    namespace ui=morph::instrument::ui;
    const auto check=[](bool pass,const char* why){if(!pass)throw std::runtime_error(why);};
    constexpr int width=397,height=101;
    const ui::optics::Lens lens{{0,0,width,height}};
    // The mask sits inside the *measured* bezel, not at the widget border.
    const auto path=lens.aperture();
    check(!path.contains(4,50)&&!path.contains(197,10)&&path.contains(197,50),"CRT aperture registration");
    for(int x=0;x<=50;++x)for(int y=0;y<=30;++y){
        Point<float> uv{x/50.f,y/30.f};auto p=lens.project(uv);
        check(lens.unproject(p).getDistanceFrom(uv)<1.e-5f,"CRT pointer inverse");
    }
    const auto put=[](const Image& image,const File& dir,String name){
        if(dir==File{})return;
        if(!dir.createDirectory())throw std::runtime_error("CRT capture directory");
        auto dest=dir.getChildFile(name+".png");FileOutputStream stream(dest);
        if(!stream.openedOk()||!stream.setPosition(0)||stream.truncate().failed()||
           !PNGImageFormat{}.writeImageToStream(image,stream))throw std::runtime_error("CRT capture write");
    };
    for(float scale:{.75f,1.f,1.75f}){
        const int W=int(std::ceil(width*scale)),H=int(std::ceil(height*scale));
        Image mask(Image::ARGB,W,H,true,SoftwareImageType{});
        {Graphics g(mask);g.addTransform(AffineTransform::scale(scale));g.setColour(Colours::white);g.fillPath(path);}
        for(int variant=0;variant<3;variant++){
            ui::Scope scope(variant==1,variant==2);ui::Envelope env;
            scope.setBounds(0,0,width,height);env.setBounds(scope.getBounds());
            scope.underEnvelope=variant==2;scope.wave.valid=true;
            env.values.sustain=.65f;
            for(size_t i=0;i<scope.wave.lo.size();++i){
                // Deliberately include over-range, rail-to-rail, uniform and asymmetric bins.
                auto f=float(i)/float(scope.wave.lo.size()-1);
                float top=variant==0?1.5f:variant==1?(i%2?.05f:1.6f):.32f+.12f*std::cos(24.f*f);
                float bottom=variant==0?-1.5f:variant==1?-(i%3?.14f:2.f):-.09f-.24f*std::abs(std::sin(51.f*f));
                scope.wave.lo[i]=bottom;scope.wave.hi[i]=top;
            }
            auto render=[&]{
                Image frame(Image::ARGB,W,H,true,SoftwareImageType{});
                Graphics g(frame);g.addTransform(AffineTransform::scale(scale));scope.paint(g);
                if(variant==2)env.paint(g);
                return frame;
            };
            auto active=render();
            put(active,output,"crt-"+String(variant)+"-"+String(roundToInt(100*scale)));
            if(variant==2){
                scope.underEnvelope=false;
                Image noEnvelope(Image::ARGB,W,H,true,SoftwareImageType{});
                {Graphics g(noEnvelope);g.addTransform(AffineTransform::scale(scale));scope.paint(g);}
                int changed=0,escaped=0;
                for(int y=0;y<H;++y)for(int x=0;x<W;++x){
                    if(active.getPixelAt(x,y)==noEnvelope.getPixelAt(x,y))continue;
                    ++changed;if(mask.getPixelAt(x,y).getAlpha()==0)++escaped;
                }
                check(changed>W,"Missing AHDSR overlay");
                check(escaped==0,"AHDSR trace, handles or label escaped glass");
                scope.underEnvelope=true;
            }
            scope.wave.lo.fill(0);scope.wave.hi.fill(0);
            auto silent=render();int changed=0,escaped=0;
            for(int y=0;y<H;++y)for(int x=0;x<W;++x){
                if(active.getPixelAt(x,y)==silent.getPixelAt(x,y))continue;
                ++changed;if(mask.getPixelAt(x,y).getAlpha()==0)++escaped;
            }
            check(changed>W,"Missing measured CRT waveform");
            check(escaped==0,"Beam differs outside calibrated glass at a tested scale");
        }
        // Physical display scaling is applied by the parent surface, not by
        // changing stage ranges; JUCE local-area inversion supplies event coordinates.
        Component parent;ui::Envelope env;parent.addAndMakeVisible(env);
        env.setBounds(37,13,width,height);env.setTransform(AffineTransform::scale(scale));
        env.values.sustain=.6f;const auto initial=env.values;
        for(int n=0;n<ui::Envelope::count;++n){
            env.values=initial;auto anchor=env.points()[size_t(n)];
            auto inParent=[&](Point<float> p){return parent.getLocalPoint(&env,p);};
            auto at=[&](Point<float> p,bool drag){
                auto local=env.getLocalPoint(&parent,inParent(p));auto now=Time::getCurrentTime();
                return MouseEvent(Desktop::getInstance().getMainMouseSource(),local,ModifierKeys(ModifierKeys::leftButtonModifier),
                                  1,0,0,0,0,&env,&env,now,anchor,now,1,drag);
            };
            env.mouseDown(at(anchor,false));check(env.selected==n,"Displayed envelope handle misses at host zoom");
            auto uv=lens.unproject(anchor);
            if(n<4)uv.x+=.018f;
            if(n==2||n>=4)uv.y+=.035f;
            auto dest=lens.project(uv);
            env.mouseDrag(at(dest,true));auto cursor=env.points()[size_t(n)];
            // Curvature changes move the midpoint with fixed stage times. A
            // stage vertex follows both visible dimensions that it actually edits.
            check(cursor.getDistanceFrom(dest)<.02f,"Optical drag departed from displayed handle");
            auto parameter=[&]{
                switch(n){case 0:return env.values.attack;case 1:return env.values.hold;
                          case 2:return env.values.decay;case 3:return env.values.release;
                          default:return env.curve(n);}
            };
            const auto prior=parameter();env.keyPressed(KeyPress(KeyPress::rightKey));
            check(parameter()>prior,"Keyboard stage/curve gesture lost");
            if(n==2){const auto level=env.values.sustain;env.keyPressed(KeyPress(KeyPress::downKey));
                     check(env.values.sustain<level,"Keyboard sustain gesture lost");}

        }
        auto blank=Point<int>{2,2};check(!env.hitTest(blank.x,blank.y)&&env.hitTest(width/2,height/2),"Bezel receives envelope hits");
    }
}
