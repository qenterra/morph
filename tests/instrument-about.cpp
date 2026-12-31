#include "../src/instrument/ui/instrument-about.h"
#include <iostream>
#include <stdexcept>

namespace {
using namespace juce;
using morph::instrument::ui::InstrumentAbout;

void require (bool condition, const char* message)
{
    if (! condition) throw std::runtime_error (message);
}

struct Host final : Component
{
    Component controls, surface;
    InstrumentAbout about {"1.1.0"};

    Host()
    {
        addAndMakeVisible (surface);
        surface.addAndMakeVisible (controls);
        surface.addChildComponent (about);
        setSize (900, 908);
        setVisible (true);
        surface.setSize (900, 908);
        controls.setBounds (surface.getLocalBounds());
        about.setBounds (surface.getLocalBounds());
    }
};

MouseEvent pointer (Component& target, Point<int> down, Point<int> pos, bool dragged = false)
{
    const auto now = Time::getCurrentTime();
    return {Desktop::getInstance().getMainMouseSource(), pos.toFloat(), ModifierKeys::leftButtonModifier,
            1.f, 0.f, 0.f, 0.f, 0.f, &target, &target, now, down.toFloat(), now, 1, dragged};
}

void advance (int ms)
{
    const auto end = Time::getMillisecondCounterHiRes() + ms;
    while (Time::getMillisecondCounterHiRes() < end)
    {
        Thread::sleep (5);
        Timer::callPendingTimersSynchronously();
    }
}

void exercise()
{
    Host host;
    auto& about = host.about;
    int dismissed = 0;
    about.onDismissed = [&] { ++dismissed; };
    about.setDisplayOptions (true, false);
    require (! about.isVisible(), "About visible on editor creation");
    about.reveal();
    const auto* close = about.findChildWithID ("about-close");
    const auto* website = dynamic_cast<HyperlinkButton*> (about.findChildWithID ("about-website"));
    const auto* info = dynamic_cast<Label*> (about.findChildWithID ("about-version"));
    const auto* license = dynamic_cast<Label*> (about.findChildWithID ("about-license"));
    const auto* formats = dynamic_cast<Label*> (about.findChildWithID ("about-formats"));
    const auto* processing = dynamic_cast<Label*> (about.findChildWithID ("about-processing"));
    require (about.isVisible() && close != nullptr && close->getWantsKeyboardFocus(), "Close not exposed");
    require (website && website->getURL().toString (false) == "https://qenterra.com/morph", "Wrong website");
    require (info && info->getText().contains ("1.1.0") && license && license->getText() == "MIT", "Missing release metadata");
    require (formats && formats->getText().contains ("VST3"), "Missing plug-in formats");
#if JUCE_MAC
    require (formats->getText().contains ("AU"), "Missing macOS format");
#endif
    require (processing && processing->getText().contains ("locally"), "Missing local processing information");
    require (info->getBounds().getX() == formats->getBounds().getX() &&
             formats->getBounds().getX() == license->getBounds().getX() &&
             info->getBounds().getBottom() <= formats->getBounds().getY() &&
             formats->getBounds().getBottom() <= license->getBounds().getY(),
             "Metadata rows must align and not overlap");
    for (auto* child : about.getChildren())
        require (about.getLocalBounds().contains (child->getBounds()), "About contents exceed virtual canvas");
    require (morphui::skin::image (morphui::skin::Part::badge).isValid(), "Brand asset missing");
    for (const float scale : {.75f, 1.f, 1.75f})
    {
        host.surface.setTransform (AffineTransform::scale (scale));
        host.setSize (roundToInt (900 * scale), roundToInt (908 * scale));
        for (auto point : {Point<int>{2, 2}, Point<int>{4, host.getHeight() - 3},
                           Point<int>{host.getWidth() - 3, host.getHeight() - 3}})
            require (host.getComponentAt (point) == &about, "Click escaped overlay at scaled edge");
        auto closeCentre = host.getLocalPoint (close, close->getLocalBounds().getCentre());
        require (host.getComponentAt (closeCentre) == close, "Close hit area missed at scaled size");
        const auto bounds = host.getLocalArea (close, close->getLocalBounds());
        require (bounds.getWidth() >= 33 && bounds.getHeight() >= 33, "Close target too small at 75%");
    }
    const Point<int> outside {40, 100}, centre = about.getLocalBounds().getCentre();
    auto inside = pointer (about, centre, centre);
    about.mouseDown (inside); about.mouseUp (inside);
    require (dismissed == 0, "Text click closed overlay");
    about.mouseDown (pointer (about, outside, outside));
    require (about.isVisible(), "Backdrop press dismissed before release");
    about.mouseUp (pointer (about, outside, centre, true));
    require (about.isVisible(), "Backdrop drag closed overlay");
    about.mouseDown (pointer (about, outside, outside));
    about.mouseUp (pointer (about, outside, outside));
    require (dismissed == 1 && ! about.isVisible(), "Outside click did not dismiss once");
    about.dismissAnimated();
    require (dismissed == 1, "Double dismissal callback");
    about.setDisplayOptions (false, false);
    about.reveal();
    advance (240);
    about.dismissAnimated();
    advance (40);
    about.reveal();
    advance (250);
    require (about.isVisible(), "Interrupted close overrode a later reveal");
    const int beforeEscape = dismissed;
    require (about.keyPressed (KeyPress (KeyPress::escapeKey)), "Escape not consumed");
    advance (225);
    require (dismissed == beforeEscape + 1 && ! about.isVisible(), "Escape did not dismiss once");
    about.setDisplayOptions (false, true);
    about.reveal();
    const Image snapshot = about.createComponentSnapshot (about.getLocalBounds(), true, .75f);
    require (snapshot.isValid() && snapshot.getPixelAt (0, 0).getAlpha() == 255, "Reduced transparency not opaque");
}
}
int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    try { exercise(); std::cout << "Instrument About interaction, metadata, assets and scaling OK\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
