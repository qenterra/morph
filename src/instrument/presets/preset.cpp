#include "preset.h"
#include <juce_cryptography/juce_cryptography.h>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace morph::instrument::preset {
namespace {
using Byte = std::uint8_t;
constexpr Byte magic[] = {'M','O','R','P','H','P','S','T'};
constexpr std::uint32_t schema = 1;
constexpr std::size_t headerBytes = 56, digestBytes = 32, payloadDigestOffset = 24;
constexpr std::size_t idBytes = 36, nameBytes = 256, authorBytes = 256, categoryBytes = 128,
                      bankBytes = 128, notesBytes = 8192, tagBytes = 128, maxTags = 32, slotNameBytes = 1024;
// Current input decoders accept up to +/-16 before windowed-sinc resampling.
// This larger bound admits valid resampling overshoot, not arbitrary unsafe float values.
constexpr float sampleLimit = 64.f;
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

[[noreturn]] void reject(const char* message) { throw std::runtime_error(message); }

void put32(Byte* b, std::uint32_t v) noexcept {
    for (unsigned i = 0; i != 4; ++i) b[i] = static_cast<Byte>(v >> (8 * i));
}
std::uint32_t get32(const Byte* b) noexcept {
    std::uint32_t v = 0;
    for (unsigned i = 0; i != 4; ++i) v |= std::uint32_t(b[i]) << (8 * i);
    return v;
}

// Validate before giving byte strings to a text decoder. Reject overlong UTF-8,
// surrogates, embedded NUL, C0/C1 controls and malformed sequences.
bool safeUTF8(std::string_view s, bool multiline) noexcept {
    for (std::size_t i = 0; i < s.size();) {
        const auto first = static_cast<Byte>(s[i++]);
        std::uint32_t cp = first;
        unsigned continuation = 0;
        std::uint32_t minimum = 0;
        if (first < 0x80) {}
        else if (first >= 0xc2 && first <= 0xdf) { cp = first & 0x1f; continuation = 1; minimum = 0x80; }
        else if (first >= 0xe0 && first <= 0xef) { cp = first & 0x0f; continuation = 2; minimum = 0x800; }
        else if (first >= 0xf0 && first <= 0xf4) { cp = first & 7; continuation = 3; minimum = 0x10000; }
        else return false;
        if (continuation > s.size() - i) return false;
        while (continuation--) {
            const auto b = static_cast<Byte>(s[i++]);
            if ((b & 0xc0) != 0x80) return false;
            cp = (cp << 6) | (b & 0x3f);
        }
        if (cp < minimum || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return false;
        if (cp < 32 && !(multiline && (cp == 9 || cp == 10 || cp == 13))) return false;
        if (cp >= 0x7f && cp <= 0x9f) return false;
    }
    return true;
}

struct Writer {
    std::vector<Byte> bytes;
    void u32(std::uint32_t x) {
        const auto offset = bytes.size(); bytes.resize(offset + 4); put32(bytes.data() + offset, x);
    }
    void u64(std::uint64_t x) { u32(static_cast<std::uint32_t>(x)); u32(static_cast<std::uint32_t>(x >> 32)); }
    void f32(float x) { u32(std::bit_cast<std::uint32_t>(x)); }
    void string(const juce::String& s, std::size_t max, bool multiline = false) {
        const auto n = s.getNumBytesAsUTF8();
        if (n > max) reject("Preset text field is too long.");
        const auto* p = s.toRawUTF8();
        if (!safeUTF8({p, n}, multiline)) reject("Preset contains unsafe text.");
        u32(static_cast<std::uint32_t>(n));
        const auto* begin = reinterpret_cast<const Byte*>(p);
        bytes.insert(bytes.end(), begin, begin + n);
    }
};

struct Reader {
    const Byte* cursor;
    std::size_t left;
    const Byte* take(std::size_t n) {
        if (n > left) reject("Preset manifest is incomplete.");
        const auto* result = cursor; cursor += n; left -= n; return result;
    }
    std::uint32_t u32() { return get32(take(4)); }
    std::uint64_t u64() { const auto lo = u32(); return std::uint64_t(lo) | std::uint64_t(u32()) << 32; }
    float f32() { return std::bit_cast<float>(u32()); }
    juce::String string(std::size_t max, bool multiline = false) {
        const auto n = u32();
        if (n > max) reject("Preset text field is too long.");
        const auto* data = reinterpret_cast<const char*>(take(n));
        if (!safeUTF8({data, n}, multiline)) reject("Preset contains invalid or unsafe UTF-8.");
        return n ? juce::String::fromUTF8(data, static_cast<int>(n)) : juce::String{};
    }
};

bool validID(const juce::String& id) {
    const std::string_view s(id.toRawUTF8(), id.getNumBytesAsUTF8());
    if (s.size() != 32 && s.size() != 36) return false;
    bool nonzero = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (s.size() == 36 && (i == 8 || i == 13 || i == 18 || i == 23)) {
            if (c != '-') return false;
        } else {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
            nonzero |= c != '0';
        }
    }
    return nonzero;
}
void validateMetadata(const Metadata& m) {
    if (!validID(m.id) || m.revision == 0) reject("Preset ID or revision is invalid.");
    if (m.name.trim().isEmpty()) reject("Preset needs a name.");
    if (m.tags.size() > static_cast<int>(maxTags)) reject("Preset contains too many tags.");
}
void writeMetadata(Writer& out, const Metadata& m) {
    validateMetadata(m);
    out.string(m.id, idBytes); out.u64(m.revision);
    out.string(m.name, nameBytes); out.string(m.author, authorBytes); out.string(m.category, categoryBytes);
    out.string(m.bank, bankBytes); out.string(m.notes, notesBytes, true);
    out.u32(static_cast<std::uint32_t>(m.tags.size()));
    for (const auto& t : m.tags) out.string(t, tagBytes);
}
Metadata readMetadata(Reader& in) {
    Metadata m;
    m.id = in.string(idBytes); m.revision = in.u64();
    m.name = in.string(nameBytes); m.author = in.string(authorBytes); m.category = in.string(categoryBytes);
    m.bank = in.string(bankBytes); m.notes = in.string(notesBytes, true);
    const auto count = in.u32();
    if (count > maxTags) reject("Preset contains too many tags.");
    for (std::uint32_t i = 0; i < count; ++i) m.tags.add(in.string(tagBytes));
    validateMetadata(m);
    return m;
}

bool bounded(float v, float low, float high) noexcept { return std::isfinite(v) && v >= low && v <= high; }
void validateValues(const Values& vals) {
    for (std::size_t i = 0; i < vals.size(); ++i) {
        const auto& spec = paramSpecs[i];
        if (!bounded(vals[i], spec.lo, spec.hi) || (spec.step == 1.f && std::trunc(vals[i]) != vals[i]))
            reject("Preset contains invalid instrument settings.");
    }
}
void validateCurve(const SourceCurve& curve, float range) {
    if (curve.time.front() != 0.f || curve.time.back() != 1.f) reject("Preset source curve has invalid endpoints.");
    for (std::size_t i = 0; i < curve.time.size(); ++i) {
        if (!bounded(curve.time[i], 0.f, 1.f) || !bounded(curve.value[i], -range, range))
            reject("Preset source curve is invalid.");
        // sanitizeEdit clamps points using a 0.005f gap; compare as it does.
        if (i > 0 && curve.time[i] < curve.time[i-1] + .005f)
            reject("Preset source curve points overlap.");
    }
}
void validateEdits(const std::array<SourceEdit, 2>& edits) {
    for (const auto& e : edits) {
        if (!bounded(e.attackDb, -24.f, 12.f) || !bounded(e.fadeInMs, 0.f, 500.f))
            reject("Preset source edit is invalid.");
        validateCurve(e.pitch, 12.f); validateCurve(e.dynamics, 18.f);
    }
}
void validatePhrase(const Phrase& p) {
    if (p.note < 0 || p.note > 127 || !bounded(p.velocity, .001f, 1.f) || !bounded(p.gate, .001f, 90.f))
        reject("Preset audition settings are invalid.");
}
void writeCurve(Writer& out, const SourceCurve& c) {
    for (const auto x : c.time) out.f32(x);
    for (const auto x : c.value) out.f32(x);
}
SourceCurve readCurve(Reader& in) {
    SourceCurve c;
    for (auto& x : c.time) x = in.f32();
    for (auto& x : c.value) x = in.f32();
    return c;
}
void validateSlotName(const juce::String& name) {
    if (name.containsChar('/') || name.containsChar('\\')) reject("Preset source name must be a label, not a path.");
}
std::vector<Byte> buildManifest(const Document& doc) {
    Writer out;
    writeMetadata(out, doc.metadata);
    validateValues(doc.values); validateEdits(doc.edits); validatePhrase(doc.phrase);
    out.u32(static_cast<std::uint32_t>(doc.values.size()));
    for (std::size_t i = 0; i < doc.values.size(); ++i) {
        out.string(paramSpecs[i].id, 128); out.f32(doc.values[i]);
    }
    for (const auto& e : doc.edits) {
        out.f32(e.attackDb); out.f32(e.fadeInMs); writeCurve(out, e.pitch); writeCurve(out, e.dynamics);
    }
    out.u32(static_cast<std::uint32_t>(doc.phrase.note)); out.f32(doc.phrase.velocity); out.f32(doc.phrase.gate);
    for (const auto& s : doc.slots) { validateSlotName(s.name); out.string(s.name, slotNameBytes); }
    if (out.bytes.size() > maxMetadataBytes) reject("Preset manifest is too large.");
    return std::move(out.bytes);
}
Document parseManifest(const Byte* data, std::size_t bytes) {
    Reader in{data, bytes}; Document doc;
    doc.metadata = readMetadata(in);
    if (in.u32() != doc.values.size()) reject("Preset uses an incompatible parameter registry.");
    std::array<bool, std::size(paramSpecs)> seen{};
    for (std::size_t i = 0; i < doc.values.size(); ++i) {
        const auto id = in.string(128);
        const auto* found = std::find_if(std::begin(paramSpecs), std::end(paramSpecs), [&](const auto& s){ return id == s.id; });
        if (found == std::end(paramSpecs)) reject("Preset uses an unknown parameter ID.");
        const auto index = static_cast<std::size_t>(found - std::begin(paramSpecs));
        if (seen[index]) reject("Preset contains a duplicate parameter ID.");
        seen[index] = true; doc.values[index] = in.f32();
    }
    for (auto& e : doc.edits) {
        e.attackDb = in.f32(); e.fadeInMs = in.f32(); e.pitch = readCurve(in); e.dynamics = readCurve(in);
    }
    const auto note = in.u32();
    if (note > 127) reject("Preset audition note is invalid.");
    doc.phrase.note = static_cast<int>(note); doc.phrase.velocity = in.f32(); doc.phrase.gate = in.f32();
    for (auto& s : doc.slots) { s.name = in.string(slotNameBytes); validateSlotName(s.name); }
    if (in.left != 0) reject("Preset manifest contains trailing data.");
    validateValues(doc.values); validateEdits(doc.edits); validatePhrase(doc.phrase);
    return doc;
}

struct Layout {
    std::size_t manifest, prefix, payload;
    std::array<std::size_t, 2> frames;
};
Layout inspectHeader(const Byte* data, std::size_t total) {
    if (total < headerBytes + digestBytes || total > maxDocumentBytes) reject("Preset file size is invalid.");
    if (std::memcmp(data, magic, sizeof(magic)) != 0) reject("This is not a Morph preset.");
    if (get32(data + 8) != schema) reject("This Morph preset uses an unsupported format version.");
    Layout layout{}; layout.manifest = get32(data + 12);
    if (layout.manifest == 0 || layout.manifest > maxMetadataBytes) reject("Preset manifest size is invalid.");
    for (std::size_t i = 0; i < 2; ++i) {
        layout.frames[i] = get32(data + 16 + 4 * i);
        if (layout.frames[i] > maxFrames) reject("Preset source exceeds the 120-second limit.");
    }
    layout.prefix = headerBytes + layout.manifest + digestBytes;
    layout.payload = (layout.frames[0] + layout.frames[1]) * 2 * sizeof(float);
    if (layout.prefix > total || layout.payload != total - layout.prefix) reject("Preset length does not match the header.");
    return layout;
}
void checkDigest(const Byte* data, std::size_t length, const Byte* expected) {
    const auto computed = juce::SHA256(data, length).getRawData();
    if (std::memcmp(computed.getData(), expected, digestBytes) != 0) reject("Preset integrity check failed.");
}
void makeDigest(const Byte* data, std::size_t length, Byte* dest) {
    const auto digest = juce::SHA256(data, length).getRawData();
    std::memcpy(dest, digest.getData(), digestBytes);
}
Document decodePrefix(const Byte* data, const Layout& layout) {
    const auto signedBytes = headerBytes + layout.manifest;
    checkDigest(data, signedBytes, data + signedBytes);
    return parseManifest(data + headerBytes, layout.manifest);
}

void readExact(juce::InputStream& in, Byte* dest, std::size_t length) {
    while (length) {
        const auto n = in.read(dest, static_cast<int>(std::min<std::size_t>(length, 1024 * 1024)));
        if (n <= 0) reject("Could not read the complete Morph preset.");
        dest += n; length -= static_cast<std::size_t>(n);
    }
}
std::size_t checkedFileSize(juce::FileInputStream& in) {
    if (!in.openedOk()) reject("Could not open the Morph preset.");
    const auto n = in.getTotalLength();
    if (n < static_cast<juce::int64>(headerBytes + digestBytes) || n > static_cast<juce::int64>(maxDocumentBytes))
        reject("Preset file size is invalid.");
    return static_cast<std::size_t>(n);
}
void ensureEOF(juce::InputStream& in) {
    Byte trailing{};
    if (in.read(&trailing, 1) != 0) reject("Preset file contains trailing data.");
}
template<class Op> juce::Result guarded(Op&& op) {
    try { op(); return juce::Result::ok(); }
    catch (const std::bad_alloc&) { return juce::Result::fail("Not enough memory to process the Morph preset."); }
    catch (const std::exception& e) { return juce::Result::fail(juce::String::fromUTF8(e.what())); }
}
} // namespace

