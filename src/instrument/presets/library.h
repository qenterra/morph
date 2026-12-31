#pragma once
#include "preset.h"
#include <vector>

namespace morph::instrument::preset {

struct Entry {
    Metadata metadata;
    juce::File file;                // Immutable library revision; never hand it to an OS drop target.
    bool factory = false, favorite = false;
    juce::int64 lastUsed = 0;       // Unix epoch milliseconds; zero = never.
    juce::String problem;           // Nonempty: quarantined/unavailable, never silently dropped.
};

enum class ConflictPolicy { ask, replace, copy };
struct ImportReport {
    int added = 0, replaced = 0, copied = 0, unchanged = 0;
    juce::StringArray conflicts, ids;  // Conflict IDs set even if import needs a decision.
};

// Filesystem API: use only on a worker; no audio-thread calls. Root injection is
// used by clean hosts/tests. No mutation before an explicit operation. A missing
// factory directory is normal, and never created or modified by this class.
class Library {
public:
    static juce::File defaultRoot();
    explicit Library(juce::File userRoot = defaultRoot(), juce::File factoryRoot = {});
    juce::Result scan(std::vector<Entry>&) const; // metadata only, including external Factory
    // Explicit Refresh discards the derived metadata index and rereads manifests;
    // catalog membership, backups, user audio and personal preferences are untouched.
    juce::Result rebuildIndex(std::vector<Entry>&) const;
    juce::Result load(const juce::String& id, Document&) const;

    // New document: empty id -> generate UUID, revision 1. Update requires the
    // currently stored revision. Success returns the actual new metadata.
    juce::Result save(const Document&, Metadata& saved);
    juce::Result duplicate(const juce::String& id, const juce::String& name, Metadata& saved);
    juce::Result editMetadata(const Metadata& edited, Metadata& saved);
    juce::Result remove(const juce::String& id);  // recoverable trash, no physical purge
    juce::Result restoreDeleted(const juce::String& id);
    juce::Result restorePrevious(const juce::String& id, Metadata& saved);
    // Optional receipts describe the exact transaction, not a later filesystem scan.
    juce::Result batchEdit(const juce::StringArray& ids, const juce::String* category,
                           const juce::StringArray* tags, std::vector<Metadata>* committed = nullptr);
    juce::Result setFavorite(const juce::String& id, bool);
    juce::Result markUsed(const juce::String& id);
    juce::Result importPreset(const juce::File&, ConflictPolicy, ImportReport&);
    juce::Result importBank(const juce::File&, ConflictPolicy, ImportReport&);
    juce::Result exportPreset(const juce::String& id, const juce::File& destination) const;
    // Independent, bounded, expiring OS drag copy, prepared off the UI thread.
    juce::Result prepareDragExport(const juce::String& id, juce::File& prepared) const;
    juce::Result exportBank(const juce::StringArray& ids, const juce::File& destination) const;
    static juce::String safeSlug(const juce::String&);
    static juce::String newId();

private:
    juce::File root, factory;
};

} // namespace morph::instrument::preset
