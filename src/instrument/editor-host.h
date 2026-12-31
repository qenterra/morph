#pragma once
#include "contract.h"
#include <string_view>
#include "presets/preset.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
namespace morph::instrument {
struct Wave { static constexpr size_t bins=256; std::array<float,bins> lo{},hi{}; bool valid=false; };
enum class Audition : unsigned { stop, originalA, rebuiltA, originalB, rebuiltB, result, attackA, bodyA, noiseA, attackB, bodyB, noiseB };
struct UiState {
    Settings settings; std::array<SourceEdit,2> sourceEdits; std::array<SourceProfile,2> sourceProfiles; std::array<juce::String,2> names{},warnings{}; std::array<Wave,2> sources{}; Wave result;
    std::array<int,2> detectedRoot{-1,-1}; std::array<float,2> confidence{};
    juce::String status,exportMessage; bool ready=false,busy=false; std::array<bool,128> held{};
    int note=60; float velocity=.8f,gateSeconds=1; Audition activeAudition=Audition::stop; bool previewDirty=false; float outputPeakDb=-120; bool overload=false;
};
struct PresetState {
    preset::Metadata active;
    juce::String error; // last explicit transaction or audition failure
    bool dirty=false, loading=false, embedAudio=true;
    int previewTarget=-1; // 0 original A, 1 original B, 2 rendered C; -1 stopped
    std::uint64_t ticket=0, completed=0; // completed only for committed loads
};
class EditorHost {
public:
    virtual ~EditorHost()=default;
    virtual UiState readUI() const=0;
    virtual void changeSettings(const Settings&)=0;
    // UI deltas own only the parameters they actually edited, not every
    // value read into an earlier snapshot of concurrent host automation.
    virtual void editSettings(const Settings& before,const Settings& after)=0;
    // Human control contact, not a bulk recall or incoming DAW automation.
    virtual void parameterTouch(std::string_view id,bool begin)=0;
    virtual void editSource(int,const SourceEdit&)=0;
    virtual void openSource(int, const juce::File&)=0; virtual void removeSource(int)=0;
    virtual void audition(Audition)=0; virtual void keyboard(int note,bool down,float velocity)=0;
    virtual void exportSettings(int note,float velocity,float gateSeconds)=0;
    // Controller/message/worker thread only. Capture shares immutable PCM; no disk reads.
    virtual juce::Result capturePreset(preset::Document&) const {return juce::Result::fail("Preset capture unavailable");}
    virtual std::uint64_t loadPreset(preset::Document) {return 0;}
    virtual void previewPreset(preset::Document, int /*target*/) {}
    virtual void stopPresetPreview() {}
    virtual PresetState presetState() const {return {};}
    virtual void setEmbedProjectAudio(bool) {}
    // Capture while the editor is alive, call on the worker only after the
    // transaction commits. Null sound means metadata changed, not the sound.
    using PresetWriteReceipt=std::function<bool(const preset::Metadata&,const preset::Document* sound)>;
    virtual PresetWriteReceipt presetWriteReceipt() { return {}; }
    void presetSaved(const preset::Document& sound) {
        if(auto receipt=presetWriteReceipt())receipt(sound.metadata,&sound);
    }
    virtual void exportWav(const juce::File&)=0;
};
juce::AudioProcessorEditor* makeInstrumentEditor(juce::AudioProcessor&,EditorHost&);
} // namespace