juce::Result validate(const Document& doc) {
    return guarded([&] {
        buildManifest(doc);
        for (const auto& slot : doc.slots) if (const auto& audio = slot.audio) {
            const auto frames = audio->ch[0].size();
            if (frames == 0 || frames > maxFrames || frames != audio->ch[1].size())
                reject("Preset source audio has an invalid channel count or duration.");
            for (const auto& channel : audio->ch) for (const auto sample : channel)
                if (!bounded(sample, -sampleLimit, sampleLimit)) reject("Preset source contains unsafe or non-finite samples.");
        }
    });
}

juce::Result encode(const Document& doc, juce::MemoryBlock& result) {
    return guarded([&] {
        const auto manifest = buildManifest(doc);
        std::array<std::size_t, 2> frames{};
        for (std::size_t i = 0; i < 2; ++i) if (const auto& a = doc.slots[i].audio) {
            frames[i] = a->ch[0].size();
            if (frames[i] == 0 || frames[i] > maxFrames || frames[i] != a->ch[1].size())
                reject("Preset source audio has an invalid channel count or duration.");
        }
        const auto prefixBytes = headerBytes + manifest.size() + digestBytes;
        const auto payloadBytes = (frames[0] + frames[1]) * 2 * sizeof(float);
        juce::MemoryBlock encoded(prefixBytes + payloadBytes);
        auto* data = static_cast<Byte*>(encoded.getData());
        std::memcpy(data, magic, sizeof(magic)); put32(data + 8, schema); put32(data + 12, static_cast<std::uint32_t>(manifest.size()));
        put32(data + 16, static_cast<std::uint32_t>(frames[0])); put32(data + 20, static_cast<std::uint32_t>(frames[1]));
        std::memcpy(data + headerBytes, manifest.data(), manifest.size());
        auto* p = data + prefixBytes;
        for (const auto& s : doc.slots) if (s.audio) {
            for (const auto& channel : s.audio->ch) for (const auto sample : channel) {
                if (!bounded(sample, -sampleLimit, sampleLimit)) reject("Preset source contains unsafe or non-finite samples.");
                put32(p, std::bit_cast<std::uint32_t>(sample)); p += 4;
            }
        }
        makeDigest(data + prefixBytes, payloadBytes, data + payloadDigestOffset);
        makeDigest(data, prefixBytes - digestBytes, data + prefixBytes - digestBytes);
        result.swapWith(encoded);
    });
}

