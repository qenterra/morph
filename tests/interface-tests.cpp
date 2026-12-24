#include "../src/engine/morph-processor.h"
#include <array>
#include <iostream>
#include <stdexcept>
#include <set>
using namespace juce;
static Component* find(Component& parent,const String& id){for(auto* child:parent.getChildren()){if(child->getComponentID()==id)return child;if(auto* hit=find(*child,id))return hit;}return nullptr;}
static void check(bool result,const char* why){if(!result)throw std::runtime_error(why);}
int main(int argc,char** argv){try{
    ScopedJuceInitialiser_GUI gui;MorphProcessor p;p.prepareToPlay(48000,256);
    std::unique_ptr<AudioProcessorEditor> editor(p.createEditor());check(editor!=nullptr,"Editor unavailable");
    for(auto size:{Point<int>{720,520},Point<int>{900,600},Point<int>{1480,1000}}){
        editor->setSize(size.x,size.y);
        std::vector<Rectangle<int>> boxes;
        for(auto id:{"about","source-play-0","load-0","clear-0","source-wave-0","source-play-1","load-1","clear-1","source-wave-1","morph","output","stretch","loop","result-play-0","result-play-1","export-0","export-1","result-wave-0","result-wave-1"}){
            auto* c=find(*editor,id);check(c&&c->isVisible(),"Missing visible control");
            auto bounds=editor->getLocalArea(c,c->getLocalBounds());check(editor->getLocalBounds().contains(bounds),"Control outside editor");
            for(auto b:boxes)check(!b.intersects(bounds),"Overlapping controls");boxes.push_back(bounds);
            check(c->getTitle().isNotEmpty(),"Missing accessibility title");
        }
        check(p.getTotalNumInputChannels()==0 && p.getTotalNumOutputChannels()==2 && !p.acceptsMidi() && !p.producesMidi(),"Unexpected routing");
    }
    if(argc>1){
        editor->setSize(900,600);auto png=editor->createComponentSnapshot(editor->getLocalBounds(),true,2.f);
        File f(String::fromUTF8(argv[1]));auto out=f.createOutputStream();check(out!=nullptr,"Screenshot destination");out->setPosition(0);out->truncate();
        check(PNGImageFormat().writeImageToStream(png,*out),"Could not write screenshot");
    }
    MemoryBlock state;p.getStateInformation(state);auto xml=p.getXmlFromBinary(state.getData(),int(state.getSize()));
    check(xml!=nullptr&&xml->getNumAttributes()==4,"Unexpected serialized controls");check(xml->hasTagName("QenTerraMorph"),"Unexpected state type");
    xml->setAttribute("obsoleteFeature",1);xml->setAttribute("morph",37.);MemoryBlock old;p.copyXmlToBinary(*xml,old);p.setStateInformation(old.getData(),int(old.getSize()));
    check(p.snapshot().morphPercent==37.f,"Parameter restoration failed");std::cout<<"Native editor geometry, routing, and state passed.\n";return 0;
}catch(const std::exception& ex){std::cerr<<ex.what()<<'\n';return 1;}}
