#include "../src/instrument/presets/library.h"
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace morph::instrument::preset;
using juce::File;
using juce::Result;
using juce::String;
using juce::StringArray;

#define REQUIRE(e)                                                                                           \
    do {                                                                                                     \
        if (!(e))                                                                                            \
            throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #e);             \
    } while (false)
void ok(Result r) {
    if (r.failed())
        throw std::runtime_error(r.getErrorMessage().toStdString());
}
const Entry &find(const std::vector<Entry> &entries, const String &id) {
    for (auto &row : entries)
        if (row.metadata.id == id)
            return row;
    throw std::runtime_error("row missing");
}
Document makeDoc(const String &name) {
    Document d;
    d.metadata.name = name;
    d.metadata.author = "Artist";
    d.metadata.category = "Lead";
    d.metadata.bank = "Personal";
    d.metadata.tags = {"synthetic"};
    d.metadata.notes = "generated control fixture";
    auto audio = std::make_shared<morph::Audio>();
    audio->ch[0] = {0, .2f, -.5f, .9f};
    audio->ch[1] = {0, .3f, -.4f, .8f};
    d.slots[0] = {"source-a", audio};
    return d;
}
int main(int argc, char **argv) {
    if (argc == 4 && String(argv[1]) == "--fixture-writer") {
        auto root = File::getSpecialLocation(File::tempDirectory).getChildFile(String(argv[2]));
        // Tests never accept a general path as an output.
        if (!root.getFileName().startsWith("morph-test-") ||
            root.getParentDirectory() != File::getSpecialLocation(File::tempDirectory) || !root.isDirectory())
            return 2;
        Library fixture(root);
        Metadata meta;
        return fixture.save(makeDoc(argv[3]), meta).wasOk() ? 0 : 1;
    }
    juce::TemporaryFile dir(""), exports("");
    auto folder = dir.getFile(), external = exports.getFile();
    struct Cleanup {
        File a, b;
        ~Cleanup() {
            a.deleteRecursively();
            b.deleteRecursively();
        }
    } cleanup{folder, external};
    try {
        ok(external.createDirectory());
        Library lib(folder), other(folder);
        std::vector<Entry> rows;
        ok(lib.scan(rows));
        REQUIRE(rows.empty());
        REQUIRE(!folder.exists());
        auto userBank = external.getChildFile("set.morphbank"),
             portable = external.getChildFile("patch.morphpreset");
        Document lead = makeDoc("Soft Pluck"), bass = makeDoc("Soft Pluck");
        Metadata a, b;
        ok(lib.save(lead, a));
        ok(lib.save(bass, b));
        REQUIRE(a.id != b.id && a.revision == 1);
        ok(other.scan(rows));
        REQUIRE(rows.size() == 2);
        auto first = find(rows, a.id).file;
        Document loaded;
        ok(other.load(a.id, loaded));
        REQUIRE(loaded.slots[0].audio->ch[0] == lead.slots[0].audio->ch[0]);
        ok(lib.setFavorite(a.id, true));
        ok(other.markUsed(a.id));
        ok(lib.scan(rows));
        REQUIRE(find(rows, a.id).favorite && find(rows, a.id).lastUsed > 0);
        auto stale = loaded;
        loaded.metadata.name = "Warm Pluck";
        ok(lib.save(loaded, a));
        REQUIRE(a.revision == 2);
        REQUIRE(other.save(stale, b).failed()); // b unchanged by failure
        ok(lib.scan(rows));
        REQUIRE(find(rows, a.id).file != first && first.existsAsFile());
        REQUIRE(folder.getChildFile("catalog.xml.previous").existsAsFile());
        REQUIRE(Library::safeSlug("../ Outside! ") == "outside");
        REQUIRE(Library::safeSlug("Дым") == "preset");
        auto invalid = loaded;
        invalid.metadata.id = "../oops";
        REQUIRE(lib.save(invalid, b).failed());
        ok(lib.duplicate(a.id, "Fresh", b));
        REQUIRE(b.id != a.id && b.revision == 1);
        b.author = "Test Artist";
        ok(other.editMetadata(b, b));
        REQUIRE(b.revision == 2);
        StringArray tags{"dry", "bright"};
        String category = "Keys";
        ok(lib.batchEdit({a.id, b.id}, &category, &tags));
        ok(lib.scan(rows));
        REQUIRE(find(rows, b.id).metadata.tags == tags && find(rows, a.id).metadata.category == "Keys");
        auto beforeRev = find(rows, a.id).metadata.revision;
        REQUIRE(lib.batchEdit({a.id, "unknown"}, &category, nullptr).failed());
        ok(lib.scan(rows));
        REQUIRE(find(rows, a.id).metadata.revision == beforeRev);
        REQUIRE(lib.exportBank({}, userBank).getErrorMessage() == String::fromUTF8("A bank must contain 1–256 presets."));
        ok(lib.exportPreset(a.id, portable));
        ok(lib.exportBank({a.id, b.id}, userBank));
        auto targetRoot = external.getChildFile("recipient"),
             factory = external.getChildFile("protected-factory");
        Library target(targetRoot, factory);
        ImportReport report;
        ok(target.importBank(userBank, ConflictPolicy::ask, report));
        REQUIRE(report.added == 2);
        ok(target.importBank(userBank, ConflictPolicy::ask, report));
        REQUIRE(report.unchanged == 2);
        ok(target.importPreset(portable, ConflictPolicy::ask, report));
        REQUIRE(report.unchanged == 1);
        auto native = Document{};
        ok(target.load(a.id, native));
        REQUIRE(native.metadata.tags == tags);
        ok(target.scan(rows));
        REQUIRE(!find(rows, a.id).favorite && find(rows, a.id).lastUsed == 0);
        auto imported = makeDoc("Different");
        imported.metadata.id = a.id;
        imported.metadata.revision = 1;
        imported.values[0] = .89f;
        auto collision = external.getChildFile("different.morphpreset");
        ok(writeAtomic(collision, imported));
        REQUIRE(target.importPreset(collision, ConflictPolicy::ask, report).failed());
        REQUIRE(report.conflicts.contains(a.id));
        ok(target.importPreset(collision, ConflictPolicy::copy, report));
        REQUIRE(report.copied == 1 && report.ids[0] != a.id);
        ok(target.importPreset(collision, ConflictPolicy::replace, report));
        REQUIRE(report.replaced == 1);
        ok(target.load(a.id, native));
        REQUIRE(native.values[0] == .89f && native.metadata.revision == beforeRev + 1);
        juce::MemoryBlock badBytes;
        REQUIRE(userBank.loadFileAsData(badBytes));
        badBytes.setSize(badBytes.getSize() - 1);
        auto bad = external.getChildFile("damaged.morphbank");
        REQUIRE(bad.replaceWithData(badBytes.getData(), badBytes.getSize()));
        auto emptyRoot = external.getChildFile("empty");
        Library empty(emptyRoot);
        REQUIRE(empty.importBank(bad, ConflictPolicy::ask, report).failed());
        ok(empty.scan(rows));
        REQUIRE(rows.empty());
        auto objDir = emptyRoot.getChildFile("Objects");
        REQUIRE(objDir.getNumberOfChildFiles(File::findFiles) == 0);
        File drag, again;
        ok(target.prepareDragExport(a.id, drag));
        ok(target.prepareDragExport(a.id, again));
        REQUIRE(drag == again && drag.getFileName() == "different.morphpreset");
        ok(target.scan(rows));
        REQUIRE(drag != find(rows, a.id).file);
        REQUIRE(drag.deleteFile());
        ok(target.load(a.id, native));
        REQUIRE(native.values[0] == .89f);
        ok(target.prepareDragExport(a.id, drag));
        REQUIRE(drag.existsAsFile());
        REQUIRE(drag.setLastModificationTime(juce::Time::getCurrentTime() - juce::RelativeTime::days(3)));
        ok(target.prepareDragExport(b.id, again));
        REQUIRE(!drag.exists());
        // A missing active object quarantines that row, not the whole library.
        auto isolatedFolder = external.getChildFile("recovery");
        Library repair(isolatedFolder);
        Metadata damagedId, okId, extraId;
        ok(repair.save(makeDoc("Repair Me"), damagedId));
        Document edit;
        ok(repair.load(damagedId.id, edit));
        edit.metadata.name = "Broken Revision";
        ok(repair.save(edit, damagedId));
        ok(repair.save(makeDoc("Independent"), okId));
        ok(repair.scan(rows));
        REQUIRE(find(rows, damagedId.id).file.deleteFile());
        ok(repair.scan(rows));
        REQUIRE(find(rows, damagedId.id).problem.isNotEmpty());
        REQUIRE(find(rows, damagedId.id).metadata.name == "Broken Revision");
        ok(repair.load(okId.id, edit));
        REQUIRE(edit.metadata.name == "Independent");
        ok(repair.save(makeDoc("Still usable"), extraId));
        REQUIRE(repair.load(damagedId.id, edit).failed());
        ok(repair.restorePrevious(damagedId.id, damagedId));
        ok(repair.load(damagedId.id, edit));
        REQUIRE(edit.metadata.name == "Repair Me" && edit.metadata.revision == 3);
        ok(repair.remove(okId.id)); // latest committed membership has a tombstone
        auto head = isolatedFolder.getChildFile("catalog.xml"),
             checkpoint = isolatedFolder.getChildFile("catalog-checkpoint.xml");
        REQUIRE(head.deleteFile());
        REQUIRE(repair.scan(rows).failed());
        REQUIRE(repair.save(makeDoc("Do not start empty"), extraId).failed());
        REQUIRE(!head.exists());
        ok(repair.rebuildIndex(rows));
        REQUIRE(head.hasIdenticalContentTo(checkpoint));
        REQUIRE(rows.size() == 2);
        REQUIRE(repair.load(okId.id, edit).failed());
        REQUIRE(find(rows, damagedId.id).problem.isEmpty());
        ok(repair.restoreDeleted(okId.id));
        REQUIRE(head.replaceWithText("<catalog version=\"1\"/>"));
        REQUIRE(repair.scan(rows).failed());
        ok(repair.rebuildIndex(rows));
        REQUIRE(rows.size() == 3);
        REQUIRE(isolatedFolder.getNumberOfChildFiles(File::findFiles, "catalog-damaged-*.xml") == 1);
        // A stale previous generation must not be replayed as if it were the latest.
        REQUIRE(head.deleteFile() && checkpoint.deleteFile() &&
                isolatedFolder.getChildFile("catalog.xml.previous").existsAsFile());
        REQUIRE(repair.rebuildIndex(rows).failed());
        REQUIRE(repair.save(makeDoc("Still no reset"), extraId).failed());
        REQUIRE(!head.exists());
        // Collection waits 14 days from *first observed retirement*. Active,
        // preceding, prior-transaction and soft-deleted objects remain pinned.
        auto gcRoot = external.getChildFile("gc");
        Library gc(gcRoot);
        Metadata live, trashed;
        ok(gc.save(makeDoc("Hidden but restorable"), trashed));
        ok(gc.scan(rows));
        auto tomb = find(rows, trashed.id).file;
        ok(gc.remove(trashed.id));
        ok(gc.save(makeDoc("Many edits"), live));
        std::vector<File> revisions;
        for (int i = 0; i < 10; ++i) {
            ok(gc.scan(rows));
            revisions.push_back(find(rows, live.id).file);
            if (i < 9) {
                Document v;
                ok(gc.load(live.id, v));
                v.metadata.notes = String(i);
                ok(gc.save(v, live));
            }
        }
        auto arbitrary = gcRoot.getChildFile("Objects/user-file.morphpreset");
        REQUIRE(revisions[0].copyFileTo(arbitrary));
        ok(gc.rebuildIndex(rows));
        for (auto &rev : revisions)
            REQUIRE(rev.existsAsFile());
        REQUIRE(tomb.existsAsFile());
        auto retired = gcRoot.getChildFile("Retirements");
        for (size_t i = 0; i < revisions.size(); ++i) {
            auto mark = retired.getChildFile(revisions[i].getFileName() + ".since");
            if (i < 7) {
                REQUIRE(mark.existsAsFile());
                REQUIRE(mark.setLastModificationTime(juce::Time::getCurrentTime() -
                                                     juce::RelativeTime::days(15)));
            } else
                REQUIRE(!mark.exists());
        }
        ok(gc.rebuildIndex(rows));
        for (size_t i = 0; i < revisions.size(); ++i)
            REQUIRE(revisions[i].existsAsFile() == (i >= 7));
        REQUIRE(arbitrary.existsAsFile() && tomb.existsAsFile());
        ok(gc.restoreDeleted(trashed.id));
        ok(gc.load(trashed.id, edit));
        REQUIRE(edit.metadata.name == "Hidden but restorable");
        ok(gc.restorePrevious(live.id, live));
        ok(gc.load(live.id, edit));
        REQUIRE(edit.metadata.notes == "7");
        // Original export must survive a failed attempt to replace it.
        auto before = userBank.getSize();
        REQUIRE(lib.exportBank({a.id, "unknown"}, userBank).failed());
        REQUIRE(userBank.getSize() == before);
        // Metadata-only scan does not decode payload. Full load must still fail closed.
        ok(factory.createDirectory());
        auto fd = makeDoc("Stock");
        fd.metadata.id = Library::newId();
        auto stock = factory.getChildFile("stock.morphpreset");
        ok(writeAtomic(stock, fd));
        ok(target.scan(rows));
        REQUIRE(find(rows, fd.metadata.id).factory);
        REQUIRE(target.save(fd, b).failed());
        REQUIRE(target.remove(fd.metadata.id).failed());
        REQUIRE(target.exportPreset(a.id, stock).failed());
        ok(target.duplicate(fd.metadata.id, "My Stock", b));
        REQUIRE(b.id != fd.metadata.id);
        // An external installer can preserve length and mtime while genuinely
        // replacing a factory preset with a different UUID.
        auto stamp = stock.getLastModificationTime();
        auto sourceSize = stock.getSize();
        auto changedFd = fd;
        changedFd.metadata.id = Library::newId();
        ok(writeAtomic(stock, changedFd));
        REQUIRE(stock.getSize() == sourceSize && stock.setLastModificationTime(stamp));
        REQUIRE(target.load(fd.metadata.id, native).failed());
        ok(target.scan(rows));
        REQUIRE(find(rows, changedFd.metadata.id).factory);
        ok(target.load(changedFd.metadata.id, native));
        fd = changedFd;
        ok(target.load(a.id, native));
        REQUIRE(native.values[0] == .89f);
        auto brokenStock = factory.getChildFile("broken-stock.morphpreset");
        REQUIRE(brokenStock.replaceWithText("bad"));
        ok(target.scan(rows));
        REQUIRE(std::any_of(rows.begin(), rows.end(),
                            [](auto &e) { return e.factory && e.problem.isNotEmpty(); }));
        ok(target.load(a.id, native));
        REQUIRE(native.values[0] == .89f);
        juce::MemoryBlock damaged;
        REQUIRE(stock.loadFileAsData(damaged));
        static_cast<unsigned char *>(damaged.getData())[damaged.getSize() - 1] ^= 1;
        REQUIRE(stock.replaceWithData(damaged.getData(), damaged.getSize()));
        ok(target.scan(rows));
        REQUIRE(target.load(fd.metadata.id, native).failed());
        REQUIRE(native.values[0] == .89f);
        ok(lib.scan(rows));
        auto oldRev = find(rows, a.id).file;
        ok(lib.remove(a.id));
        ok(other.scan(rows));
        REQUIRE(
            std::none_of(rows.begin(), rows.end(), [&](const Entry &e) { return e.metadata.id == a.id; }));
        REQUIRE(oldRev.existsAsFile());
        // Concurrent writers on different instances must not lose one another's save.
        std::atomic<int> done{0};
        auto save = [&](Library &l, const char *s) {
            Metadata m;
            if (l.save(makeDoc(s), m).wasOk())
                ++done;
        };
        std::thread t1(save, std::ref(lib), "One"), t2(save, std::ref(other), "Two");
        t1.join();
        t2.join();
        REQUIRE(done == 2);
        ok(other.scan(rows));
        REQUIRE(rows.size() == 4);
        ok(lib.restoreDeleted(a.id));
        ok(other.rebuildIndex(rows));
        REQUIRE(find(rows, a.id).metadata.revision == beforeRev);
        auto restored = Metadata{};
        ok(lib.restorePrevious(a.id, restored));
        REQUIRE(restored.category == "Lead" && restored.revision == beforeRev + 1);
        // A failed catalogue rename after staging PCM leaves the previous
        // working preset and catalog byte-identical.
        auto rollbackRoot = external.getChildFile("fault");
        Library rollback(rollbackRoot);
        Metadata kept;
        ok(rollback.save(makeDoc("Preserve me"), kept));
        auto backupPath = rollbackRoot.getChildFile("catalog.xml.previous");
        ok(backupPath.createDirectory());
        juce::MemoryBlock prevCat;
        REQUIRE(rollbackRoot.getChildFile("catalog.xml").loadFileAsData(prevCat));
        REQUIRE(rollback.save(makeDoc("No partial save"), b).failed());
        ok(rollback.scan(rows));
        REQUIRE(rows.size() == 1);
        juce::MemoryBlock nextCat;
        REQUIRE(rollbackRoot.getChildFile("catalog.xml").loadFileAsData(nextCat));
        REQUIRE(prevCat == nextCat);
        REQUIRE(rollbackRoot.getChildFile("Objects").getNumberOfChildFiles(File::findFiles) == 1);
        auto tmp = File::getSpecialLocation(File::tempDirectory);
        auto hostRoot = tmp.getChildFile("morph-test-" + Library::newId());
        struct HostCleanup {
            File folder;
            ~HostCleanup() { folder.deleteRecursively(); }
        } hostCleanup{hostRoot};
        ok(hostRoot.createDirectory());
        auto executable = File::getSpecialLocation(File::currentExecutableFile);
        juce::ChildProcess host1, host2;
        REQUIRE(host1.start(
            StringArray{executable.getFullPathName(), "--fixture-writer", hostRoot.getFileName(), "First"}));
        REQUIRE(host2.start(
            StringArray{executable.getFullPathName(), "--fixture-writer", hostRoot.getFileName(), "Second"}));
        REQUIRE(host1.waitForProcessToFinish(20000) && host2.waitForProcessToFinish(20000));
        REQUIRE(host1.getExitCode() == 0 && host2.getExitCode() == 0);
        Library hosts(hostRoot);
        ok(hosts.scan(rows));
        REQUIRE(rows.size() == 2);
        std::cout << "Preset library transactions, stock safety, portability, collision, rollback and "
                     "concurrency passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