juce::Result decode(const void* bytes, std::size_t size, Document& result) {
    return guarded([&] {
        if (!bytes) reject("Preset data is absent.");
        const auto* data = static_cast<const Byte*>(bytes);
        const auto layout = inspectHeader(data, size);
        auto doc = decodePrefix(data, layout);
        const auto* p = data + layout.prefix;
        checkDigest(p, layout.payload, data + payloadDigestOffset);
        for (std::size_t i = 0; i < 2; ++i) if (layout.frames[i]) {
            auto audio = std::make_shared<Audio>();
            for (auto& channel : audio->ch) {
                channel.resize(layout.frames[i]);
                for (auto& sample : channel) {
                    sample = std::bit_cast<float>(get32(p)); p += 4;
                    if (!bounded(sample, -sampleLimit, sampleLimit)) reject("Preset source contains unsafe or non-finite samples.");
                }
            }
            doc.slots[i].audio = std::move(audio);
        }
        result = std::move(doc);
    });
}

juce::Result read(const juce::File& file, Document& result) {
    return guarded([&] {
        juce::FileInputStream in(file); const auto length = checkedFileSize(in);
        std::array<Byte, headerBytes> header{}; readExact(in, header.data(), header.size());
        const auto layout = inspectHeader(header.data(), length);
        juce::MemoryBlock prefix(layout.prefix); auto* first = static_cast<Byte*>(prefix.getData());
        std::memcpy(first, header.data(), header.size()); readExact(in, first + header.size(), layout.prefix - header.size());
        decodePrefix(first, layout); // Reject corrupt metadata before a large allocation/read.
        juce::MemoryBlock encoded(length);
        auto* p = static_cast<Byte*>(encoded.getData());
        std::memcpy(p, first, layout.prefix); readExact(in, p + layout.prefix, layout.payload);
        ensureEOF(in);
        const auto decoded = decode(encoded.getData(), encoded.getSize(), result);
        if (decoded.failed()) throw std::runtime_error(decoded.getErrorMessage().toStdString());
    });
}

