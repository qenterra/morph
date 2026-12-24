#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace morphui::art {
using namespace juce;

// Original Morph action marks. Their 16-point outlines stay shared by both
// geometries and are parsed once, rather than loading an image per instance.
enum class Glyph { none,play,stop,folder,replace,clear,download,drag };
inline void drawGlyph(Graphics& g,Glyph glyph,Rectangle<float> box,Colour colour){
    if(glyph==Glyph::none)return;
    if(glyph==Glyph::drag){
        g.setColour(colour);
        for(float u:{.39f,.64f})for(float v:{.23f,.50f,.77f})
            g.fillEllipse(box.getX()+box.getWidth()*u-1.f,box.getY()+box.getHeight()*v-1.f,2.f,2.f);
        return;
    }
    const auto index=size_t(glyph)-1;
    static const std::array<Path,6> paths{
        Drawable::parseSVGPath("M6 4L12 8L6 12Z"),
        Drawable::parseSVGPath("M5 5H11V11H5Z"),
        Drawable::parseSVGPath("M2.5 5Q2.5 4 3.5 4H6L7.5 5.5H12.5Q13.5 5.5 13.5 6.5V11.5Q13.5 12.5 12.5 12.5H3.5Q2.5 12.5 2.5 11.5Z"),
        Drawable::parseSVGPath("M2.8 6.4A5.4 5.4 0 0 1 11.6 4.5L13 6M13 3.4V6H10.4M13.2 9.6A5.4 5.4 0 0 1 4.4 11.5L3 10M3 12.6V10H5.6"),
        Drawable::parseSVGPath("M4.6 4.6L11.4 11.4M4.6 11.4L11.4 4.6"),
        Drawable::parseSVGPath("M8 2.5V10M5.2 7.3L8 10.1L10.8 7.3M3.3 10.6V12.8Q3.3 13.5 4 13.5H12Q12.7 13.5 12.7 12.8V10.6"),

    };
    const auto scale=box.getWidth()/16.f;
    const auto position=AffineTransform::scale(scale).translated(box.getX(),box.getY());
    g.setColour(colour);
    if(glyph==Glyph::play||glyph==Glyph::stop)g.fillPath(paths[index],position);
    else g.strokePath(paths[index],PathStrokeType(1.25f*scale,PathStrokeType::curved,PathStrokeType::rounded),position);
}

}
