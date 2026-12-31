#pragma once
#include "../model.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <memory>
#include <span>

namespace morph::instrument {
inline constexpr std::size_t dimensionCount=7, partialCount=40, bandCount=16, maxVoices=16;
enum class Dimension : unsigned { timbre, pitch, attack, dynamics, texture, timing, stereo };
enum class Alignment : unsigned { stretch, loop, free };
enum class Playback : unsigned { gate, oneShot, sustainLoop };
enum class PitchClass : unsigned { silent, unpitched, monophonic, ambiguous };
inline float noiseBandEdge(unsigned i) noexcept { return 20.0f*(std::pow(1201.0f,static_cast<float>(std::min<unsigned>(i,bandCount))/static_cast<float>(bandCount))-1.0f); }
enum class RootMode : unsigned { automatic, manual, unpitched };
enum class ModSource : unsigned { manual, time, velocity, note };
struct Root { RootMode mode=RootMode::automatic; int midi=60; };
struct Detail { bool linked=true; float value=.5f; };
struct Modulation { ModSource source=ModSource::manual; float low=0, high=1, curve=1, seconds=1; int lowNote=36,highNote=84; };
struct AHDSR { float attack=.005f,hold=0,decay=.1f,sustain=1,release=.15f,attackCurve=1,decayCurve=1,releaseCurve=1; };
struct Settings {
    float morph=.5f,outputDb=-9; Alignment alignment=Alignment::stretch;
    std::array<Detail,dimensionCount> detail{}; std::array<Root,2> roots{};
    Modulation modulation{}; AHDSR envelope{};
    bool mono=false; float glideSeconds=0,bendSemitones=2; int rootReference=60;
    Playback playback=Playback::gate; float loopStart=.35f,loopEnd=.85f; float velocitySensitivity=1; bool polyHeadroom=true;
};
struct Partial { float hz=0,left=0,right=0,phaseLeft=0,phaseRight=0; std::uint32_t track=0; };
struct ModelFrame {
    std::array<Partial,partialCount> partial{}; std::uint8_t used=0;
    // RMS amplitudes per logarithmic noise band, measured independently per side.
    std::array<float,bandCount> noiseLeft{},noiseRight{},noiseCorrelation{};
    float ridgeRms=0,ridgeGain=1,ridgePitch=1; // coherent, sparse spectral residual only
    float rms=0,onset=0,voicing=0,f0Hz=0,stereoCorrelation=0;
    PitchClass pitchClass=PitchClass::silent; float pitchConfidence=0;
};
struct TransientAtom { int start=0,peakOffset=0; std::vector<std::array<float,2>> pcm; };
struct SourceCurve { std::array<float,5> time{0,.25f,.5f,.75f,1}, value{}; bool operator==(const SourceCurve&)const=default; };
struct SourceEdit { float attackDb=0,fadeInMs=0; SourceCurve pitch,dynamics; bool operator==(const SourceEdit&)const=default; };
struct SourceProfile { std::array<float,64> pitchMidi{},levelDb{},onset{}; SourceProfile(){pitchMidi.fill(-1);levelDb.fill(-120);} };
struct ActivityRange {int begin=0,end=0;};
struct ResidualRidges {
    // Background-decoded sparse complex bins: excludes tracked tones, attacks and diffuse noise.
    static constexpr int decimation=3;
    std::vector<std::array<std::int8_t,2>> samples; // 16 kHz, bipolar cube-root companding
    static constexpr float decode(std::int8_t x) noexcept {
        float a=float(x)/127;return a*a*a;
    }
    float scale=0;
};
struct SourceModel {
    std::shared_ptr<const ResidualRidges> ridges;
    std::vector<ActivityRange> activeRanges; bool activityKnown=false; // half-open source sample coordinates
    std::vector<ModelFrame> frames; std::vector<TransientAtom> transientAtoms; int hop=480, sampleRate=48000, sampleCount=0;
    // Confidence is [0,1]; -1 for no trustworthy fundamental (never infer a chord from a note).
    int detectedRoot=-1; float rootConfidence=0; std::vector<int> onsets; // sample offsets
};
using ModelPtr=std::shared_ptr<const SourceModel>;
ModelPtr analyze(const Audio&, const Cancel& cancel={});
struct PairGeometry;
struct PairModel { std::array<ModelPtr,2> inputs; std::shared_ptr<const PairGeometry> geometry{}; }; // Immutable after publication, exactly two slots.
PairModel makePair(ModelPtr a, ModelPtr b, const Cancel& cancel={}); // background only
enum class AuditionLayer : unsigned { all, attack, body, noise };
struct NoteControl { float velocity=1, midi=60, ageSeconds=0; int triggerNote=60; AuditionLayer layer=AuditionLayer::all; };
struct StereoOut { float* left; float* right; int count; };
class HybridVoice {
public:
    HybridVoice(); ~HybridVoice(); HybridVoice(const HybridVoice&)=delete; HybridVoice& operator=(const HybridVoice&)=delete;
    // Construction/preparation off callback. No allocations, locks or model ownership in reset/render.
    void prepare(double outputRate); void reset(std::uint32_t seed) noexcept;
    // Writes (does not add) finite stereo samples, no AHDSR/velocity gain/output gain.
    // midi includes bend/glide (unaltered trigger in triggerNote), ageSeconds at start of span.
    // Return true while source model has data; zero-fill remainder, return false at natural end.
    bool render(const PairModel&,const Settings&,const NoteControl&,StereoOut) noexcept;
private: struct Impl; std::unique_ptr<Impl> p;
};
enum class EventType : unsigned { noteOn,noteOff,bend,sustain,allNotesOff,allSoundOff };
struct Event { int offset=0; EventType type=EventType::noteOn; int channel=1, note=60; float value=1; };
// Bend normalized [-1,1], sustain >=.5 down, velocity [0,1]. Offsets relative to this buffer.
class VoiceEngine {
public:
    VoiceEngine(); ~VoiceEngine(); VoiceEngine(const VoiceEngine&)=delete; VoiceEngine& operator=(const VoiceEngine&)=delete;
    void prepare(double rate,int maxBlock); void panic() noexcept;
    // Writes entire stereo output, including AHDSR/velocity/output gain. nullptr pair = silence.
    // Entire external pair immutable/alive for duration of call; do not retain pointers across calls.
    void render(const PairModel*,const Settings&,std::span<const Event>,StereoOut) noexcept;
    int activeVoices() const noexcept;
    // Gate/release may have ended while a bounded voice-steal/declick tail is audible.
    bool hasPendingAudio() const noexcept;
private: struct Impl; std::unique_ptr<Impl> p;
};
} // namespace morph::instrument
