// Load the packaged VST3 through JUCE's host API. Never install it or open a sound device.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../../../src/instrument/parameters.h"
#include <map>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
constexpr int rate = 48000, frames = 224;
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void writeTone(const juce::File& file, double hz) {
    juce::AudioBuffer<float> tone(1, rate);
    for (int i = 0; i < rate; ++i)
        tone.setSample(0, i, 0.25f * static_cast<float>(std::sin(juce::MathConstants<double>::twoPi * hz * i / rate)));
    auto stream = file.createOutputStream();
    check(stream != nullptr, "Cannot create synthetic test tone");
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(stream.get(), rate, 1, 24, {}, 0));
    check(writer != nullptr, "Cannot create WAV writer");
    stream.release(); // The format writer owns the stream on success.
    check(writer->writeFromAudioSampleBuffer(tone, 0, rate), "Writing test tone failed");
}

void checkParameters(const juce::AudioPluginInstance& plugin) {
    // Mapped MIDI controllers may number in the thousands. Their mere presence
    // must not conceal a missing or renamed Morph automation parameter.
    static_assert(std::size(morph::instrument::paramSpecs) == 45);
    std::map<juce::String, juce::String> actual;
    for (int i = 0; i < plugin.getParameters().size(); ++i)
        if (const auto* p = plugin.getHostedParameter(i))
            actual.emplace(p->getParameterID(), p->getName(256));
    for (const auto& spec : morph::instrument::paramSpecs) {
        const auto id = juce::String(juce::VST3ClientExtensions::convertJuceParameterId(spec.id, true));
        const auto it = actual.find(id);
        if (it == actual.end() || it->second != spec.name)
            throw std::runtime_error(std::string("Missing or renamed automation parameter: ") + spec.id);
    }
}

juce::MemoryBlock initialState(const juce::File& a, const juce::File& b) {
    // Restore a supported earlier host-state schema, then ask the real plug-in for current portable state.
    juce::XmlElement config("MORPH_INSTRUMENT");
    config.setAttribute("schema", 1);
    config.setAttribute("fileA", a.getFullPathName());
    config.setAttribute("fileB", b.getFullPathName());
    for (const auto* key : {"rootModeA", "rootModeB", "envSustain"}) config.setAttribute(key, 1);
    for (const auto* key : {"rootA", "rootB"}) config.setAttribute(key, 60);
    for (const auto* key : {"envAttack", "envHold", "envDecay"}) config.setAttribute(key, 0);
    config.setAttribute("envRelease", 0.05);
    config.setAttribute("morph", 0.5);
    juce::MemoryBlock component, state;
    juce::AudioProcessor::copyXmlToBinary(config, component);
    juce::XmlElement wrapper("VST3PluginState");
    wrapper.createNewChildElement("IComponent")->addTextElement(component.toBase64Encoding());
    juce::AudioProcessor::copyXmlToBinary(wrapper, state);
    return state;
}
}

int main(int argc, char** argv) {
    try {
        check(argc == 2, "Pass exactly one extracted Morph 1.1.vst3 bundle");
        juce::ScopedJuceInitialiser_GUI gui;
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> types;
        vst3.findAllTypesForFile(types, juce::File(juce::String::fromUTF8(argv[1])).getFullPathName());
        check(types.size() == 1, "Expected exactly one registered audio processor");
        const auto& desc = *types[0];
        check(desc.name == "Morph" && desc.manufacturerName == "QenTerra" &&
              desc.version == "1.1.0" && desc.isInstrument, "Wrong native VST3 descriptor");
        auto create = [&] {
            juce::String error;
            auto p = vst3.createInstanceFromDescription(desc, rate, frames, error);
            if (!p) throw std::runtime_error(error.toStdString());
            p->enableAllBuses();
            check(p->getTotalNumInputChannels() == 0 && p->getTotalNumOutputChannels() == 2 &&
                  p->acceptsMidi(), "Unexpected host I/O");
            checkParameters(*p);
            p->setNonRealtime(true);
            p->prepareToPlay(rate, frames);
            return p;
        };
        juce::MemoryBlock portable;
        {
            juce::TemporaryFile a(".wav"), b(".wav");
            writeTone(a.getFile(), 220.0); writeTone(b.getFile(), 880.0);
            auto first = create();
            const auto schema = initialState(a.getFile(), b.getFile());
            first->setStateInformation(schema.getData(), static_cast<int>(schema.getSize()));
            first->getStateInformation(portable);
            check(portable.getSize() > 2048, "Missing populated VST3 state");
            first->releaseResources();
        } // Input WAVs and the first VST3 instance no longer exist.
        auto restored = create();
        restored->setStateInformation(portable.getData(), static_cast<int>(portable.getSize()));
        double sum = 0.0, peak = 0.0; int rising = 0, count = 0; float previous = 0;
        juce::AudioBuffer<float> audio(2, frames);
        for (int block = 0; block < 90; ++block) {
            audio.clear();
            juce::MidiBuffer midi;
            if (block == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8(102)), 19);
            restored->processBlock(audio, midi);
            for (int i = 0; i < frames; ++i) {
                const auto l = audio.getSample(0,i), r = audio.getSample(1,i);
                check(std::isfinite(l) && std::isfinite(r), "Non-finite VST3 audio");
                const int t = block * frames + i;
                if (t < 19) check(l == 0 && r == 0, "Audio preceded the MIDI event");
                if (t >= 2400) {
                    sum += double(l) * l; peak = std::max(peak, std::abs(double(l)));
                    rising += previous <= 0 && l > 0; ++count;
                }
                previous = l;
            }
        }
        const double hz = double(rising) * rate / count;
        std::cout << desc.name << " " << desc.version << ": fresh-instance embedded-state recall, "
                  << hz << " Hz, RMS " << std::sqrt(sum/count) << ", peak " << peak << '\n';
        check(std::abs(hz - 440.0) < 5.0 && peak > 0.005 && peak < 1, "Unexpected two-source MIDI output");
        restored->releaseResources();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << '\n';
        return 1;
    }
}
