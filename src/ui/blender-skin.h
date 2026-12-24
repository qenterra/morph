#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Rasterised offline in Blender. Hit-testing, accessibility and all signal paths
// stay native; the plugin never loads an external image, file or renderer.
namespace morphui::skin {
enum class Part { chassis900, chassis720, rail, badge, about,
    crtBody, crtEmpty, crtGlass, morphDial, outputDial,
    ledOff,ledReady,ledError,crtBodyRight,crtEmptyRight,crtGlassRight,phosphorAtlas,count };
const juce::Image& image(Part);
const char* filename(Part);
void draw(juce::Graphics&,Part,juce::Rectangle<float>,float opacity=1.f);
void cabinet(juce::Graphics&,juce::Rectangle<int>,bool compact);
void rail(juce::Graphics&,juce::Rectangle<int>);
void plate(juce::Graphics&,juce::Rectangle<int>);
// Every atlas cell is a Cycles render of the complete moving cap, including its print.
enum class Cap { playSource,playResult,stopSource,stopResult,load,replace,relink,clear,
                 save,about,close,stretch,loop,count };
enum class Finish { normal,selected,disabled };
const juce::Image& caps(Cap,Finish);
void drawCap(juce::Graphics&,juce::Rectangle<int>,Cap,Finish,float depth);
void drawDial(juce::Graphics&,juce::Rectangle<float>,Part,double value,float opacity);
void drawPhosphor(juce::Graphics&,juce::Rectangle<float>,int phase);
}
