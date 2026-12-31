#pragma once
#include "../model.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <memory>

class MorphProcessor final : public juce::AudioProcessor {
public:
    enum class Phase { empty, loading, processing, ready, stale, error };
    struct Wave { static constexpr size_t bins=320; std::array<float,bins> lo{}, hi{}; int frames=0; };
    struct Slot { juce::String filename, path, format, warning, error;
        int sourceRate=0, sourceChannels=0; double seconds=0;
        bool loading=false, missing=false; std::shared_ptr<const Wave> wave;
    };
    struct Snapshot {
        std::array<Slot,2> sources; std::array<std::shared_ptr<const Wave>,2> results;
        Phase phase=Phase::empty; juce::String status, exportStatus;
        std::array<bool,2> dragReady{}; juce::String dragError;
        bool renderActive=false;
        bool canExport=false, exporting=false; int audition=-1;
        int previewId=-1; double previewProgress=0.;
        float morphPercent=50, outputDb=0; morph::Timing timing=morph::Timing::stretch;
    };
    explicit MorphProcessor(juce::File dragStorage = {}); ~MorphProcessor() override;
    Snapshot snapshot() const;
    void loadSource(int slot, const juce::File& file); // same action for missing source relink
    void clearSource(int slot);
    void setMorphPercent(float);   void setTiming(morph::Timing); void setOutputDb(float);
    // GUI calls start/stop explicitly; IDs 0/1=source A/B, 2/3=result AB/BA.
    void audition(int id); void stopAudition();
    // Call only after native chooser; replaceConfirmed explicitly authorizes replacing an existing target.
    bool exportResult(int result, const juce::File&, bool replaceConfirmed = false, std::shared_ptr<const Wave> expected = {});
    juce::String suggestedFilename(int result) const;
    void enableDragPreparation(bool enable);
    // Acquire the exact waveform that was grabbed, never a later render.
    juce::File acquireDragFile(int result,const std::shared_ptr<const Wave>& expected);
    // Forward knob mouse-drag begin/end to host automation; IDs "morph" and "output".
    void gesture(const juce::String& parameterID, bool begin);
    void prepareToPlay(double, int) override; void releaseResources() override; void reset() override;
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override {return false;}
    const juce::String getName() const override {return juce::String::fromUTF8("QenTerra — Morph");}
    bool hasEditor() const override {return true;}
    juce::AudioProcessorEditor* createEditor() override;
    double getTailLengthSeconds() const override {return morph::maxSeconds;}
    int getNumPrograms() override {return 1;} int getCurrentProgram() override {return 0;}
    void setCurrentProgram(int) override {} const juce::String getProgramName(int) override {return {};}
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
private:
    struct Impl; std::unique_ptr<Impl> p;
};
juce::AudioProcessorEditor* makeMorphEditor(MorphProcessor&);
