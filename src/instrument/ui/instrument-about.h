#pragma once

#include "../../ui/blender-skin.h"

#if JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace morph::instrument::ui {

/** Digital About layer for the instrument. Add it as a hidden full-canvas sibling of
    the controls, not as a top-level window. onDismissed restores the editor's focus. */
class InstrumentAbout final : public juce::Component, private juce::Timer
{
public:
    explicit InstrumentAbout (juce::String version)
    {
        setComponentID ("instrument-about");
        setTitle ("About Morph");
        setName (getTitle());
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        setInterceptsMouseClicks (true, true);
        setMouseClickGrabsKeyboardFocus (false);

        configureText (description, "about-description",
                       "Morph blends the spectral character of\ntwo samples into one playable sound.",
                       17.f, paperInk);
        configureText (workflow, "about-workflow", "Play via MIDI or export WAV.",
                       17.f, paperInk);
        configureText (processing, "about-processing", "Audio is processed locally.",
                       14.5f, paperMuted);
        configureText (versionTitle, "about-version-title", "Version", 13.5f, paperMuted);
        configureText (versionValue, "about-version", version, 15.5f, paperInk);
        configureText (formatTitle, "about-format-title", "Formats", 13.5f, paperMuted);
        configureText (formats, "about-formats",
#if JUCE_MAC
                       juce::String::fromUTF8 ("VST3 / AU"),
#else
                       "VST3",
#endif
                       15.5f, paperInk);
        configureText (licenseTitle, "about-license-title", "License", 13.5f, paperMuted);
        configureText (license, "about-license", "MIT", 15.5f, paperInk);
        configureText (author, "about-author", juce::String::fromUTF8 ("Created by Nikita Melnychenko (QenTerra™)"),
                       15.f, paperInk);
        author.setTitle (juce::String::fromUTF8 ("Created by Nikita Melnychenko (QenTerra™)"));

        close.setTitle ("Close About");
        close.setComponentID ("about-close");
        close.setTooltip ("Close About (Esc)");
        close.setExplicitFocusOrder (1);
        close.setWantsKeyboardFocus (true);
        close.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        close.onClick = [this] { dismissAnimated(); };

        website.setTitle ("Open the Morph website");
        website.setComponentID ("about-website");
        website.setExplicitFocusOrder (2);
        website.setWantsKeyboardFocus (true);
        website.setURL (juce::URL ("https://qenterra.com/morph"));
        website.setTooltip ("Open qenterra.com/morph in your browser");
        addAndMakeVisible (website);
        addAndMakeVisible (close);
    }

    std::function<void()> onDismissed;

    void setDisplayOptions (bool reducedMotion, bool reducedTransparency)
    {
        callerReduceMotion = reducedMotion;
        callerReduceTransparency = reducedTransparency;
        if (isVisible() && (noFade() || fullyOpaque())) settle();
        repaint();
    }

    void reveal()
    {
        systemReduceMotion = systemPreference ("accessibilityDisplayShouldReduceMotion");
        systemReduceTransparency = systemPreference ("accessibilityDisplayShouldReduceTransparency")
                                || systemPreference ("accessibilityDisplayShouldIncreaseContrast");
        if (isVisible() && target == 1.f) return;
        setVisible (true);
        toFront (false);
        focusCloseButton();
        animateTo (1.f);
    }

    void dismissAnimated()
    {
        if (isVisible() && target != 0.f) animateTo (0.f);
    }

