#include "instrument/presets/preset.h"
#include <juce_cryptography/juce_cryptography.h>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>

namespace p = morph::instrument::preset;
using namespace morph;
using namespace morph::instrument;
namespace {
void require(bool b, const char* message) {
    if (!b) { std::cerr << message << '\n'; std::exit(1); }
}
void ok(const juce::Result& r, const char* message) {
    if (r.failed()) { std::cerr << message << ": " << r.getErrorMessage() << '\n'; std::exit(1); }
}
std::uint8_t* bytes(juce::MemoryBlock& b) { return static_cast<std::uint8_t*>(b.getData()); }
std::uint32_t get32(const std::uint8_t* b) {
    std::uint32_t v = 0;
    for (unsigned i = 0; i < 4; ++i) v |= std::uint32_t(b[i]) << (8 * i);
    return v;
}
void put32(std::uint8_t* b, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[i] = static_cast<std::uint8_t>(v >> (8 * i));
}
constexpr std::size_t headerBytes = 56, digestBytes = 32;
std::size_t manifestEnd(juce::MemoryBlock& b) { return headerBytes + get32(bytes(b) + 12); }
void rehash(juce::MemoryBlock& b) {
    const auto end = manifestEnd(b), offset = end + digestBytes;
    auto* data = bytes(b);
    const auto payload = juce::SHA256(data + offset, b.getSize() - offset).getRawData();
    const auto prefixBytes = end;
    std::memcpy(data + 24, payload.getData(), digestBytes);
    const auto prefix = juce::SHA256(data, prefixBytes).getRawData();
    std::memcpy(data + end, prefix.getData(), digestBytes);
}
bool samePCM(const std::shared_ptr<const Audio>& a, const std::shared_ptr<const Audio>& b) {
    if (!a || !b) return a == b;
    for (unsigned ch = 0; ch < 2; ++ch) {
        if (a->ch[ch].size() != b->ch[ch].size()) return false;
        if (std::memcmp(a->ch[ch].data(), b->ch[ch].data(), a->ch[ch].size() * sizeof(float))) return false;
    }
    return true;
}
bool sameMetadata(const p::Metadata& a, const p::Metadata& b) {
    return a.id == b.id && a.name == b.name && a.author == b.author && a.category == b.category && a.bank == b.bank &&
        a.notes == b.notes && a.tags == b.tags && a.revision == b.revision;
}
void sameDoc(const p::Document& a, const p::Document& b) {
    require(sameMetadata(a.metadata, b.metadata), "metadata roundtrip");
    require(std::memcmp(a.values.data(), b.values.data(), sizeof(a.values)) == 0, "settings bit-exact roundtrip");
    require(a.edits == b.edits, "source edits roundtrip");
    require(a.phrase == b.phrase, "phrase roundtrip");
    for (unsigned i = 0; i < 2; ++i) {
        require(a.slots[i].name == b.slots[i].name, "slot name roundtrip");
        require(samePCM(a.slots[i].audio, b.slots[i].audio), "PCM bit-exact roundtrip");
    }
}
p::Document fixture() {
    p::Document a;
    a.captureContext = 42; // transient coordination only
    a.metadata.id = "654b7a10-ea03-4bc8-ac63-4d3d0db4a71c";
    a.metadata.revision = (std::uint64_t(1) << 52) + 123;
    a.metadata.name = juce::String::fromUTF8("Test — форма");
    a.metadata.author = "QA"; a.metadata.category = "Effects"; a.metadata.bank = "Test";
    a.metadata.notes = juce::String::fromUTF8("日本語\nSynthetic fixture\tno music"); a.metadata.tags.add("bright"); a.metadata.tags.add("test");
    a.values = pack(Settings{});
    for (std::size_t i = 0; i < a.values.size(); ++i) {
        const auto& spec = paramSpecs[i];
        a.values[i] = i % 2 == 0 ? spec.lo : spec.hi;
    }
    a.edits[0].attackDb = 3.125f; a.edits[0].fadeInMs = 12.5f;
    a.edits[0].pitch.time = {0, .125f, .5f, .875f, 1};
    a.edits[0].pitch.value = {-12, -3.25f, .1f, 5, 12};
    a.edits[1].dynamics.time = {0, .2f, .6f, .9f, 1};
    a.edits[1].dynamics.value = {-18, -1.5f, -0.5f, 5, 18};
    a.phrase = {127, .335f, 1.125f};
    auto audioA = std::make_shared<Audio>();
    audioA->ch[0] = {0.f, -0.f, .0625f, -2.5f, std::numeric_limits<float>::denorm_min(), 16.f, -16.01f};
    audioA->ch[1] = {0.f, +0.f, -.125f, 4.f, -std::numeric_limits<float>::denorm_min(), -3.f, .02f};
    auto audioB = std::make_shared<Audio>(); audioB->ch[0] = {-1.f, .5f}; audioB->ch[1] = {.1f, -.3f};
    a.slots[0] = {"synthetic-a", audioA}; a.slots[1] = {"synthetic-b", audioB};
    return a;
}
std::size_t skipText(const std::uint8_t* b, std::size_t off) { return off + 4 + get32(b + off); }
std::size_t parameterStart(juce::MemoryBlock& b) {
    const auto* data = bytes(b);
    auto at = skipText(data, headerBytes) + 8;
    for (unsigned i = 0; i < 5; ++i) at = skipText(data, at);
    const auto count = get32(data + at); at += 4;
    for (unsigned i = 0; i < count; ++i) at = skipText(data, at);
    return at;
}
void invalidBlob(const juce::MemoryBlock& b, p::Document& sentinel, const p::Document& expected) {
    require(p::decode(b.getData(), b.getSize(), sentinel).failed(), "invalid blob rejected");
    sameDoc(sentinel, expected);
}
}

