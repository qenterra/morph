#pragma once

#include "surface.h"

namespace morphui {

class AboutPanel final : public juce::Component, private juce::Timer {
public:
    explicit AboutPanel (juce::String version)
    {
        setComponentID ("about-panel");
        setTitle ("About QenTerra Morph");
        setName (getTitle());
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        setInterceptsMouseClicks (true, true);
        setMouseClickGrabsKeyboardFocus (false);

        configure (heading, "about-heading", "About", 19.f, true);
        configure (revision, "about-version", "Version " + version, 13.f, false, juce::Justification::centred);
        configure (intro, "about-description", "Morph makes two separate results from a pair of samples.", 16.f, false,
                   juce::Justification::centred);
        configure (ab, "about-a-to-b", "A keeps its timing and length. B shapes its tone and dynamics.", 14.5f);
        configure (ba, "about-b-to-a", "B keeps its timing and length. A shapes its tone and dynamics.", 14.5f);
        ab.setTitle ("A to B. " + ab.getText());
        ba.setTitle ("B to A. " + ba.getText());
        configure (controls, "about-amount",
                   "Turn Morph up for more of the other sample's character, or down to keep the original tone.",
                   14.5f);
        configure (delivery, "about-instruction",
                   "Preview either result. Drag its waveform into your project or choose Save WAV.", 14.5f);
        configure (credit, "about-author", "Created by QenTerra", 14.f);

        dismiss.setExplicitFocusOrder (1);
        dismiss.onClick = [this] { requestDismissal(); };
        addAndMakeVisible (dismiss);
    }

    std::function<void()> onDismiss;

    // The full-size input shield never moves. Only the plate and its contents
    // travel together; the fixed outside scrim cannot expose clickable controls.
    void setDisplayOptions(bool reduced, bool opaque)
    {
        reduceMotion = reduced; reduceTransparency = opaque;
        dismiss.setReduceMotion(reduced);
        if (isTimerRunning() && reduced) settle();
    }

    void reveal()
    {
        stopTimer(); closing = false;
        shown = reduceMotion ? 1.f : 0.f;
        applyAppearance(); setVisible(true); toFront(false); focusCloseButton();
        animateTo(1.f);
    }

    void dismissAnimated()
    {
        if (closing || !isVisible()) return;
        closing = true;
        animateTo(0.f);
    }

    std::function<void()> onDismissed;

    void focusCloseButton() { dismiss.grabKeyboardFocus(); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            requestDismissal();
            return true;
        }
        if (key.getKeyCode() == juce::KeyPress::tabKey)
        {
            focusCloseButton();
            return true;
        }
        return false;
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = plate().toFloat();
        g.fillAll (juce::Colour (0xff221f21).withAlpha (reduceTransparency ? 1.f : .62f));

        g.setColour (juce::Colours::black.withAlpha (0.13f));
        g.fillRoundedRectangle (bounds.translated (0.f, 4.f).expanded (1.f), 11.f);
        skin::plate(g,plate());

        const auto body = plate().reduced (pad, 0);
        rule (g, body.getX(), heading.getBottom() + 8, body.getWidth());
        rule (g, body.getX(), dismiss.getY() - 13, body.getWidth());

        // Version is printed metadata, with no control states.
        const auto versionBadge = revision.getBounds().toFloat();
        g.setColour (ink::accent.withAlpha (0.11f));
        g.fillRoundedRectangle (versionBadge, versionBadge.getHeight() * .5f);

        const auto& logo = skin::image(skin::Part::badge);
        if (logo.isValid())
        {
            g.setOpacity (1.f);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImageWithin (logo, logoSlot.getX(), logoSlot.getY(), logoSlot.getWidth(),
                               logoSlot.getHeight(), juce::RectanglePlacement::centred);
        }
        else
            words (g, "QenTerra MORPH", logoSlot, 32.f, ink::text, true, juce::Justification::centred);

        drawDirection (g, body.getX(), ab.getY(), tr8 ("A → B"));
        drawDirection (g, body.getX(), ba.getY(), tr8 ("B → A"));
    }

