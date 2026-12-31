#pragma once
#include "editor-host.h"
namespace morph::instrument {
class InstrumentProcessor final : public juce::AudioProcessor,public EditorHost {
public:
 InstrumentProcessor(); ~InstrumentProcessor() override;
 UiState readUI() const override; void changeSettings(const Settings&) override; void editSettings(const Settings&,const Settings&) override; void editSource(int,const SourceEdit&) override;
 void parameterTouch(std::string_view,bool) override;
 void openSource(int,const juce::File&) override; void removeSource(int) override; void audition(Audition) override;
 void keyboard(int,bool,float) override; void exportSettings(int,float,float) override; void exportWav(const juce::File&) override;
 juce::Result capturePreset(preset::Document&) const override;
 std::uint64_t loadPreset(preset::Document) override;
 void previewPreset(preset::Document,int) override; void stopPresetPreview() override;
 PresetState presetState() const override; PresetWriteReceipt presetWriteReceipt() override;
 void setEmbedProjectAudio(bool) override;
 void prepareToPlay(double,int) override; void releaseResources() override; void reset() override; void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
 bool isBusesLayoutSupported(const BusesLayout&) const override;
 bool acceptsMidi()const override{return true;} bool producesMidi()const override{return false;} bool isMidiEffect()const override{return false;}
 const juce::String getName()const override{return "Morph Instrument";} bool hasEditor()const override{return true;}
 juce::AudioProcessorEditor* createEditor()override{return makeInstrumentEditor(*this,*this);}
 // Hosts may cache this before any source is loaded. One Shot ignores key-up:
 // its finite clock can run to the import limit, plus the 2 ms declick fade.
 double getTailLengthSeconds()const override{return double(maxSeconds)+.003;}
 int getNumPrograms()override{return 1;}int getCurrentProgram()override{return 0;}
 void setCurrentProgram(int)override{} const juce::String getProgramName(int)override{return {};}void changeProgramName(int,const juce::String&)override{}
 void getStateInformation(juce::MemoryBlock&)override;void setStateInformation(const void*,int)override;
private: struct Impl;std::unique_ptr<Impl> p;
};
}