int main() {
    const auto a = fixture();
    ok(p::validate(a), "valid fixture");
    juce::MemoryBlock encoded;
    ok(p::encode(a, encoded), "encode portable fixture");
    p::Document decoded;
    ok(p::decode(encoded.getData(), encoded.getSize(), decoded), "decode portable fixture");
    sameDoc(a, decoded);
    require(decoded.captureContext == 0, "capture context is not serialized");
    juce::MemoryBlock reencoded; ok(p::encode(decoded, reencoded), "reencode fixture");
    require(encoded == reencoded, "deterministic encoding");
    for (unsigned mode = 0; mode < 3; ++mode) {
        auto other = a; other.metadata.id = "654b7a10ea034bc8ac634d3d0db4a71c";
        if (mode != 1) other.slots[0] = {};
        if (mode != 2) other.slots[1] = {};
        juce::MemoryBlock blob; ok(p::encode(other, blob), "optional slots encode");
        ok(p::decode(blob.getData(), blob.getSize(), decoded), "optional slots decode");
        sameDoc(other, decoded);
    }
    decoded = a;
    // Every possible truncation of a small two-source preset, including a cut in
    // the header, manifest digest, or audio payload, must leave old state intact.
    for (std::size_t n = 0; n < encoded.getSize(); ++n) {
        require(p::decode(encoded.getData(), n, decoded).failed(), "truncation rejected"); sameDoc(a, decoded);
    }
    require(p::decode(nullptr, encoded.getSize(), decoded).failed(), "null rejected");
    require(p::decode(encoded.getData(), p::maxDocumentBytes + 1, decoded).failed(), "oversize rejected before read");
    for (const std::size_t offset : {std::size_t(0), std::size_t(8), std::size_t(12), std::size_t(16), std::size_t(24),
              std::size_t(56), manifestEnd(encoded), encoded.getSize()-1}) {
        auto blob = encoded; bytes(blob)[offset] ^= 0x80;
        invalidBlob(blob, decoded, a);
    }
    {
        auto blob = encoded; const std::uint8_t trailing = 0; blob.append(&trailing, 1); invalidBlob(blob, decoded, a);
    }
    {
        auto blob = encoded; put32(bytes(blob) + 16, static_cast<std::uint32_t>(p::maxFrames + 1)); invalidBlob(blob, decoded, a);
        blob = encoded; put32(bytes(blob) + 12, 0xffffffffu); invalidBlob(blob, decoded, a);
        blob = encoded; put32(bytes(blob) + 8, 2); invalidBlob(blob, decoded, a);
    }
    // An attacker can recompute SHA256, so checksums aren't schema validation.
    {
        auto blob = encoded; auto* data = bytes(blob); const auto paramAt = parameterStart(blob);
        put32(data + paramAt, 44); rehash(blob); invalidBlob(blob, decoded, a);
        blob = encoded; data = bytes(blob); data[paramAt + 8] = 'x'; rehash(blob); invalidBlob(blob, decoded, a);
        blob = encoded; data = bytes(blob); const auto firstValue = skipText(data, paramAt + 4);
        put32(data + firstValue, 0x7fc00000); rehash(blob); invalidBlob(blob, decoded, a);
        blob = encoded; data = bytes(blob); put32(data + firstValue, std::bit_cast<std::uint32_t>(2.f));
        rehash(blob); invalidBlob(blob, decoded, a);
        blob = encoded; data = bytes(blob); data[headerBytes + 4] = 0xc0; rehash(blob); invalidBlob(blob, decoded, a);
        blob = encoded; data = bytes(blob); put32(data + manifestEnd(blob) + digestBytes, 0x7f800000); rehash(blob); invalidBlob(blob, decoded, a);
        blob = encoded; data = bytes(blob); put32(data + manifestEnd(blob) + digestBytes, std::bit_cast<std::uint32_t>(65.f));
        rehash(blob); invalidBlob(blob, decoded, a);
    }
    for (unsigned which = 0; which < 10; ++which) {
        auto other = a;
        switch (which) {
        case 0: other.metadata.id = "bad"; break;
        case 1: other.metadata.revision = 0; break;
        case 2: other.metadata.name = "  "; break;
        case 3: other.metadata.name = juce::String::repeatedString("a", 257); break;
        case 4: other.values[0] = std::numeric_limits<float>::quiet_NaN(); break;
        case 5: other.values[2] = .5f; break;
        case 6: other.edits[0].pitch.time[1] = 0.f; break;
        case 7: other.phrase.gate = 90.01f; break;
        case 8: other.slots[0].name = "/private/test.wav"; break;
        case 9: { auto x = std::make_shared<Audio>(); x->ch[0] = {1.f}; other.slots[0].audio = x; break; }
        }
        juce::MemoryBlock unchanged(encoded);
        require(p::validate(other).failed(), "invalid document validation");
        require(p::encode(other, unchanged).failed() && unchanged == encoded, "invalid document encode preserves output");
    }
    // Private disposable fixture files, no real audio file and no preset installation.
    juce::TemporaryFile actual(".morphpreset"), corrupt(".morphpreset");
    ok(p::writeAtomic(actual.getFile(), a), "atomic write");
    p::Metadata metadata; p::Summary summary;
    ok(p::peek(actual.getFile(), metadata), "peek metadata"); require(sameMetadata(a.metadata, metadata), "peek metadata identity");
    ok(p::inspect(actual.getFile(), summary), "inspect summary");
    require(summary.frames[0] == 7 && summary.frames[1] == 2 && summary.names[0] == a.slots[0].name, "summary frame/name identity");
    auto modified = a; modified.metadata.revision++;
    ok(p::writeAtomic(actual.getFile(), modified), "atomic replace");
    ok(p::read(actual.getFile(), decoded), "file read"); sameDoc(modified, decoded);
    auto bad = modified; bad.values[2] = .1f;
    require(p::writeAtomic(actual.getFile(), bad).failed(), "invalid replacement rejected");
    ok(p::read(actual.getFile(), decoded), "old file still valid"); sameDoc(modified, decoded);
    auto blob = encoded; bytes(blob)[blob.getSize()-1] ^= 1;
    require(corrupt.getFile().replaceWithData(blob.getData(), blob.getSize()), "create corrupt fixture");
    ok(p::peek(corrupt.getFile(), metadata), "peek intentionally doesn't read audio payload");
    require(p::read(corrupt.getFile(), decoded).failed(), "full file read rejects corrupt payload"); sameDoc(modified, decoded);
    // Full maximum-duration, two-channel representation, no compression or truncation.
    {
        auto big = a; auto audio = std::make_shared<Audio>();
        for (auto& ch : audio->ch) ch.assign(p::maxFrames, .125f);
        audio->ch[0].front() = -0.f; audio->ch[1].back() = -.75f;
        big.slots[0].audio = audio; big.slots[1].audio = audio;
        juce::MemoryBlock data; ok(p::encode(big, data), "maximum preset encode");
        require(data.getSize() <= p::maxDocumentBytes, "maximum document limit");
        ok(p::decode(data.getData(), data.getSize(), decoded), "maximum preset decode"); sameDoc(big, decoded);
    }
    std::cout << "portable preset codec: exact PCM, full state, optional slots, malformed/corruption bounds, atomic save, and maximum pair passed\n";
}
