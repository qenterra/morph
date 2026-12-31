#pragma once

#include "../parameters.h"
#include "../phrase-render.h"
#include <juce_core/juce_core.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace morph::instrument::preset {

struct Metadata {
    juce::String id, name, author, category, bank, notes;
    juce::StringArray tags;
    std::uint64_t revision = 1;
};

struct Slot {
    juce::String name;
    std::shared_ptr<const Audio> audio;
};

struct Document {
    Metadata metadata;
    Values values = pack(Settings{});
    std::array<SourceEdit, 2> edits{};
    Phrase phrase;
    std::array<Slot, 2> slots{};
    // In-memory coordination token; never serialized or interpreted by the codec.
    std::uint64_t captureContext = 0;
};

// Schema 1 stores exact finite, little-endian 48 kHz stereo float PCM.
inline constexpr std::size_t maxMetadataBytes = 32 * 1024;
inline constexpr std::size_t maxFrames = std::size_t(rate) * maxSeconds;
inline constexpr std::size_t maxDocumentBytes = 2 * maxFrames * 2 * sizeof(float) + 128 * 1024;
inline constexpr const char* extension = ".morphpreset";

// All functions run off the audio callback. On failure, output remains unchanged.
// IDs must be canonical UUID strings and revisions positive.
// Validates the same bounds and finite state as the file codec without a PCM copy.
juce::Result validate(const Document&);
juce::Result encode(const Document&, juce::MemoryBlock&);
juce::Result decode(const void*, std::size_t, Document&);
juce::Result read(const juce::File&, Document&);
juce::Result writeAtomic(const juce::File&, const Document&);
// Validates the bounded manifest/header only; full read checks payload integrity.
juce::Result peek(const juce::File&, Metadata&);
struct Summary {
    Metadata metadata;
    std::array<juce::String, 2> names;
    std::array<int, 2> frames{};
};
juce::Result inspect(const juce::File&, Summary&);

} // namespace morph::instrument::preset