    void focusCloseButton() { if (isShowing() && getPeer() != nullptr) close.grabKeyboardFocus(); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
            dismissAnimated();
        else if (key.isKeyCode (juce::KeyPress::tabKey) && target != 0.f && getPeer() != nullptr)
            (website.hasKeyboardFocus (false) ? static_cast<juce::Component&> (close)
                                               : static_cast<juce::Component&> (website)).grabKeyboardFocus();
        return true;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        backdropPressed = e.mods.isLeftButtonDown() && ! contentBounds.contains (e.getPosition());
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool dismiss = backdropPressed && ! e.mouseWasDraggedSinceMouseDown()
                             && ! contentBounds.contains (e.getPosition());
        backdropPressed = false;
        if (dismiss) dismissAnimated();
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();

        const juce::Colour scrim (0xff171419);
        if (fullyOpaque())
            g.fillAll (scrim);
        else
        {
            // Retain the deck underneath; only the information gets a local
            // backing. The Morph mark sits above it, without a frame.
            const float radius = juce::jmax (1.f, std::hypot (bounds.getWidth(), bounds.getHeight()) * .52f);
            // Give the freestanding mark the quietest part of the scrim,
            // not the opaque details block below it.
            const auto centre = logo.toFloat().getCentre();
            juce::ColourGradient veil (scrim.withAlpha (.79f * progress), centre,
                                       scrim.withAlpha (.53f * progress), centre.translated (radius, 0.f), true);
            veil.addColour (.45, scrim.withAlpha (.67f * progress));
            g.setGradientFill (veil);
            g.fillRect (bounds);
        }

        const auto info = informationBounds.toFloat();
        g.setColour (juce::Colour (paper).withAlpha ((fullyOpaque() ? 1.f : .98f) * progress));
        g.fillRoundedRectangle (info, 2.f);
        // Borrow the single quiet rule and release-details hierarchy of the
        // product website; this surface is editorial text, not another control panel.
        const auto y = float (informationBounds.getY() + 125);
        g.setColour (juce::Colour (paperLine).withAlpha (progress));
        g.drawLine (info.getX() + 24.f, y + .5f, info.getRight() - 24.f, y + .5f, 1.f);

        const auto& badge = morphui::skin::image (morphui::skin::Part::badge);
        if (badge.isValid())
        {
            g.setOpacity (progress);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImageWithin (badge, logo.getX(), logo.getY(), logo.getWidth(), logo.getHeight(),
                               juce::RectanglePlacement::centred, false);
        }
    }

    void resized() override
    {
        const int centre = getWidth() / 2;
        const int contentWidth = juce::jmin (550, juce::jmax (1, getWidth() - 28));
        const int x = centre - contentWidth / 2;
        constexpr int logoHeight = 88, gap = 20, infoHeight = 172;
        const int top = juce::jmax (55, (getHeight() - logoHeight - gap - infoHeight) / 2);
        const int logoWidth = juce::jmin (250, contentWidth);
        logo = {centre - logoWidth / 2, top, logoWidth, logoHeight};
        const int i = top + logoHeight + gap;
        informationBounds = {x, i, contentWidth, infoHeight};
        contentBounds = logo.getUnion (informationBounds);
        const int textX = x + 24, textWidth = juce::jmax (1, contentWidth - 48);
        const int fieldWidth = juce::jmin (164, textWidth / 3), fieldX = textX + textWidth - fieldWidth;
        const int paragraphWidth = juce::jmax (1, fieldX - textX - 18);

        description.setBounds (textX, i + 19, paragraphWidth, 45);
        workflow.setBounds (textX, i + 63, paragraphWidth, 23);
        processing.setBounds (textX, i + 93, paragraphWidth, 20);

        const auto field = [&](juce::Label& caption, juce::Label& value, int row)
        {
            const int y = i + 21 + row * 29;
            const int captionWidth = fieldWidth / 2;
            caption.setBounds (fieldX, y, captionWidth, 22);
            value.setBounds (fieldX + captionWidth, y, fieldWidth - captionWidth, 22);
            value.setJustificationType (juce::Justification::centredRight);
        };
        field (versionTitle, versionValue, 0);
        field (formatTitle, formats, 1);
        field (licenseTitle, license, 2);
        author.setBounds (textX, i + 132, textWidth - 164, 32);
        website.setBounds (textX + textWidth - 160, i + 132, 160, 32);
        close.setBounds (getWidth() - 62, 18, 44, 44);
    }

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::dialogWindow);
    }

