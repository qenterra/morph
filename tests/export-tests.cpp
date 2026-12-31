#include "../src/engine/morph-processor.h"
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template <typename Predicate>
MorphProcessor::Snapshot await(MorphProcessor& p, Predicate done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (std::chrono::steady_clock::now() < end) {
        auto s = p.snapshot();
        if (s.phase == MorphProcessor::Phase::error || s.dragError.isNotEmpty())
            throw std::runtime_error((s.status + ": " + s.dragError).toStdString());
        if (done(s)) return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    throw std::runtime_error("Timed out waiting for the render or export");
}
struct Temp {
    juce::File dir;
    ~Temp() { dir.deleteRecursively(); }
};
}

int main() {
    try {
        juce::ScopedJuceInitialiser_GUI gui;
        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory);
        Temp t{temp.getChildFile("morph-export-" + juce::Uuid().toString())};
        const auto files = t.dir.getChildFile(juce::String::fromUTF8("Проверка с пробелами"));
        require(files.createDirectory().wasOk(), "Could not create fixture directory");
        const juce::File fixtures(juce::String::fromUTF8(MORPH_FIXTURE_DIR));
        auto a = files.getChildFile(juce::String::fromUTF8("Хор.wav"));
        auto b = files.getChildFile(juce::String::fromUTF8("Голос.aiff"));
        require(fixtures.getChildFile("stereo48.wav").copyFileTo(a), "Could not copy fixture A");
        require(fixtures.getChildFile("mono44.aiff").copyFileTo(b), "Could not copy fixture B");

        MorphProcessor p(t.dir.getChildFile("drag files"));
        p.prepareToPlay(48000, 256);
        p.enableDragPreparation(true);
        p.loadSource(0, a);
        p.loadSource(1, b);
        auto referenceA = morph::decode(a.getFullPathName().toStdString()).audio;
        auto referenceB = morph::decode(b.getFullPathName().toStdString()).audio;
        for (const int amount : {0, 60}) {
            p.setMorphPercent(float(amount));
            const auto render = await(p, [amount](const auto& s) {
                return s.canExport && s.dragReady[0] && s.dragReady[1]
                    && std::abs(s.morphPercent - amount) < 0.01;
            });
            for (int i = 0; i < 2; ++i) {
                const auto drag = p.acquireDragFile(i, render.results[i]);
                require(drag.existsAsFile(), "Missing prepared drag WAV");
                const auto save = files.getChildFile("result-" + juce::String(i) + ".wav");
                require(p.exportResult(i, save, amount != 0, render.results[i]), "Save could not start");
                const auto s = await(p, [](const auto& state) { return !state.exporting; });
                require(s.exportStatus.startsWith("Saved ") && save.existsAsFile(), "WAV export failed");
                require(drag.hasIdenticalContentTo(save), "Save WAV differs from its drag export");
                require(!p.exportResult(i, save, false), "Unconfirmed overwrite was not refused");
                const auto audio = morph::decode(save.getFullPathName().toStdString()).audio;
                const auto& original = i == 0 ? *referenceA : *referenceB;
                require(audio->frames() == original.frames(), "Wrong directional duration");
                float peakDelta = 0.0f;
                for (int c = 0; c < 2; ++c) {
                    for (int f = 0; f < audio->frames(); ++f) {
                        auto v = audio->ch[c][f];
                        require(std::isfinite(v), "Invalid render sample");
                        peakDelta = std::max(peakDelta, std::abs(v - original.ch[c][f]));
                    }
                }
                if (amount == 0) require(peakDelta < 2.0f / 8388608.0f, "Dry export mismatch");
                else require(peakDelta > 0.0001f, "Morph did not change the source");
            }
        }
        // A transport reset can arrive between a UI request and its first
        // callback, or during an audition. Both must be silent afterwards.
        juce::AudioBuffer<float> block(2, 256);
        juce::MidiBuffer midi;
        auto peak = [&] { p.processBlock(block, midi); return block.getMagnitude(0, 256); };
        p.audition(0);
        require(peak() > .001f, "Source audition did not start");
        static_cast<juce::AudioProcessor&>(p).reset();
        require(peak() == 0.f && p.snapshot().previewId == -1, "Host reset left source audition playing");
        p.audition(2);
        p.reset();
        require(peak() == 0.f, "Host reset replayed a pending result audition");
        p.audition(1);
        p.releaseResources(); p.prepareToPlay(44100, 256);
        require(peak() == 0.f, "Device restart replayed an old audition");
        p.audition(0);
        require(peak() > .001f, "Host reset swallowed a new audition");
        p.enableDragPreparation(false);
        std::cout << "WAV save/drag agreement, dry and wet directions, replacement, Unicode paths verified.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
