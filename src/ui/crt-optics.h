#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <span>

namespace morphui::crt {
struct Lens {
    juce::Rectangle<float> area;
    // Normalized electrical coordinates [-1, 1]; background graticule and real
    // envelope use precisely the same mapping. Labels and hit rectangles do not.
    juce::Point<float> project(float x,float y) const noexcept;
    juce::Path beam(float normalizedX) const;
};
juce::Path aperture(juce::Rectangle<float>);
Lens scopeLens(juce::Rectangle<float> glass);
void field(juce::Graphics&,const Lens&,bool highContrast,bool hasSignal);
void signal(juce::Graphics&,const Lens&,std::span<const float> lower,std::span<const float> upper,
            bool source,bool stale,bool highContrast);
juce::Colour highlight();
juce::Colour emptyLabel();
}
