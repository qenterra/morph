#include "library.h"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <juce_cryptography/juce_cryptography.h>
#include <limits>
#include <map>
#include <set>
#if JUCE_MAC || JUCE_LINUX || JUCE_BSD
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace morph::instrument::preset {
namespace {
using juce::File;
using juce::Result;
using juce::String;
using juce::StringArray;
using juce::XmlElement;
using Rows = std::map<String, Entry>;
constexpr auto maxRows = 8192u;
constexpr juce::int64 maxCatalogBytes = 8 * 1024 * 1024;
constexpr juce::int64 maxBankBytes = 512 * 1024 * 1024;
constexpr int maxBankEntries = 256;
constexpr char bankMagic[] = {'M', 'O', 'R', 'P', 'H', 'B', 'N', 'K'};
Result fail(const String &why) {
    return Result::fail(why);
}
String key(const String &id) {
    return id.removeCharacters("-").toLowerCase();
}
bool validKey(const String &s) {
    return s.length() == 32 && s.containsOnly("0123456789abcdef");
}
bool validObject(const String &s) {
    return s.isNotEmpty() && s.length() <= 180 && s.endsWith(extension) &&
           s.dropLastCharacters((int)std::char_traits<char>::length(extension))
               .containsOnly("abcdefghijklmnopqrstuvwxyz0123456789-");
}
juce::CriticalSection &localLock() {
    static juce::CriticalSection lock;
    return lock;
}

template <class Fn> Result locked(const File &root, Fn &&fn) {
    // OS locks alone need not serialize independently created instances inside
    // a single host process. Neither lock is ever used from the sound thread.
    juce::ScopedLock local(localLock());
#if JUCE_MAC || JUCE_LINUX || JUCE_BSD
    // A DAW can load AU and VST3 into one process. Their static mutexes are
    // distinct, while POSIX record locks are process-owned. flock on separate
    // file descriptions also serializes those two images. Keep the lock in
    // OS temporary storage: scanning an empty library must not create it.
    auto lockfile = File::getSpecialLocation(File::tempDirectory)
                        .getChildFile("qenterra-morph-presets-v1-" +
                                      String(static_cast<juce::int64>(getuid())) + ".lock");
    int fd = ::open(lockfile.getFullPathName().toRawUTF8(), O_RDWR | O_CLOEXEC | O_CREAT | O_NOFOLLOW, 0600);
    if (fd < 0)
        return fail("Could not open the preset library lock.");
    struct CloseFd {
        int fd;
        ~CloseFd() { ::close(fd); }
    } closeFd{fd};
    struct stat status{};
    if (::fstat(fd, &status) != 0 || !S_ISREG(status.st_mode) || status.st_uid != ::getuid())
        return fail("Invalid preset library lock.");
    auto timeout = juce::Time::getMillisecondCounterHiRes() + 5000.0;
    while (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if ((errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) ||
            juce::Time::getMillisecondCounterHiRes() >= timeout)
            return fail("Preset library is busy; try again.");
        juce::Thread::sleep(10);
    }
#else
    juce::InterProcessLock lock("QenTerraMorphPresetLibraryV1");
    if (!lock.enter(5000))
        return fail("Preset library is busy; try again.");
    struct Unlock {
        juce::InterProcessLock &lock;
        ~Unlock() { lock.exit(); }
    } unlock{lock};
#endif
    if (root == File() || root.isSymbolicLink())
        return fail("Invalid preset library location.");
    return fn();
}
auto path(const File &f) {
    return std::filesystem::path(
        std::u8string(reinterpret_cast<const char8_t *>(f.getFullPathName().toRawUTF8())));
}
bool inTree(const File &candidate, const File &parent) {
    if (parent == File())
        return false;
    std::error_code ec;
    auto c = std::filesystem::weakly_canonical(path(candidate), ec);
    if (ec)
        return true;
    auto p = std::filesystem::weakly_canonical(path(parent), ec);
    if (ec)
        return true;
    auto mismatch = std::mismatch(p.begin(), p.end(), c.begin(), c.end());
    if (mismatch.first == p.end())
        return true;
    // Existing case-insensitive volumes and aliased mount points need file
    // identity, not merely lexical string comparison.
    if (!std::filesystem::exists(p, ec))
        return false;
    for (auto cursor = c; !cursor.empty(); cursor = cursor.parent_path()) {
        ec.clear();
        if (std::filesystem::equivalent(cursor, p, ec))
            return true;
        if (cursor == cursor.root_path())
            break;
    }
    return false;
}
bool atomicRename(const File &from, const File &to) {
    // JUCE's generic move is allowed to fall back to copy/delete if native
    // rename fails. A transaction must fail rather than take that path.
    std::error_code ec;
    std::filesystem::rename(path(from), path(to), ec);
    return !ec;
}
struct MetaCache {
    juce::int64 bytes, modified;
    Metadata metadata;
};
std::map<String, MetaCache> &metadataIndex() {
    // Process-local acceleration only; catalog.xml remains the source of truth.
    static std::map<String, MetaCache> index;
    return index;
}
Result peekIndexed(const File &f, Metadata &out) {
    auto &index = metadataIndex();
    auto name = f.getFullPathName();
    auto size = f.getSize(), time = f.getLastModificationTime().toMilliseconds();
    auto found = index.find(name);
    if (found != index.end() && size > 0 && found->second.bytes == size && found->second.modified == time) {
        out = found->second.metadata;
        return Result::ok();
    }
    if (auto r = peek(f, out); r.failed())
        return r;
    if (index.size() >= maxRows)
        index.clear();
    index[name] = {size, time, out};
    return Result::ok();
}

Result loadXml(const File &file, const char *tag, std::unique_ptr<XmlElement> &out) {
    if (file.isSymbolicLink())
        return fail("Linked library index refused.");
    if (!file.exists()) {
        out = std::make_unique<XmlElement>(tag);
        out->setAttribute("version", 1);
        return Result::ok();
    }
    if (!file.existsAsFile() || file.getSize() <= 0 || file.getSize() > maxCatalogBytes)
        return fail("Invalid library index size.");
    auto xml = file.loadFileAsString();
    if (xml.containsIgnoreCase("<!"))
        return fail("Unsupported library index markup.");
    auto parsed = juce::XmlDocument::parse(xml);
    if (!parsed || !parsed->hasTagName(tag) || parsed->getStringAttribute("version") != "1" ||
        parsed->getNumChildElements() > (int)maxRows)
        return fail("Invalid library index; the original has not been overwritten.");
    out = std::move(parsed);
    return Result::ok();
}
Result writeXml(const File &file, const XmlElement &xml) {
    if (file.isSymbolicLink())
        return fail("Linked library index refused.");
    auto contents = xml.toString(XmlElement::TextFormat().singleLine().withoutHeader());
    if (contents.getNumBytesAsUTF8() > maxCatalogBytes)
        return fail("Library index limit reached.");
    if (auto r = file.getParentDirectory().createDirectory(); r.failed())
        return r;
    juce::TemporaryFile temp(file);
    if (!temp.getFile().replaceWithData(contents.toRawUTF8(), contents.getNumBytesAsUTF8()))
        return fail("Could not write library index.");
    // Preserve the last committed catalog separately, before the atomic rename.
    if (file.existsAsFile()) {
        auto backup = file.getSiblingFile(file.getFileName() + ".previous");
        juce::TemporaryFile b(backup);
        if (backup.isSymbolicLink() || !file.copyFileTo(b.getFile()) || !atomicRename(b.getFile(), backup))
            return fail("Could not back up previous library index.");
    }
    return atomicRename(temp.getFile(), file) ? Result::ok() : fail("Could not commit library index.");
}

// Two copies of the *same* committed membership, including deletion markers.
// The intent marker disallows automatic restoration from a potentially stale
// checkpoint if a process died between replacing the catalog and its mirror.
String catalogDigest(const XmlElement &xml) {
    XmlElement payload(xml);
    payload.removeAttribute("seal");
    auto text = payload.toString(XmlElement::TextFormat().singleLine().withoutHeader());
    return juce::SHA256(text.toRawUTF8(), text.getNumBytesAsUTF8()).toHexString();
}
Result putCatalog(const File &root, const XmlElement &input) {
    XmlElement xml(input);
    xml.setAttribute("seal", catalogDigest(input));
    auto head = root.getChildFile("catalog.xml"), checkpoint = root.getChildFile("catalog-checkpoint.xml"),
         intent = root.getChildFile("catalog-writing");
    if (checkpoint.isSymbolicLink() || checkpoint.isDirectory() || intent.isSymbolicLink() ||
        intent.isDirectory())
        return fail("Invalid catalog recovery files.");
    if (auto r = root.createDirectory(); r.failed())
        return r;
    auto text = xml.toString(XmlElement::TextFormat().singleLine().withoutHeader());
    if (text.getNumBytesAsUTF8() > maxCatalogBytes)
        return fail("Library index limit reached.");
    juce::TemporaryFile mirror(checkpoint);
    if (!mirror.getFile().replaceWithData(text.toRawUTF8(), text.getNumBytesAsUTF8()))
        return fail("Cannot stage recovery catalog.");
    bool wasPending = intent.exists();
    if (auto r = intent.create(); r.failed())
        return r;
    if (auto r = writeXml(head, xml); r.failed()) {
        if (!wasPending)
            intent.deleteFile();
        return r;
    }
    // A successful head replacement is the commit point. Do not remove its
    // immutable audio if the secondary copy fails; leave intent to fail closed.
    if (atomicRename(mirror.getFile(), checkpoint))
        intent.deleteFile();
    return Result::ok();
}
struct Ref {
    String object, previous;
    bool trash = false;
    String title;
    std::uint64_t revision = 1;
};
struct Tx {
    File root, factory, objects;
    std::map<String, Ref> refs;
    Rows entries;
    std::vector<File> staged;
    bool committed = false;
    Tx(const File &r, const File &f) : root(r), factory(f), objects(r.getChildFile("Objects")) {}
    ~Tx() {
        if (!committed)
            for (auto &f : staged)
                f.deleteFile();
    }
    Result open(const File &recoverySource = {}) {
        if (objects.isSymbolicLink())
            return fail("Linked object directory refused.");
        std::unique_ptr<XmlElement> xml;
        auto head = root.getChildFile("catalog.xml"),
             checkpoint = root.getChildFile("catalog-checkpoint.xml");
        if (recoverySource == File() && !head.exists()) {
            bool history = checkpoint.exists() || root.getChildFile("catalog.xml.previous").exists() ||
                           root.getChildFile("catalog-writing").exists();
            // Only count owned preset objects; a failed staged transaction may
            // leave an empty directory on an otherwise pristine installation.
            history = history || objects.getNumberOfChildFiles(File::findFiles, "*.morphpreset") > 0;
            if (history)
                return fail("Preset catalog is missing. Refresh to recover its committed copy.");
        }
        if (auto r = loadXml(recoverySource == File() ? head : recoverySource, "catalog", xml); r.failed())
            return r;
        auto seal = xml->getStringAttribute("seal");
        if ((seal.isNotEmpty() && seal != catalogDigest(*xml)) ||
            (seal.isEmpty() && (recoverySource != File() || checkpoint.exists())))
            return fail("Catalog integrity check failed. Refresh to recover its committed copy.");
        for (auto *e : xml->getChildIterator()) {
            auto id = e->getStringAttribute("id"), name = e->getStringAttribute("file"),
                 prev = e->getStringAttribute("previous");
            if (!e->hasTagName("entry") || !validKey(id) || !validObject(name) ||
                (prev.isNotEmpty() && !validObject(prev)) || refs.count(id))
                return fail("Invalid library entry.");
            Ref ref{name, prev, e->getBoolAttribute("trash"), e->getStringAttribute("title"), 1};
            auto rev = e->getStringAttribute("revision");
            if (rev.isNotEmpty()) {
                auto t = rev.toStdString();
                std::uint64_t n = 0;
                auto parsed = std::from_chars(t.data(), t.data() + t.size(), n);
                if (parsed.ec != std::errc{} || parsed.ptr != t.data() + t.size() || !n)
                    return fail("Invalid saved catalog revision.");
                ref.revision = n;
            }
            refs.emplace(id, ref);
            if (ref.trash)
                continue;
            Entry entry;
            entry.file = objects.getChildFile(name);
            auto checked = entry.file.isSymbolicLink() ? fail("Linked preset refused.")
                                                       : peekIndexed(entry.file, entry.metadata);
            if (checked.failed() || key(entry.metadata.id) != id) {
                entry.metadata = {};
                entry.metadata.id = id;
                entry.metadata.revision = ref.revision;
                entry.metadata.name = ref.title.isNotEmpty() ? ref.title : "Unavailable preset";
                entry.problem =
                    "Preset file is missing or damaged. Restore a previous revision or import a copy.";
            }
            entries.emplace(id, std::move(entry));
        }
        // Factory files are external read-only stock assets; no factory patch
        // is installed by a scan. At most one bank-directory level is allowed.
        if (factory.isDirectory() && !factory.isSymbolicLink()) {
            auto scanFolder = [&](const File &folder) -> Result {
                for (auto &item :
                     juce::RangedDirectoryIterator(folder, false, "*.morphpreset", File::findFiles)) {
                    const auto f = item.getFile();
                    if (f.isSymbolicLink())
                        continue;
                    Entry e;
                    e.file = f;
                    e.factory = true;
                    // Factory assets can be replaced in place by an installer
                    // preserving both length and timestamp: inspect actual header.
                    auto status = peek(f, e.metadata);
                    auto id = key(e.metadata.id);
                    if (status.failed() || entries.count(id) || refs.count(id)) {
                        auto identity = String("invalid-factory:") + f.getRelativePathFrom(factory);
                        do {
                            id = juce::SHA256(identity.toRawUTF8(), identity.getNumBytesAsUTF8())
                                     .toHexString()
                                     .substring(0, 32);
                            identity += "!";
                        } while (entries.count(id) || refs.count(id));
                        e.metadata = {};
                        e.metadata.id = id;
                        e.metadata.name = f.getFileNameWithoutExtension();
                        e.problem =
                            status.failed() ? "Damaged factory preset." : "Duplicate factory identity.";
                    }
                    if (entries.size() >= maxRows)
                        return fail("Too many presets.");
                    entries.emplace(id, std::move(e));
                }
                return Result::ok();
            };
            if (auto r = scanFolder(factory); r.failed())
                return r;
            int dirs = 0;
            for (auto &item : juce::RangedDirectoryIterator(factory, false, "*", File::findDirectories)) {
                if (++dirs > 1024)
                    return fail("Too many factory bank directories.");
                const auto f = item.getFile();
                if (!f.isSymbolicLink())
                    if (auto r = scanFolder(f); r.failed())
                        return r;
            }
        }
        return Result::ok();
    }
    void sweepObsolete(bool explicitRefresh) const {
        // Only plugin-generated, retired object revisions are eligible. An
        // orphan's age begins when first OBSERVED unreferenced, not when the
        // musician created the preset. Never purge soft-deleted presets.
        auto retained = root.getChildFile("Retirements"), last = retained.getChildFile("last-sweep");
        auto checkpoint = root.getChildFile("catalog-checkpoint.xml");
        if (!objects.isDirectory() || objects.isSymbolicLink() || retained.isSymbolicLink() ||
            last.isSymbolicLink() || !checkpoint.existsAsFile() || checkpoint.isSymbolicLink() ||
            root.getChildFile("catalog-writing").exists() ||
            root.getNumberOfChildFiles(File::findFiles, "catalog-damaged-*.xml") > 0)
            return;
        auto now = juce::Time::getCurrentTime();
        if (!explicitRefresh && last.existsAsFile() &&
            now - last.getLastModificationTime() < juce::RelativeTime::days(1))
            return;
        for (auto &[id, entry] : entries)
            if (!entry.factory && entry.problem.isNotEmpty())
                return;
        std::set<String> live;
        for (auto &[id, ref] : refs) {
            live.insert(ref.object);
            live.insert(ref.previous);
        }
        for (auto ledger : {checkpoint, root.getChildFile("catalog.xml.previous")}) {
            if (!ledger.exists())
                continue;
            std::unique_ptr<XmlElement> x;
            if (ledger.isSymbolicLink() || loadXml(ledger, "catalog", x).failed())
                return;
            auto seal = x->getStringAttribute("seal");
            if (seal.isEmpty() || seal != catalogDigest(*x))
                return;
            for (auto *row : x->getChildIterator()) {
                auto object = row->getStringAttribute("file"), prev = row->getStringAttribute("previous");
                if (!row->hasTagName("entry") || !validObject(object) ||
                    (prev.isNotEmpty() && !validObject(prev)))
                    return;
                live.insert(object);
                live.insert(prev);
            }
        }
        if (retained.createDirectory().failed())
            return;
        for (auto &item : juce::RangedDirectoryIterator(objects, false, "*.morphpreset", File::findFiles)) {
            auto file = item.getFile();
            auto name = file.getFileName();
            auto stem = file.getFileNameWithoutExtension();
            // The final two components of a private object's filename are
            // preset UUID and revision nonce. Arbitrary user files are ignored.
            auto tail = stem.lastIndexOfChar('-');
            if (tail < 1 || !validKey(stem.substring(tail + 1)))
                continue;
            auto left = stem.substring(0, tail);
            auto sep = left.lastIndexOfChar('-');
            if (sep < 1 || !validKey(left.substring(sep + 1)) || file.isSymbolicLink() || !validObject(name))
                continue;
            auto marker = retained.getChildFile(name + ".since");
            if (marker.isSymbolicLink() || marker.isDirectory())
                continue;
            if (live.count(name)) {
                if (marker.existsAsFile())
                    marker.deleteFile();
                continue;
            }
            if (!marker.exists()) {
                marker.create();
                continue;
            }
            if (now - marker.getLastModificationTime() < juce::RelativeTime::days(14))
                continue;
            Metadata identified;
            if (peek(file, identified).failed() || key(identified.id) != left.substring(sep + 1))
                continue;
            if (file.deleteFile()) {
                marker.deleteFile();
                metadataIndex().erase(file.getFullPathName());
            }
        }
        if (last.create().wasOk())
            last.setLastModificationTime(now);
    }
    Result publish() {
        if (refs.size() > maxRows)
            return fail("Too many library entries.");
        XmlElement x("catalog");
        x.setAttribute("version", 1);
        for (auto &[id, ref] : refs) {
            auto *e = x.createNewChildElement("entry");
            e->setAttribute("id", id);
            e->setAttribute("file", ref.object);
            e->setAttribute("title", ref.title);
            e->setAttribute("revision", String((juce::uint64)ref.revision));
            if (ref.previous.isNotEmpty())
                e->setAttribute("previous", ref.previous);
            if (ref.trash)
                e->setAttribute("trash", true);
        }
        auto r = putCatalog(root, x);
        committed = r.wasOk();
        if (committed)
            sweepObsolete(false);
        return r;
    }
    Result stage(const Document &d) {
        if (auto r = objects.createDirectory(); r.failed())
            return r;
        // Never overwrite live objects. Current and previous names remain
        // valid for active OS drags, crash recovery and reversible deletion.
        String name = Library::safeSlug(d.metadata.name) + "-" + key(d.metadata.id) + "-" + Library::newId() +
                      extension;
        if (!validObject(name))
            return fail("Invalid preset identity.");
        auto file = objects.getChildFile(name);
        if (file.exists() || file.isSymbolicLink())
            return fail("Could not allocate preset revision.");
        staged.push_back(file);
        if (auto r = writeAtomic(file, d); r.failed())
            return r;
        auto id = key(d.metadata.id);
        auto &ref = refs[id];
        ref.previous = ref.object;
        ref.object = name;
        ref.trash = false;
        ref.title = d.metadata.name;
        ref.revision = d.metadata.revision;
        entries[id] = Entry{d.metadata, file, false, false, 0};
        return Result::ok();
    }
    Result saveDoc(Document &d) {
        if (d.metadata.id.isEmpty()) {
            d.metadata.id = Library::newId();
            d.metadata.revision = 1;
        }
        auto k = key(d.metadata.id);
        auto it = entries.find(k);
        if (it != entries.end()) {
            if (it->second.factory)
                return fail("Factory is read-only. Save a copy.");
            if (it->second.problem.isNotEmpty())
                return fail(it->second.problem);
            if (it->second.metadata.revision != d.metadata.revision)
                return fail("This preset changed in another instance. Reload it or save a copy.");
            if (d.metadata.revision == std::numeric_limits<std::uint64_t>::max())
                return fail("Revision limit reached.");
            ++d.metadata.revision;
        } else if (refs.count(k))
            return fail("This preset was deleted. Save a new copy.");
        else
            d.metadata.revision = 1;
        return stage(d);
    }
};
template <class Fn> Result work(const File &root, const File &factory, Fn &&fn) {
    return locked(root, [&] {
        Tx tx(root, factory);
        if (auto r = tx.open(); r.failed())
            return r;
        return fn(tx);
    });
}

Result readPrefs(const File &root, std::unique_ptr<XmlElement> &xml) {
    auto r = loadXml(root.getChildFile("personal.xml"), "personal", xml);
    if (r.failed())
        return r;
    for (auto *e : xml->getChildIterator())
        if (!e->hasTagName("pref") || !validKey(e->getStringAttribute("id")))
            return fail("Invalid personal preset preferences.");
    return Result::ok();
}
Result atomicExport(const File &dest, const std::function<Result(juce::FileOutputStream &)> &fn) {
    if (!dest.getParentDirectory().isDirectory() || dest.isSymbolicLink() || dest.isDirectory())
        return fail("Choose a regular file in an existing folder.");
    juce::TemporaryFile temp(dest);
    {
        juce::FileOutputStream out(temp.getFile());
        if (out.failedToOpen())
            return out.getStatus();
        if (auto r = fn(out); r.failed())
            return r;
        out.flush();
        if (auto r = out.getStatus(); r.failed())
            return r;
    }
    return atomicRename(temp.getFile(), dest) ? Result::ok() : fail("Could not finish export.");
}
Result exportPath(const File &dest, const File &root, const File &factory) {
    if (dest.isSymbolicLink() || dest.isDirectory() || inTree(dest, root) || inTree(dest, factory))
        return fail("Choose a destination outside the managed preset library.");
    return Result::ok();
}
} // namespace
File Library::defaultRoot() {
#if JUCE_MAC
    auto base = File::getSpecialLocation(File::userHomeDirectory).getChildFile("Library/Application Support");
#elif JUCE_LINUX || JUCE_BSD
    auto data = juce::SystemStats::getEnvironmentVariable("XDG_DATA_HOME", {});
    auto base = File::isAbsolutePath(data)
                    ? File(data)
                    : File::getSpecialLocation(File::userHomeDirectory).getChildFile(".local/share");
#else
    auto base = File::getSpecialLocation(File::userApplicationDataDirectory);
#endif
    return base.getChildFile("QenTerra/Morph/Presets");
}
Library::Library(File r, File f)
    : root(std::move(r)), factory(f == File() ? root.getChildFile("Factory") : std::move(f)) {}
String Library::newId() {
    return juce::Uuid().toString();
}
String Library::safeSlug(const String &name) {
    String slug;
    for (auto c : name.toLowerCase()) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            slug += String::charToString(c);
        else if (slug.isNotEmpty() && !slug.endsWithChar('-'))
            slug += "-";
        if (slug.length() >= 52)
            break;
    }
    slug = slug.trimCharactersAtEnd("-");
    return slug.isEmpty() ? "preset" : slug;
}
Result Library::scan(std::vector<Entry> &out) const {
    return work(root, factory, [&](Tx &tx) {
        std::unique_ptr<XmlElement> prefs;
        if (auto r = readPrefs(root, prefs); r.failed())
            return r;
        for (auto *e : prefs->getChildIterator()) {
            auto it = tx.entries.find(e->getStringAttribute("id"));
            if (it != tx.entries.end()) {
                it->second.favorite = e->getBoolAttribute("favorite");
                it->second.lastUsed = e->getStringAttribute("lastUsed").getLargeIntValue();
            }
        }
        std::vector<Entry> list;
        list.reserve(tx.entries.size());
        for (auto &row : tx.entries)
            list.push_back(std::move(row.second));
        std::stable_sort(list.begin(), list.end(), [](auto &a, auto &b) {
            return a.metadata.name.compareIgnoreCase(b.metadata.name) < 0;
        });
        out.swap(list);
        return Result::ok();
    });
}
Result Library::rebuildIndex(std::vector<Entry> &out) const {
    auto r = locked(root, [&] {
        metadataIndex().clear();
        Tx probe(root, factory);
        if (auto first = probe.open(); first.wasOk()) {
            probe.sweepObsolete(true);
            return Result::ok();
        }
        auto head = root.getChildFile("catalog.xml"), other = root.getChildFile("catalog-checkpoint.xml");
        if (root.getChildFile("catalog-writing").exists() || !other.existsAsFile() ||
            other.isSymbolicLink() || head.isSymbolicLink() || head.isDirectory())
            return fail("Cannot safely identify the latest membership. Existing presets and backups were "
                        "left untouched.");
        Tx recovery(root, factory);
        if (auto checked = recovery.open(other); checked.failed())
            return checked;
        // Never destroy damaged original evidence. Previous-generation catalog
        // alone is insufficient: blindly replaying it could undo a deletion.
        if (head.existsAsFile()) {
            auto preserved = root.getChildFile("catalog-damaged-" + newId() + ".xml");
            if (!head.copyFileTo(preserved))
                return fail("Could not preserve damaged catalog.");
        }
        juce::TemporaryFile temp(head);
        if (!other.copyFileTo(temp.getFile()) || !atomicRename(temp.getFile(), head))
            return fail("Could not restore the checked catalog copy.");
        return Result::ok();
    });
    if (r.failed())
        return r;
    return scan(out);
}
Result Library::load(const String &id, Document &out) const {
    return work(root, factory, [&](Tx &tx) {
        auto it = tx.entries.find(key(id));
        if (it == tx.entries.end())
            return fail("Preset not found.");
        if (it->second.problem.isNotEmpty())
            return fail(it->second.problem);
        Document checked;
        if (auto r = read(it->second.file, checked); r.failed())
            return r;
        if (key(checked.metadata.id) != key(id))
            return fail("Preset identity changed; refresh the library.");
        out = std::move(checked);
        return Result::ok();
    });
}
Result Library::save(const Document &input, Metadata &saved) {
    return work(root, factory, [&](Tx &tx) {
        auto d = input;
        if (auto r = tx.saveDoc(d); r.failed())
            return r;
        if (auto r = tx.publish(); r.failed())
            return r;
        saved = d.metadata;
        return Result::ok();
    });
}
Result Library::duplicate(const String &id, const String &name, Metadata &saved) {
    return work(root, factory, [&](Tx &tx) {
        auto it = tx.entries.find(key(id));
        if (it == tx.entries.end())
            return fail("Preset not found.");
        Document d;
        if (auto r = read(it->second.file, d); r.failed())
            return r;
        if (it->second.problem.isNotEmpty() || key(d.metadata.id) != key(id))
            return fail("Unavailable preset identity.");
        d.metadata.id = {};
        d.metadata.name = name;
        d.metadata.revision = 1;
        if (auto r = tx.saveDoc(d); r.failed())
            return r;
        if (auto r = tx.publish(); r.failed())
            return r;
        saved = d.metadata;
        return Result::ok();
    });
}
Result Library::editMetadata(const Metadata &edited, Metadata &saved) {
    return work(root, factory, [&](Tx &tx) {
        auto it = tx.entries.find(key(edited.id));
        if (it == tx.entries.end())
            return fail("Preset not found.");
        if (it->second.factory)
            return fail("Factory is read-only. Save a copy.");
        Document d;
        if (auto r = read(it->second.file, d); r.failed())
            return r;
        if (it->second.problem.isNotEmpty() || key(d.metadata.id) != key(edited.id))
            return fail("Unavailable preset identity.");
        d.metadata = edited;
        if (auto r = tx.saveDoc(d); r.failed())
            return r;
        if (auto r = tx.publish(); r.failed())
            return r;
        saved = d.metadata;
        return Result::ok();
    });
}
Result Library::remove(const String &id) {
    return work(root, factory, [&](Tx &tx) {
        auto it = tx.refs.find(key(id));
        if (it == tx.refs.end() || it->second.trash)
            return fail("User preset not found. Factory is read-only.");
        it->second.trash = true;
        return tx.publish();
    });
}
Result Library::restoreDeleted(const String &id) {
    return work(root, factory, [&](Tx &tx) {
        auto row = tx.refs.find(key(id));
        if (row == tx.refs.end() || !row->second.trash)
            return fail("Deleted User preset not found.");
        auto file = tx.objects.getChildFile(row->second.object);
        Document checked;
        if (file.isSymbolicLink())
            return fail("Linked preset refused.");
        if (auto r = read(file, checked); r.failed())
            return r;
        if (key(checked.metadata.id) != row->first)
            return fail("Backup identity mismatch.");
        row->second.trash = false;
        return tx.publish();
    });
}
Result Library::restorePrevious(const String &id, Metadata &saved) {
    return work(root, factory, [&](Tx &tx) {
        auto row = tx.refs.find(key(id));
        auto current = tx.entries.find(key(id));
        if (row == tx.refs.end() || current == tx.entries.end() || row->second.previous.isEmpty())
            return fail("No previous User preset revision.");
        auto previous = tx.objects.getChildFile(row->second.previous);
        if (previous.isSymbolicLink())
            return fail("Linked backup refused.");
        Document d;
        if (auto r = read(previous, d); r.failed())
            return r;
        if (key(d.metadata.id) != row->first)
            return fail("Backup identity mismatch.");
        auto highest = std::max(current->second.metadata.revision, d.metadata.revision);
        if (highest == std::numeric_limits<std::uint64_t>::max())
            return fail("Revision limit reached.");
        d.metadata.revision = highest + 1;
        auto goodBackup = row->second.previous;
        if (auto r = tx.stage(d); r.failed())
            return r;
        row->second.previous = goodBackup;
        if (auto r = tx.publish(); r.failed())
            return r;
        saved = d.metadata;
        return Result::ok();
    });
}
Result Library::batchEdit(const StringArray &ids, const String *category, const StringArray *tags,
                          std::vector<Metadata> *committed) {
    if (ids.isEmpty() || ids.size() > maxBankEntries || (!category && !tags))
        return fail("Invalid batch edit.");
    return work(root, factory, [&](Tx &tx) {
        std::set<String> seen;
        std::vector<Metadata> changes;
        for (auto &id : ids) {
            auto k = key(id);
            if (!seen.insert(k).second)
                continue;
            auto it = tx.entries.find(k);
            if (it == tx.entries.end() || it->second.factory)
                return fail("Batch edit requires User presets.");
            Document d;
            if (auto r = read(it->second.file, d); r.failed())
                return r;
            if (it->second.problem.isNotEmpty() || key(d.metadata.id) != k)
                return fail("Unavailable preset identity.");
            if (category)
                d.metadata.category = *category;
            if (tags)
                d.metadata.tags = *tags;
            if (auto r = tx.saveDoc(d); r.failed())
                return r;
            if (committed) changes.push_back(std::move(d.metadata));
        }
        auto result = tx.publish();
        if (result.wasOk() && committed) *committed = std::move(changes);
        return result;
    });
}
namespace {
Result pref(const File &root, const File &factory, const String &id, const char *attr, const String &val) {
    return work(root, factory, [&](Tx &tx) {
        auto k = key(id);
        if (!tx.entries.count(k))
            return fail("Preset not found.");
        std::unique_ptr<XmlElement> xml;
        if (auto r = readPrefs(root, xml); r.failed())
            return r;
        XmlElement *target = nullptr;
        for (auto *e : xml->getChildIterator())
            if (e->getStringAttribute("id") == k) {
                target = e;
                break;
            }
        if (!target) {
            if (xml->getNumChildElements() >= (int)maxRows)
                return fail("Too many personal preset preferences.");
            target = xml->createNewChildElement("pref");
            target->setAttribute("id", k);
        }
        target->setAttribute(attr, val);
        return writeXml(root.getChildFile("personal.xml"), *xml);
    });
}
} // namespace
Result Library::setFavorite(const String &id, bool v) {
    return pref(root, factory, id, "favorite", v ? "1" : "0");
}
Result Library::markUsed(const String &id) {
    return pref(root, factory, id, "lastUsed", String(juce::Time::currentTimeMillis()));
}
Result Library::exportPreset(const String &id, const File &dest) const {
    if (auto r = exportPath(dest, root, factory); r.failed())
        return r;
    Document d;
    if (auto r = load(id, d); r.failed())
        return r;
    return writeAtomic(dest, d);
}
Result Library::exportBank(const StringArray &ids, const File &dest) const {
    if (auto r = exportPath(dest, root, factory); r.failed())
        return r;
    if (ids.isEmpty() || ids.size() > maxBankEntries)
        return fail(String::fromUTF8("A bank must contain 1–256 presets."));
    struct Pinned {
        std::unique_ptr<juce::FileInputStream> input;
        String expectedId;
    };
    std::vector<Pinned> files;
    juce::int64 total = 16;
    std::set<String> seen;
    auto r = work(root, factory, [&](Tx &tx) {
        for (auto &id : ids) {
            auto k = key(id);
            if (!seen.insert(k).second)
                return fail("A preset occurs twice in this bank.");
            auto it = tx.entries.find(k);
            if (it == tx.entries.end())
                return fail("Bank preset not found.");
            auto f = it->second.file;
            auto n = f.getSize();
            if (n <= 0 || n > (juce::int64)maxDocumentBytes)
                return fail("Invalid preset size.");
            total += 8 + n;
            if (total > maxBankBytes)
                return fail("Bank exceeds 512 MiB.");
            auto input = std::make_unique<juce::FileInputStream>(f);
            if (input->failedToOpen())
                return input->getStatus();
            files.push_back({std::move(input), k});
        }
        return Result::ok();
    });
    if (r.failed())
        return r;
    return atomicExport(dest, [&](juce::FileOutputStream &out) {
        if (!out.write(bankMagic, 8) || !out.writeInt(1) || !out.writeInt((int)files.size()))
            return fail("Could not write bank header.");
        for (auto &[pinned, expectedId] : files) {
            // Validate and write exactly the same bytes rather than re-opening
            // mutable external factory files between checking and copying.
            auto &in = *pinned;
            auto n = in.getTotalLength();
            juce::MemoryBlock bytes;
            if (n <= 0 || n > (juce::int64)maxDocumentBytes || out.getPosition() + 8 + n > maxBankBytes)
                return fail("Invalid bank source.");
            if (in.failedToOpen() || in.readIntoMemoryBlock(bytes, (int)n) != n ||
                in.getPosition() != in.getTotalLength())
                return fail("Could not read bank source.");
            Document d;
            if (auto error = decode(bytes.getData(), bytes.getSize(), d); error.failed())
                return error;
            if (key(d.metadata.id) != expectedId)
                return fail("Bank source identity changed; refresh the library.");
            if (!out.writeInt64(n) || !out.write(bytes.getData(), bytes.getSize()))
                return fail("Could not write bank entry.");
        }
        return Result::ok();
    });
}
namespace {
bool equalBytes(const File &f, const juce::MemoryBlock &bytes) {
    if (f.getSize() != (juce::int64)bytes.getSize())
        return false;
    juce::FileInputStream in(f);
    if (in.failedToOpen())
        return false;
    auto *p = static_cast<const std::uint8_t *>(bytes.getData());
    std::array<std::uint8_t, 16384> buf{};
    for (std::size_t n = 0; n < bytes.getSize();) {
        auto count = std::min(buf.size(), bytes.getSize() - n);
        if (in.read(buf.data(), (int)count) != (int)count || std::memcmp(p + n, buf.data(), count) != 0)
            return false;
        n += count;
    }
    return true;
}
Result importOne(Tx &tx, const juce::MemoryBlock &bytes, ConflictPolicy policy, ImportReport &rep,
                 std::set<String> &seen) {
    Document d;
    if (auto r = decode(bytes.getData(), bytes.getSize(), d); r.failed())
        return r;
    auto k = key(d.metadata.id);
    if (!seen.insert(k).second)
        return fail("Duplicate identity inside one bank.");
    auto it = tx.entries.find(k);
    if (it != tx.entries.end() && equalBytes(it->second.file, bytes)) {
        ++rep.unchanged;
        rep.ids.add(it->second.metadata.id);
        return Result::ok();
    }
    if (it != tx.entries.end() || tx.refs.count(k)) {
        // An explicit replace must not mutate a stock preset or resurrect a
        // deleted patch unexpectedly. Only copy is allowed in those cases.
        if (policy == ConflictPolicy::ask ||
            (policy == ConflictPolicy::replace && (it == tx.entries.end() || it->second.factory))) {
            rep.conflicts.add(d.metadata.id);
            return Result::ok();
        }
        if (policy == ConflictPolicy::copy) {
            d.metadata.id = Library::newId();
            d.metadata.revision = 1;
            d.metadata.name = d.metadata.name.substring(0, 53) + " (copy)";
            ++rep.copied;
        } else {
            auto old = it->second.metadata.revision;
            if (old == std::numeric_limits<std::uint64_t>::max())
                return fail("Revision limit reached.");
            d.metadata.revision = std::max(old + 1, d.metadata.revision);
            ++rep.replaced;
        }
    } else
        ++rep.added;
    if (auto r = tx.stage(d); r.failed())
        return r;
    rep.ids.add(d.metadata.id);
    return Result::ok();
}
template <class Fn> Result importAll(const File &root, const File &factory, ImportReport &output, Fn &&fn) {
    ImportReport report;
    auto r = work(root, factory, [&](Tx &tx) {
        if (auto q = fn(tx, report); q.failed())
            return q;
        if (!report.conflicts.isEmpty())
            return fail("Conflicting preset IDs. Choose replace or import a copy.");
        return tx.staged.empty() ? Result::ok() : tx.publish();
    });
    if (r.failed()) {
        output = {};
        output.conflicts = std::move(report.conflicts);
    } else
        output = std::move(report);
    return r;
}
Result readSized(juce::FileInputStream &in, juce::int64 n, juce::MemoryBlock &bytes) {
    if (n <= 0 || n > (juce::int64)maxDocumentBytes || n > in.getTotalLength() - in.getPosition())
        return fail("Invalid preset payload length.");
    return in.readIntoMemoryBlock(bytes, (int)n) == n ? Result::ok() : fail("Truncated preset payload.");
}
} // namespace
Result Library::importPreset(const File &f, ConflictPolicy policy, ImportReport &report) {
    return importAll(root, factory, report, [&](Tx &tx, ImportReport &rp) {
        juce::FileInputStream in(f);
        if (in.failedToOpen())
            return in.getStatus();
        juce::MemoryBlock bytes;
        if (auto r = readSized(in, in.getTotalLength(), bytes); r.failed())
            return r;
        std::set<String> seen;
        return importOne(tx, bytes, policy, rp, seen);
    });
}
Result Library::importBank(const File &f, ConflictPolicy policy, ImportReport &report) {
    return importAll(root, factory, report, [&](Tx &tx, ImportReport &rp) {
        juce::FileInputStream in(f);
        if (in.failedToOpen())
            return in.getStatus();
        if (in.getTotalLength() < 16 || in.getTotalLength() > maxBankBytes)
            return fail("Invalid bank length.");
        char magic[8];
        if (in.read(magic, 8) != 8 || std::memcmp(magic, bankMagic, 8) != 0 || in.readInt() != 1)
            return fail("Unsupported bank format.");
        int n = in.readInt();
        if (n < 1 || n > maxBankEntries)
            return fail("Invalid bank entry count.");
        std::set<String> seen;
        for (int i = 0; i < n; ++i) {
            if (in.getTotalLength() - in.getPosition() < 8)
                return fail("Truncated bank.");
            juce::MemoryBlock bytes;
            if (auto r = readSized(in, in.readInt64(), bytes); r.failed())
                return r;
            if (auto r = importOne(tx, bytes, policy, rp, seen); r.failed())
                return r;
        }
        if (in.getPosition() != in.getTotalLength())
            return fail("Trailing bank data.");
        return Result::ok();
    });
}
Result Library::prepareDragExport(const String &id, File &prepared) const {
    // Drop receivers are outside our control. Never expose a live library
    // object to them, even if the drag was explicitly marked copy-only.
    return work(root, factory, [&](Tx &tx) {
        auto it = tx.entries.find(key(id));
        if (it == tx.entries.end())
            return fail("Preset not found.");
        juce::FileInputStream in(it->second.file);
        if (in.failedToOpen())
            return in.getStatus();
        juce::MemoryBlock bytes;
        if (auto r = readSized(in, in.getTotalLength(), bytes); r.failed())
            return r;
        Document doc;
        if (auto r = decode(bytes.getData(), bytes.getSize(), doc); r.failed())
            return r;
        if (it->second.problem.isNotEmpty() || key(doc.metadata.id) != key(id))
            return fail("Unavailable preset identity.");
        auto digest = juce::SHA256(bytes).toHexString();
        auto cache = root.getChildFile("DragExports");
        if (cache.isSymbolicLink())
            return fail("Linked drag cache refused.");
        if (auto r = cache.createDirectory(); r.failed())
            return r;
        auto dir = cache.getChildFile("drag-" + digest);
        if (dir.isSymbolicLink())
            return fail("Linked drag copy refused.");
        auto file = dir.getChildFile(safeSlug(doc.metadata.name) + extension);
        if (file.isSymbolicLink())
            return fail("Linked drag copy refused.");
        const auto now = juce::Time::getCurrentTime();
        const auto maxAge = juce::RelativeTime::days(2);
        int count = 0;
        juce::int64 total = 0;
        for (auto &d : juce::RangedDirectoryIterator(cache, false, "drag-*", File::findDirectories)) {
            auto sub = d.getFile();
            auto token = sub.getFileName().substring(5);
            if (sub.isSymbolicLink() || token.length() != 64 || !token.containsOnly("0123456789abcdef"))
                continue;
            // Each generated revision folder owns one leaf. Never recursively
            // delete an unknown file or follow symlinks placed in a cache.
            for (auto &child : juce::RangedDirectoryIterator(sub, false, "*.morphpreset", File::findFiles)) {
                auto f = child.getFile();
                if (f.isSymbolicLink() || !validObject(f.getFileName()))
                    continue;
                if (f != file && now - f.getLastModificationTime() > maxAge && f.deleteFile())
                    continue;
                ++count;
                total += std::max<juce::int64>(0, f.getSize());
            }
            if (sub != dir && !sub.containsSubDirectories() &&
                sub.getNumberOfChildFiles(File::findFiles) == 0)
                sub.deleteFile();
        }
        if (file.existsAsFile() && equalBytes(file, bytes)) {
            file.setLastModificationTime(now);
            prepared = file;
            return Result::ok();
        }
        auto projected = total - file.getSize() + static_cast<juce::int64>(bytes.getSize());
        if ((count >= 64 && !file.existsAsFile()) || projected > maxBankBytes)
            return fail("Drag cache is full. Use Export Preset instead.");
        if (auto r = dir.createDirectory(); r.failed())
            return r;
        if (auto r = atomicExport(file,
                                  [&](juce::FileOutputStream &out) {
                                      return out.write(bytes.getData(), bytes.getSize()) ? Result::ok()
                                             : out.getStatus().failed()                  ? out.getStatus()
                                                                        : fail("Could not stage drag copy.");
                                  });
            r.failed())
            return r;
        prepared = file;
        return Result::ok();
    });
}
} // namespace morph::instrument::preset