juce::Result writeAtomic(const juce::File& file, const Document& doc) {
    juce::MemoryBlock data;
    if (const auto encoded = encode(doc, data); encoded.failed()) return encoded;
    return guarded([&] {
        if (file == juce::File{} || file.isSymbolicLink() || file.isDirectory() || !file.getParentDirectory().isDirectory())
            reject("Choose a valid preset destination in an existing folder.");
        // The temporary lives beside the destination, on the same filesystem.
        const auto tempPath = file.getParentDirectory().getNonexistentChildFile(".morph-writing-" + juce::Uuid{}.toString(), ".tmp", false);
        juce::TemporaryFile temp(file, tempPath);
        {
            juce::FileOutputStream stream(temp.getFile());
            if (!stream.openedOk() || !stream.write(data.getData(), data.getSize())) reject("Could not write the Morph preset.");
            stream.flush();
            if (stream.getStatus().failed() || temp.getFile().getSize() != static_cast<juce::int64>(data.getSize()))
                reject("Could not finish writing the Morph preset.");
        }
        // Verify bytes on disk before replacing the old preset. A failure leaves it intact.
        if (juce::SHA256(temp.getFile()) != juce::SHA256(data)) reject("Could not verify the written Morph preset.");
        auto nativePath = [](const juce::File& f) {
            const auto path = f.getFullPathName();
            std::u8string utf8(path.getNumBytesAsUTF8(), char8_t{});
            std::memcpy(utf8.data(), path.toRawUTF8(), utf8.size());
            return std::filesystem::path(utf8);
        };
        std::error_code error;
        std::filesystem::rename(nativePath(temp.getFile()), nativePath(file), error);
        if (error) reject("Could not replace the Morph preset.");
    });
}

juce::Result peek(const juce::File& file, Metadata& result) {
    Summary summary;
    if (const auto inspected = inspect(file, summary); inspected.failed()) return inspected;
    result = std::move(summary.metadata);
    return juce::Result::ok();
}

juce::Result inspect(const juce::File& file, Summary& result) {
    return guarded([&] {
        juce::FileInputStream in(file); const auto length = checkedFileSize(in);
        std::array<Byte, headerBytes> header{}; readExact(in, header.data(), header.size());
        const auto layout = inspectHeader(header.data(), length);
        juce::MemoryBlock prefix(layout.prefix); auto* p = static_cast<Byte*>(prefix.getData());
        std::memcpy(p, header.data(), header.size()); readExact(in, p + header.size(), layout.prefix - header.size());
        auto doc = decodePrefix(p, layout);
        Summary summary; summary.metadata = std::move(doc.metadata);
        for (std::size_t i = 0; i < 2; ++i) {
            summary.names[i] = std::move(doc.slots[i].name);
            summary.frames[i] = static_cast<int>(layout.frames[i]);
        }
        result = std::move(summary);
    });
}
} // namespace morph::instrument::preset
