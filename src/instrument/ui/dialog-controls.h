#pragma once
#include "components.h"

namespace morph::instrument::ui::dialog {
inline const Colour field {0xfff8f6f0}, edge {0xffb6b0a5}, accent {0xff675076},
                    selected {0xffded2e1}, action {0xff405843};

// Paper overlays sit above the physical cabinet. Keep native button, slider,
// text-entry and menu behaviour; only their rendering changes here.
class Button final : public TextButton {
public:
    bool primary = false;
    void setup(String id, String text, String tip) {
        identify(*this, id, text);
        setButtonText(text); setTooltip(tip); setDescription(tip);
        setMouseClickGrabsKeyboardFocus(true); setRepaintsOnMouseActivity(true);
    }
    void active(bool on) { setToggleState(on, dontSendNotification); }
    void paintButton(Graphics& g, bool hover, bool down) override {
        const auto b = getLocalBounds().toFloat().reduced(.6f);
        const bool on = getToggleState(), enabled = isEnabled();
        auto fill = primary && enabled ? action : on ? selected : field;
        if (enabled && (down || hover)) fill = fill.interpolatedWith(ink::text, down ? .13f : .055f);
        g.setColour(fill); g.fillRoundedRectangle(b, 4.f);
        g.setColour(primary && enabled ? action : on ? accent : edge);
        g.drawRoundedRectangle(b, 4.f, 1.f);
        const auto textColour = !enabled ? ink::mute : primary ? Colours::white : on ? accent : ink::text;
        words(g, getButtonText(), getLocalBounds().reduced(5, 0), 13.5f, textColour, primary || on,
              Justification::centred);
        if (hasKeyboardFocus(false)) {
            g.setColour(primary && enabled ? Colours::white : accent);
            g.drawRoundedRectangle(b.reduced(2.f), 2.f, 1.4f);
        }
    }
};

class FormLook final : public LookAndFeel_V4 {
public:
    void drawLinearSlider(Graphics& g, int x, int y, int width, int height, float position,
                          float, float, Slider::SliderStyle, Slider& s) override {
        const auto cy = y + height * .5f;
        const auto pos = jlimit(float(x), float(x + width), position);
        const bool enabled = s.isEnabled();
        g.setColour(edge); g.fillRoundedRectangle(float(x), cy - 1.5f, float(width), 3.f, 1.5f);
        g.setColour(enabled ? accent : edge.darker(.12f));
        g.fillRoundedRectangle(float(x), cy - 1.5f, pos - x, 3.f, 1.5f);
        const float radius = s.isMouseOverOrDragging() && enabled ? 6.1f : 5.3f;
        const auto handle = Rectangle<float>(2*radius, 2*radius).withCentre({pos, cy});
        g.setColour(enabled ? field : ink::raised); g.fillEllipse(handle);
        g.setColour(enabled ? accent : ink::mute); g.drawEllipse(handle, 1.45f);
        if (s.hasKeyboardFocus(false)) {
            g.setColour(accent); g.drawEllipse(handle.expanded(2.5f), 1.2f);
        }
    }
    void drawComboBox(Graphics& g, int width, int height, bool down, int, int, int, int,
                      ComboBox& box) override {
        auto b = Rectangle<float>(float(width),float(height)).reduced(.6f);
        g.setColour(!box.isEnabled() ? ink::raised : down ? selected : field);
        g.fillRoundedRectangle(b, 4.f);
        g.setColour(box.hasKeyboardFocus(true) ? accent : edge);
        g.drawRoundedRectangle(b, 4.f, box.hasKeyboardFocus(true) ? 1.6f : 1.f);
        const float x = b.getRight() - 13.f, y = b.getCentreY();
        Path arrow; arrow.startNewSubPath(x - 3.5f, y - 1.5f);
        arrow.lineTo(x, y + 2.f); arrow.lineTo(x + 3.5f, y - 1.5f);
        g.setColour(box.isEnabled() ? ink::text : ink::mute);
        g.strokePath(arrow, PathStrokeType(1.35f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    Font getComboBoxFont(ComboBox&) override { return font(14.f); }
    void positionComboBoxText(ComboBox& b, Label& l) override {
        l.setBounds(9,0,jmax(1,b.getWidth()-31),b.getHeight()); l.setFont(getComboBoxFont(b));
        l.setMinimumHorizontalScale(1.f); l.setBorderSize({});
    }
    void drawLabel(Graphics& g, Label& label) override {
        if(auto* slider=dynamic_cast<Slider*>(label.getParentComponent())){
            const auto b=label.getLocalBounds().toFloat().reduced(.6f);
            g.setColour(slider->isEnabled()?field:ink::raised);g.fillRoundedRectangle(b,4.f);
            g.setColour(label.isBeingEdited()?accent:edge);g.drawRoundedRectangle(b,4.f,1.f);
            if(!label.isBeingEdited())
                words(g,label.getText(),label.getLocalBounds().reduced(3,0),13.5f,
                      slider->isEnabled()?ink::text:ink::mute,false,Justification::centred);
        }else LookAndFeel_V4::drawLabel(g,label);
    }
    Label* createSliderTextBox(Slider& s) override {
        auto* l = LookAndFeel_V4::createSliderTextBox(s);
        l->setFont(font(13.5f)); l->setMinimumHorizontalScale(1.f); return l;
    }
    void apply(Slider& s) {
        s.setLookAndFeel(this); s.setTextBoxStyle(Slider::TextBoxRight,false,72,25);
        s.setColour(Slider::textBoxBackgroundColourId,field);
        s.setColour(Slider::textBoxOutlineColourId,edge);
    }
};
}