private:
    // These are the established Morph website's semantic paper/ink colours,
    // kept local to the digital information layer; no product chrome changes.
    static constexpr juce::uint32 paper = 0xffeeeae1, paperInk = 0xff34332f,
        paperMuted = 0xff615f57, paperLine = 0xffcfcac0, paperGreen = 0xff405843;

    struct Close final : juce::Button
    {
        Close() : Button ("Close About") {}
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            if (over || down)
            {
                g.setColour (juce::Colours::white.withAlpha (down ? .17f : .09f));
                g.fillEllipse (getLocalBounds().toFloat().reduced (6.f));
            }
            g.setColour (juce::Colour (0xfff8f3ea));
            g.drawLine (c.x - 5.5f, c.y - 5.5f, c.x + 5.5f, c.y + 5.5f, 1.65f);
            g.drawLine (c.x + 5.5f, c.y - 5.5f, c.x - 5.5f, c.y + 5.5f, 1.65f);
            if (hasKeyboardFocus (false))
            {
                g.setColour (juce::Colour (0xffdcc4ea));
                g.drawEllipse (getLocalBounds().toFloat().reduced (5.f), 1.4f);
            }
        }
        void focusGained (FocusChangeType) override { repaint(); }
        void focusLost (FocusChangeType) override { repaint(); }
    } close;

    struct Website final : juce::HyperlinkButton
    {
        Website() : HyperlinkButton ("qenterra.com/morph", {}) {}
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto bounds = getLocalBounds();
            const auto font = juce::Font (juce::FontOptions (15.f));
            const auto width = juce::GlyphArrangement::getStringWidthInt (font, getButtonText());
            // End the glyph at the same optical inset as the metadata values.
            const auto x = juce::jmax (2, bounds.getWidth() - width - 13);
            g.setFont (font);
            g.setColour (juce::Colour (down ? 0xff273e2c : (over ? 0xff273e2c : paperGreen)));
            g.drawText (getButtonText(), x, 0, width + 1, bounds.getHeight(), juce::Justification::centredLeft, false);
            const auto left = float (x + width + 6), mid = float (bounds.getCentreY());
            juce::Path arrow;
            arrow.startNewSubPath (left, mid + 3.f); arrow.lineTo (left + 6.f, mid - 3.f);
            arrow.startNewSubPath (left + 1.f, mid - 3.f); arrow.lineTo (left + 6.f, mid - 3.f);
            arrow.lineTo (left + 6.f, mid + 2.f);
            g.strokePath (arrow, juce::PathStrokeType (1.3f));
            if (over || hasKeyboardFocus (false))
            {
                const float y = float (bounds.getCentreY()) + 8.5f;
                g.drawLine (float (x), y, float (x + width), y, 1.f);
            }
            if (hasKeyboardFocus (false))
                g.drawRoundedRectangle (bounds.toFloat().reduced (2.f), 2.f, 1.4f);
        }
        void focusGained (FocusChangeType) override { repaint(); }
        void focusLost (FocusChangeType) override { repaint(); }
        bool active = false;
        void clicked() override { if (active && isShowing()) HyperlinkButton::clicked(); }
    } website;

    void configureText (juce::Label& label, const char* id, const juce::String& text, float size,
                        juce::uint32 colour, bool bold = false)
    {
        label.setComponentID (id);
        label.setName (text);
        label.setText (text, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centredLeft);
        label.setBorderSize ({});
        label.setFont (juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)));
        label.setMinimumHorizontalScale (1.f);
        label.setColour (juce::Label::textColourId, juce::Colour (colour));
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (label);
    }

    bool noFade() const noexcept { return callerReduceMotion || systemReduceMotion; }
    bool fullyOpaque() const noexcept { return callerReduceTransparency || systemReduceTransparency; }

    static bool systemPreference (const char* name)
    {
       #if JUCE_MAC
        const auto klass = objc_getClass ("NSWorkspace");
        if (klass == nullptr) return false;
        const auto send = reinterpret_cast<id (*)(id, SEL)> (objc_msgSend);
        const auto workspace = send ((id) klass, sel_registerName ("sharedWorkspace"));
        const auto selector = sel_registerName (name);
        return workspace != nullptr && class_respondsToSelector (object_getClass (workspace), selector)
            && reinterpret_cast<BOOL (*)(id, SEL)> (objc_msgSend) (workspace, selector);
       #else
        juce::ignoreUnused (name);
        return false;
       #endif
    }

    void setProgress (float next)
    {
        progress = next;
        for (auto* child : getChildren()) child->setAlpha (progress);
        repaint();
    }

    float at (double now) const noexcept
    {
        const auto t = juce::jlimit (0., 1., (now - start) / duration);
        const auto left = 1. - t;
        return float (origin + (target - origin) * (1. - left * left * left));
    }

    void animateTo (float next)
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (isTimerRunning()) setProgress (at (now));
        origin = progress;
        target = next;
        start = now;
        website.active = next == 1.f;
        duration = juce::jmax (1., double (std::abs (next - origin)) * (next == 1.f ? 220. : 195.));
        if (noFade() || fullyOpaque() || duration < 2.) { settle(); return; }
        setProgress (origin);
        startTimerHz (60);
    }

    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (now >= start + duration) settle();
        else setProgress (at (now));
    }

    void settle()
    {
        stopTimer();
        setProgress (target);
        if (target != 0.f || ! isVisible()) return;
        setVisible (false);
        backdropPressed = false;
        if (onDismissed) onDismissed();
    }

    juce::Label description, workflow, processing, author;
    juce::Label versionTitle, versionValue, formatTitle, formats, licenseTitle, license;
    juce::Rectangle<int> logo, contentBounds, informationBounds;
    bool systemReduceMotion = false, systemReduceTransparency = false;
    bool callerReduceMotion = false, callerReduceTransparency = false, backdropPressed = false;
    float progress = 0.f, origin = 0.f, target = 0.f;
    double start = 0., duration = 1.;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentAbout)
};

} // namespace morph::instrument::ui