    void resized() override
    {
        const auto body = plate().reduced (pad, 0);
        const auto x = body.getX(), w = body.getWidth(), y = body.getY();
        heading.setBounds (x, y + 13, w - 134, 28);
        revision.setBounds (body.getRight() - 105, y + 16, 105, 23);
        logoSlot = {body.getCentreX() - 136, y + 61, 272, 96};
        intro.setBounds (x, y + 163, w, 26);

        constexpr int labelInset = 64;
        ab.setBounds (x + labelInset, y + 202, w - labelInset, 25);
        ba.setBounds (x + labelInset, y + 229, w - labelInset, 25);
        controls.setBounds (x, y + 267, w, 36);
        delivery.setBounds (x, y + 311, w, 36);
        dismiss.setBounds (body.getRight() - 86, body.getBottom() - 47, 86, 33);
        credit.setBounds (x, dismiss.getY(), w - 100, dismiss.getHeight());
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
    }

private:
    bool reduceMotion = false, reduceTransparency = false, closing = false;
    float shown = 1.f, origin = 1.f, target = 1.f;
    double startMs = 0., durationMs = 0.;
    int plateOffset = 0;
    void applyAppearance()
    {
        const auto displacement = juce::roundToInt(7.f * (1.f - shown));
        if (plateOffset != displacement) { plateOffset = displacement; resized(); }
        setAlpha(reduceTransparency ? 1.f : shown);
        repaint();
    }
    void animateTo(float next)
    {
        target = next; origin = shown;
        durationMs = (closing ? 160. : 140.) * std::abs(target - origin);
        startMs = juce::Time::getMillisecondCounterHiRes();
        if (reduceMotion || durationMs < 8.) { settle(); return; }
        startTimerHz(60);
    }
    void settle()
    {
        stopTimer(); shown = target; applyAppearance();
        if (closing && onDismissed) onDismissed();
    }
    void timerCallback() override
    {
        const double t = (juce::Time::getMillisecondCounterHiRes() - startMs) / durationMs;
        if (t >= 1.) { settle(); return; }
        const auto f = static_cast<float>(juce::jlimit(0., 1., t));
        const auto eased = closing ? f * f : 1.f - (1.f - f) * (1.f - f) * (1.f - f);
        shown = origin + (target - origin) * eased; applyAppearance();
    }

    static constexpr int pad = 27;
    // JUCE's default label handler speaks only the painted text. Expose the
    // direction prefix too, since the arrow marker itself is drawn separately.
    struct DirectionLabel final : juce::Label {
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
        {
            return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::label);
        }
    };
    juce::Label heading, revision, intro;
    DirectionLabel ab, ba;
    juce::Label controls, delivery, credit;
    KeyButton dismiss {"Close", "about-close", "Close About", "Return to Morph (Esc).", KeyButton::Kind::action};
    juce::Rectangle<int> logoSlot;

    juce::Rectangle<int> plate() const
    {
        // The editor never goes below 720 × 520. Leave the cabinet visible around the sheet.
        return getLocalBounds().withSizeKeepingCentre (550, 418).translated(0, plateOffset);
    }

    void configure (juce::Label& label, const char* id, const juce::String& text, float size,
                    bool bold = false, juce::Justification alignment = juce::Justification::centredLeft)
    {
        label.setComponentID (id);
        label.setText (text, juce::dontSendNotification);
        label.setFont (font (size, bold));
        label.setColour (juce::Label::textColourId, bold ? ink::text : ink::sub);
        label.setBorderSize ({});
        label.setMinimumHorizontalScale (1.f);
        label.setJustificationType (alignment);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    }

    static void drawDirection (juce::Graphics& g, int x, int y, const juce::String& direction)
    {
        words (g, direction, {x, y, 56, 25}, 14.5f, ink::text, true);
    }

    void requestDismissal()
    {
        auto callback = onDismiss;
        if (callback) callback();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutPanel)
};

} // namespace morphui
