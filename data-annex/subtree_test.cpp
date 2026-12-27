#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "data-annex/subtree.h"
#include "defines_base.h"
#include "lib/volumelib.h"

namespace fs = std::filesystem;
using annex::Batch;
using annex::Filter;
using annex::HistoryEntry;
using annex::Location;
using annex::Record;
using annex::Removed;
using annex::Subtree;
using annex::Tag;

// data on the disk (not in a tmpfs /tmp): a subtree needs a volume with a UUID;
// the subtrees above the tests directory (e.g. one in the home directory) are not seen
static fs::path testDirectory(const std::string& name) {
    const fs::path tests = fs::current_path() / TMP_DIRECTORY / "data_annex_test";
    const fs::path directory = tests / name;
    fs::remove_all(directory);
    fs::create_directories(directory);
    Subtree::setSearchCeiling(fs::canonical(tests));
    return fs::canonical(directory);
}

static void writeText(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << text;
}

static Location internal(const std::string& path) {
    return Location{std::nullopt, path};
}

static void shiftMtime(const fs::path& path, int seconds) {
    fs::last_write_time(path, fs::last_write_time(path) + std::chrono::seconds(seconds));
}

TEST(DataAnnexTest, CreateOpenLocate) {
    const fs::path root = testDirectory("create");
    printf("[create] %s\n", root.c_str());
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));
    ASSERT_TRUE(fs::is_regular_file(root / DATA_ANNEX_DB_FILENAME));
    ASSERT_FALSE(fs::exists(root / (std::string(DATA_ANNEX_DB_FILENAME) + NEW_FILE_EXTENSION)));
    const std::string uuid = subtree->subtreeUuid();
    ASSERT_EQ(uuid.size(), 36u);
    subtree.reset();

    printf("[create] a second create fails, open keeps the uuid\n");
    ASSERT_FALSE(Subtree::create(root, subtree));
    ASSERT_TRUE(Subtree::open(root, subtree));
    ASSERT_EQ(subtree->subtreeUuid(), uuid);

    printf("[create] locate from a deep path, none outside\n");
    std::optional<fs::path> located;
    ASSERT_TRUE(Subtree::locate(root / "a" / "b" / "c.txt", located));
    ASSERT_TRUE(located.has_value());
    ASSERT_EQ(*located, root);
    ASSERT_TRUE(Subtree::locate(root.parent_path(), located));
    ASSERT_FALSE(located.has_value());

    printf("[create] the search ceiling below the subtree hides it, a path outside the ceiling is not limited\n");
    const fs::path ceiling = Subtree::searchCeiling();
    fs::create_directories(root / "low" / "deep");
    Subtree::setSearchCeiling(root / "low");
    ASSERT_TRUE(Subtree::locate(root / "low" / "deep", located));
    ASSERT_FALSE(located.has_value());
    ASSERT_TRUE(Subtree::locate(root / "a", located));
    ASSERT_TRUE(located.has_value());
    ASSERT_EQ(*located, root);
    printf("[create] the parent of the ceiling itself is not looked for\n");
    ASSERT_TRUE(Subtree::locateParent(root / "low", located));
    ASSERT_FALSE(located.has_value());
    Subtree::setSearchCeiling(ceiling);
    ASSERT_TRUE(Subtree::locateParent(root / "low", located));
    ASSERT_TRUE(located.has_value());
    ASSERT_EQ(*located, root);
    ASSERT_TRUE(Subtree::locate(root / "low" / "deep", located));
    ASSERT_TRUE(located.has_value());
    ASSERT_EQ(*located, root);

    printf("[create] open without a database fails\n");
    std::unique_ptr<Subtree> none;
    ASSERT_FALSE(Subtree::open(root.parent_path(), none));
}

TEST(DataAnnexTest, RegisterFindTagsHistory) {
    const fs::path root = testDirectory("register");
    writeText(root / "a.txt", "alpha");
    writeText(root / "d" / "b.txt", "beta");
    writeText(root / "d" / "e" / "c.txt", "alpha");
    fs::create_symlink("a.txt", root / "link.txt");
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));

    printf("[register] add 3 files with a tag\n");
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("a.txt"), internal("d/b.txt"), internal("d/e/c.txt")},
        {{"source", "test"}}, uuids));
    ASSERT_EQ(uuids.size(), 3u);
    std::optional<Record> record;
    ASSERT_TRUE(subtree->get(uuids[1], record));
    ASSERT_TRUE(record.has_value());
    ASSERT_EQ(record->location.path, "d/b.txt");
    ASSERT_EQ(record->size, 4u);
    ASSERT_FALSE(record->removed.has_value());

    printf("[register] refused: a duplicate path, a symlink, '..', the database, a missing file\n");
    std::vector<UuidBytes> refused;
    ASSERT_FALSE(subtree->add({internal("a.txt")}, {}, refused));
    ASSERT_FALSE(subtree->add({internal("link.txt")}, {}, refused));
    ASSERT_FALSE(subtree->add({internal("../x.txt")}, {}, refused));
    ASSERT_FALSE(subtree->add({internal(DATA_ANNEX_DB_FILENAME)}, {}, refused));
    ASSERT_FALSE(subtree->add({internal("missing.txt")}, {}, refused));
    ASSERT_TRUE(refused.empty());

    printf("[register] find by prefix, hash, tags\n");
    std::vector<Record> records;
    Filter byPrefix;
    byPrefix.pathPrefix = "d/";
    ASSERT_TRUE(subtree->find(byPrefix, records));
    ASSERT_EQ(records.size(), 2u);
    Filter byHash;
    byHash.hash = record->hash;
    ASSERT_TRUE(subtree->find(byHash, records));
    ASSERT_EQ(records.size(), 1u);
    ASSERT_TRUE(subtree->get(uuids[0], record));
    byHash.hash = record->hash;
    ASSERT_TRUE(subtree->find(byHash, records));
    ASSERT_EQ(records.size(), 2u) << "a.txt and d/e/c.txt have the same content";
    ASSERT_TRUE(subtree->tagAdd(uuids[2], {"quality", "good"}));
    Filter byTags;
    byTags.tags = {{"source", ""}, {"quality", "good"}};
    ASSERT_TRUE(subtree->find(byTags, records));
    ASSERT_EQ(records.size(), 1u);
    ASSERT_EQ(records[0].uuid, uuids[2]);

    printf("[register] resolve\n");
    std::optional<fs::path> resolved;
    ASSERT_TRUE(subtree->resolve(uuids[2], resolved));
    ASSERT_TRUE(resolved.has_value());
    ASSERT_EQ(*resolved, root / "d/e/c.txt");

    printf("[register] tags: list, remove\n");
    std::vector<Tag> tags;
    ASSERT_TRUE(subtree->tagList(uuids[2], tags));
    ASSERT_EQ(tags.size(), 2u);
    ASSERT_TRUE(subtree->tagRemove(uuids[2], {"quality", "good"}));
    ASSERT_TRUE(subtree->tagList(uuids[2], tags));
    ASSERT_EQ(tags.size(), 1u);
    ASSERT_FALSE(subtree->tagAdd(UuidBytes{}, {"x", ""}));

    printf("[register] history: insert, tag insert, tag insert, tag delete\n");
    std::vector<HistoryEntry> history;
    ASSERT_TRUE(subtree->history(uuids[2], history));
    ASSERT_EQ(history.size(), 4u);
    ASSERT_EQ(history[0].action, "insert");
    ASSERT_TRUE(history[0].record.has_value());
    ASSERT_TRUE(history[0].opId.has_value());
    ASSERT_EQ(history[3].action, "delete");
    ASSERT_TRUE(history[3].tag.has_value());
    ASSERT_EQ(history[3].tag->type, "quality");

    printf("[register] an edit bypassing the library is journaled without op_id; content is immutable\n");
    {
        SqliteDb db;
        ASSERT_TRUE(db.open(root / DATA_ANNEX_DB_FILENAME, false));
        ASSERT_TRUE(db.exec("UPDATE register SET mtime = mtime + 1 WHERE path = 'a.txt'"));
        ASSERT_FALSE(db.exec("UPDATE register SET size = 0 WHERE path = 'a.txt'"));
    }
    ASSERT_TRUE(subtree->history(uuids[0], history));
    ASSERT_EQ(history.size(), 3u);
    ASSERT_EQ(history[2].action, "update");
    ASSERT_FALSE(history[2].opId.has_value());
}

TEST(DataAnnexTest, TouchReplaceRelocateRemoved) {
    const fs::path root = testDirectory("lifecycle");
    writeText(root / "a.txt", "alpha");
    writeText(root / "b.txt", "beta");
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("a.txt"), internal("b.txt")}, {{"k", "v"}}, uuids));

    printf("[lifecycle] touch accepts a new mtime of the same content\n");
    shiftMtime(root / "a.txt", 10);
    ASSERT_TRUE(subtree->touch(uuids[0]));
    std::optional<Record> record;
    ASSERT_TRUE(subtree->get(uuids[0], record));
    PathStat stat;
    ASSERT_TRUE(statPath(root / "a.txt", stat));
    ASSERT_EQ(record->mtimeNs, stat.mtimeNs);

    printf("[lifecycle] touch refuses a changed content, replace accepts it\n");
    writeText(root / "a.txt", "alpha 2");
    ASSERT_FALSE(subtree->touch(uuids[0]));
    UuidBytes replacement{};
    ASSERT_TRUE(subtree->replace(uuids[0], replacement));
    ASSERT_NE(replacement, uuids[0]);
    ASSERT_TRUE(subtree->get(uuids[0], record));
    ASSERT_EQ(record->removed, Removed::replaced);
    ASSERT_TRUE(subtree->get(replacement, record));
    ASSERT_FALSE(record->removed.has_value());
    ASSERT_EQ(record->location.path, "a.txt");
    std::vector<Tag> tags;
    ASSERT_TRUE(subtree->tagList(replacement, tags));
    ASSERT_EQ(tags.size(), 1u);
    ASSERT_FALSE(subtree->replace(replacement, replacement)) << "unchanged content";

    printf("[lifecycle] a vanished file: missing, then relocated\n");
    fs::create_directories(root / "moved");
    fs::rename(root / "b.txt", root / "moved" / "b.txt");
    ASSERT_TRUE(subtree->markRemoved(uuids[1], Removed::missing));
    ASSERT_FALSE(subtree->relocate(uuids[1], internal("a.txt"))) << "another content";
    ASSERT_TRUE(subtree->relocate(uuids[1], internal("moved/b.txt")));
    ASSERT_TRUE(subtree->get(uuids[1], record));
    ASSERT_FALSE(record->removed.has_value());
    ASSERT_EQ(record->location.path, "moved/b.txt");

    printf("[lifecycle] a replaced record is not relocated\n");
    ASSERT_FALSE(subtree->relocate(uuids[0], internal("a.txt")));
    Filter all;
    all.includeRemoved = true;
    std::vector<Record> records;
    ASSERT_TRUE(subtree->find(all, records));
    ASSERT_EQ(records.size(), 3u);
}

TEST(DataAnnexTest, Batch) {
    const fs::path root = testDirectory("batch");
    writeText(root / "a.txt", "alpha");
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("a.txt")}, {}, uuids));
    const UuidBytes uuid = uuids[0];

    printf("[batch] committed: two tags in one operation\n");
    {
        Batch batch(*subtree);
        ASSERT_TRUE(batch.begin("tagging", "two tags"));
        ASSERT_TRUE(subtree->tagAdd(uuid, {"a", "1"}));
        ASSERT_TRUE(subtree->tagAdd(uuid, {"b", "2"}));
        ASSERT_TRUE(batch.commit());
    }
    std::vector<HistoryEntry> history;
    ASSERT_TRUE(subtree->history(uuid, history));
    ASSERT_EQ(history.size(), 3u);
    ASSERT_EQ(history[1].opId, history[2].opId);
    ASSERT_NE(history[0].opId, history[1].opId);

    printf("[batch] not committed: rolled back\n");
    {
        Batch batch(*subtree);
        ASSERT_TRUE(batch.begin("tagging", ""));
        ASSERT_TRUE(subtree->tagAdd(uuid, {"c", "3"}));
    }
    std::vector<Tag> tags;
    ASSERT_TRUE(subtree->tagList(uuid, tags));
    ASSERT_EQ(tags.size(), 2u);

    printf("[batch] failed pre-checks do not spoil the batch\n");
    {
        Batch batch(*subtree);
        ASSERT_TRUE(batch.begin("tagging", ""));
        ASSERT_TRUE(subtree->tagAdd(uuid, {"d", "4"}));
        ASSERT_FALSE(subtree->relocate(uuid, internal("missing.txt")));
        ASSERT_FALSE(subtree->markRemoved(UuidBytes{}, Removed::deleted));
        ASSERT_TRUE(subtree->tagAdd(uuid, {"e", "5"}));
        Batch second(*subtree);
        ASSERT_FALSE(second.begin("nested", ""));
        ASSERT_TRUE(batch.commit());
    }
    ASSERT_TRUE(subtree->tagList(uuid, tags));
    ASSERT_EQ(tags.size(), 4u) << "pre-checks failed without touching the batch";

    printf("[batch] a failed SQL edit (a duplicate path) spoils the batch: commit rolls back\n");
    {
        Batch batch(*subtree);
        ASSERT_TRUE(batch.begin("tagging", ""));
        ASSERT_TRUE(subtree->tagAdd(uuid, {"f", "6"}));
        std::vector<UuidBytes> duplicate;
        ASSERT_FALSE(subtree->add({internal("a.txt")}, {}, duplicate));
        ASSERT_FALSE(subtree->tagAdd(uuid, {"g", "7"}));
        ASSERT_FALSE(batch.commit());
    }
    ASSERT_TRUE(subtree->tagList(uuid, tags));
    ASSERT_EQ(tags.size(), 4u);
}

TEST(DataAnnexTest, AdoptFromParent) {
    const fs::path root = testDirectory("adopt");
    writeText(root / "top.txt", "top");
    writeText(root / "sub" / "x.txt", "x");
    writeText(root / "sub" / "y" / "z.txt", "z");
    writeText(root / "subway.txt", "not under sub/");
    std::unique_ptr<Subtree> parent;
    ASSERT_TRUE(Subtree::create(root, parent));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(parent->add({internal("top.txt"), internal("sub/x.txt"), internal("sub/y/z.txt"),
        internal("subway.txt")}, {{"origin", "parent"}}, uuids));

    printf("[adopt] create a nested subtree: its records move there\n");
    std::unique_ptr<Subtree> child;
    ASSERT_TRUE(Subtree::create(root / "sub", child));
    std::optional<Record> record;
    ASSERT_TRUE(child->get(uuids[2], record));
    ASSERT_TRUE(record.has_value());
    ASSERT_EQ(record->location.path, "y/z.txt");
    ASSERT_FALSE(record->removed.has_value());
    std::vector<Tag> tags;
    ASSERT_TRUE(child->tagList(uuids[2], tags));
    ASSERT_EQ(tags.size(), 1u);
    ASSERT_TRUE(parent->get(uuids[2], record));
    ASSERT_EQ(record->removed, Removed::moved);
    ASSERT_TRUE(parent->get(uuids[3], record));
    ASSERT_FALSE(record->removed.has_value()) << "subway.txt is not under sub/";
    ASSERT_TRUE(child->get(uuids[0], record));
    ASSERT_FALSE(record.has_value());

    printf("[adopt] the parent refuses paths inside the nested subtree\n");
    writeText(root / "sub" / "new.txt", "new");
    std::vector<UuidBytes> refused;
    ASSERT_FALSE(parent->add({internal("sub/new.txt")}, {}, refused));

    printf("[adopt] a repeated adoption finds nothing\n");
    std::size_t adopted = 99;
    ASSERT_TRUE(child->adoptFromParent(adopted));
    ASSERT_EQ(adopted, 0u);
}

// an intent as a failed file action leaves it (the environment for recover())
static void insertPendingOperation(const fs::path& root, const std::string& kind, const UuidBytes& uuid,
        const std::string& from, const std::string& to, const std::string& subtreeTo, const std::string& note) {
    SqliteDb db;
    ASSERT_TRUE(db.open(root / DATA_ANNEX_DB_FILENAME, false));
    SqliteStatement insert;
    ASSERT_TRUE(db.prepare("INSERT INTO operations(kind, uuid, path_from, path_to, subtree_to, note)"
        " VALUES (?1, ?2, ?3, nullif(?4, ''), nullif(?5, ''), nullif(?6, ''))", insert));
    ASSERT_TRUE(insert.bindText(1, kind));
    ASSERT_TRUE(insert.bindBlob(2, uuid.data(), uuid.size()));
    ASSERT_TRUE(insert.bindText(3, from));
    ASSERT_TRUE(insert.bindText(4, to));
    ASSERT_TRUE(insert.bindText(5, subtreeTo));
    ASSERT_TRUE(insert.bindText(6, note));
    ASSERT_TRUE(insert.run());
}

static annex::PathClass classOf(const Subtree& subtree, const std::string& path) {
    annex::Classification classification;
    EXPECT_TRUE(subtree.classify(path, classification)) << path;
    return classification.pathClass;
}

TEST(DataAnnexTest, RulesAndClassify) {
    using annex::PathClass;
    using annex::Rule;
    using annex::RuleKind;
    using annex::RuleScope;
    const fs::path root = testDirectory("rules");
    writeText(root / "repo" / ".git" / "HEAD", "ref");
    writeText(root / "repo" / "src.cpp", "code");
    writeText(root / "repo" / "keep.txt", "kept");
    writeText(root / ".idea" / "ws.xml", "ide");
    writeText(root / "build" / "x.tmp", "tmp");
    writeText(root / "docs" / "a" / "b.md", "doc");
    writeText(root / "plain.txt", "plain");
    writeText(root / "repo" / "sub" / "x.txt", "nested");
    writeText(root / "repo" / "sub" / "inner" / ".git" / "HEAD", "ref");
    writeText(root / "repo" / "sub" / "inner" / "z.txt", "z");
    writeText(root / "repo" / "sub" / "a.tmp", "tmp");
    fs::create_symlink("plain.txt", root / "link.txt");
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));

    printf("[rules] add: .git container, .idea match, *.tmp, docs/** with priorities\n");
    std::int64_t gitId = 0;
    std::int64_t id = 0;
    ASSERT_TRUE(subtree->ruleAdd({0, ".git", RuleScope::container, RuleKind::foreign, 0}, gitId));
    ASSERT_TRUE(subtree->ruleAdd({0, ".idea", RuleScope::match, RuleKind::foreign, 0}, id));
    ASSERT_TRUE(subtree->ruleAdd({0, "*.tmp", RuleScope::match, RuleKind::derived, 100}, id));
    ASSERT_TRUE(subtree->ruleAdd({0, "docs/**", RuleScope::match, RuleKind::description, 0}, id));
    ASSERT_TRUE(subtree->ruleAdd({0, "docs/a", RuleScope::match, RuleKind::derived, 5}, id));
    ASSERT_FALSE(subtree->ruleAdd({0, "a/../b", RuleScope::match, RuleKind::derived, 0}, id));
    ASSERT_FALSE(subtree->ruleAdd({0, ".git", RuleScope::container, RuleKind::derived, 0}, id)) << "unique";
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("repo/keep.txt")}, {}, uuids));

    printf("[rules] classify in the root subtree\n");
    ASSERT_EQ(classOf(*subtree, "repo/src.cpp"), PathClass::foreign);
    ASSERT_EQ(classOf(*subtree, "repo"), PathClass::foreign);
    ASSERT_EQ(classOf(*subtree, "repo/keep.txt"), PathClass::registered);
    ASSERT_EQ(classOf(*subtree, ".idea/ws.xml"), PathClass::foreign);
    ASSERT_EQ(classOf(*subtree, "build/x.tmp"), PathClass::derived);
    ASSERT_EQ(classOf(*subtree, "docs/a/b.md"), PathClass::derived) << "priority 5 over 0";
    ASSERT_EQ(classOf(*subtree, "docs/c.md"), PathClass::description);
    ASSERT_EQ(classOf(*subtree, "plain.txt"), PathClass::unknown);
    ASSERT_EQ(classOf(*subtree, "link.txt"), PathClass::symlink);
    ASSERT_EQ(classOf(*subtree, DATA_ANNEX_DB_FILENAME), PathClass::description);
    annex::Classification classification;
    ASSERT_FALSE(subtree->classify("/abs", classification));

    printf("[rules] update and remove\n");
    ASSERT_TRUE(subtree->ruleUpdate({id, "docs/a", RuleScope::match, RuleKind::foreign, 5}));
    ASSERT_EQ(classOf(*subtree, "docs/a/b.md"), PathClass::foreign);
    ASSERT_TRUE(subtree->ruleRemove(id));
    ASSERT_EQ(classOf(*subtree, "docs/a/b.md"), PathClass::description);
    ASSERT_FALSE(subtree->ruleRemove(id));

    printf("[rules] a nested subtree: the boundary for containers above, inherited rules, local first\n");
    std::unique_ptr<Subtree> nested;
    ASSERT_TRUE(Subtree::create(root / "repo" / "sub", nested));
    ASSERT_EQ(classOf(*subtree, "repo/sub/x.txt"), PathClass::nestedSubtree);
    ASSERT_EQ(classOf(*nested, "x.txt"), PathClass::unknown) << "repo/.git above the boundary does not act";
    ASSERT_EQ(classOf(*nested, "inner/z.txt"), PathClass::foreign) << "the inherited .git rule";
    ASSERT_TRUE(nested->classify("inner/z.txt", classification));
    ASSERT_TRUE(classification.rule.has_value());
    ASSERT_TRUE(classification.rule->inherited);
    ASSERT_EQ(classification.rule->origin, root);
    ASSERT_EQ(classOf(*nested, "a.tmp"), PathClass::derived);
    ASSERT_TRUE(nested->ruleAdd({0, "*.tmp", RuleScope::match, RuleKind::description, 0}, id));
    ASSERT_EQ(classOf(*nested, "a.tmp"), PathClass::description) << "a local rule over the inherited priority 100";
    std::vector<annex::EffectiveRule> rules;
    ASSERT_TRUE(nested->ruleList(true, rules));
    ASSERT_EQ(rules.size(), 5u);
    ASSERT_TRUE(nested->ruleList(false, rules));
    ASSERT_EQ(rules.size(), 1u);
}

TEST(DataAnnexTest, ScanVerifyFindOriginal) {
    using annex::FileState;
    const fs::path root = testDirectory("scan");
    writeText(root / "a.txt", "alpha");
    writeText(root / "b.txt", "beta");
    writeText(root / "c.txt", "gamma");
    writeText(root / "d.txt", "delta");
    writeText(root / "e.txt", "epsilon");
    writeText(root / "f.txt", "phi-0");
    writeText(root / "repo" / ".git" / "HEAD", "ref");
    writeText(root / "nested" / "n.txt", "nested content");
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));
    std::int64_t id = 0;
    ASSERT_TRUE(subtree->ruleAdd({0, ".git", annex::RuleScope::container, annex::RuleKind::foreign, 0}, id));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("a.txt"), internal("b.txt"), internal("c.txt"), internal("d.txt"),
        internal("e.txt"), internal("f.txt")}, {}, uuids));
    std::unique_ptr<Subtree> nested;
    ASSERT_TRUE(Subtree::create(root / "nested", nested));
    std::vector<UuidBytes> nestedUuids;
    ASSERT_TRUE(nested->add({internal("n.txt")}, {}, nestedUuids));

    printf("[scan] modify b, move c, delete d, touch e, corrupt f, add new, a symlink\n");
    writeText(root / "b.txt", "beta 2");
    fs::create_directories(root / "moved");
    fs::rename(root / "c.txt", root / "moved" / "c.txt");
    fs::remove(root / "d.txt");
    shiftMtime(root / "e.txt", 5);
    const auto fTime = fs::last_write_time(root / "f.txt");
    writeText(root / "f.txt", "phi-1");
    fs::last_write_time(root / "f.txt", fTime);
    writeText(root / "new.txt", "new");
    fs::create_symlink("a.txt", root / "link.txt");

    annex::ScanReport report;
    ASSERT_TRUE(subtree->scan(annex::Depth::quick, {}, report));
    printf("[scan] quick: unknown %zu, missing %zu, moves %zu, changed %zu, nested %zu, symlinks %zu\n",
        report.unknown.size(), report.missing.size(), report.moves.size(), report.changed.size(),
        report.nested.size(), report.symlinks.size());
    ASSERT_TRUE(report.complete);
    ASSERT_EQ(report.unknown, std::vector<std::string>{"new.txt"});
    ASSERT_EQ(report.missing, (std::vector<UuidBytes>{uuids[2], uuids[3]})) << "a move candidate does not hide missing";
    ASSERT_EQ(report.moves.size(), 1u);
    ASSERT_EQ(report.moves[0].uuid, uuids[2]);
    ASSERT_EQ(report.moves[0].paths, std::vector<std::string>{"moved/c.txt"});
    ASSERT_EQ(report.nested, std::vector<std::string>{"nested"});
    ASSERT_EQ(report.symlinks, std::vector<std::string>{"link.txt"});
    ASSERT_EQ(report.changed.size(), 2u);
    ASSERT_EQ(report.changed[0].uuid, uuids[1]);
    ASSERT_EQ(report.changed[0].state, FileState::modified);
    ASSERT_EQ(report.changed[1].uuid, uuids[4]);
    ASSERT_EQ(report.changed[1].state, FileState::needsFull);

    printf("[scan] full: e touched, f suspected\n");
    ASSERT_TRUE(subtree->scan(annex::Depth::full, {}, report));
    ASSERT_EQ(report.changed.size(), 3u);
    ASSERT_EQ(report.changed[1].state, FileState::touched);
    ASSERT_EQ(report.changed[2].uuid, uuids[5]);
    ASSERT_EQ(report.changed[2].state, FileState::suspectCorruption);

    printf("[scan] interrupted by the progress callback\n");
    ASSERT_TRUE(subtree->scan(annex::Depth::full, [](std::uint64_t, std::uint64_t) { return false; }, report));
    ASSERT_FALSE(report.complete);
    ASSERT_TRUE(report.missing.empty());

    printf("[verify] ok, needs_full, touched, missing; hash_at after a full check\n");
    FileState state = FileState::ok;
    ASSERT_TRUE(subtree->verify(uuids[0], annex::Depth::quick, state));
    ASSERT_EQ(state, FileState::ok);
    ASSERT_TRUE(subtree->verify(uuids[4], annex::Depth::quick, state));
    ASSERT_EQ(state, FileState::needsFull);
    ASSERT_TRUE(subtree->verify(uuids[4], annex::Depth::full, state));
    ASSERT_EQ(state, FileState::touched);
    ASSERT_TRUE(subtree->verify(uuids[3], annex::Depth::quick, state));
    ASSERT_EQ(state, FileState::missing);

    printf("[findOriginal] outside copies: of a registered, of a nested, of a removed one\n");
    const fs::path outside = testDirectory("scan_outside");
    fs::copy_file(root / "a.txt", outside / "a.copy");
    fs::copy_file(root / "nested" / "n.txt", outside / "n.copy");
    writeText(outside / "d.copy", "delta");
    writeText(outside / "none.copy", "zzzzz");
    ASSERT_TRUE(subtree->markRemoved(uuids[3], Removed::deleted));
    std::vector<annex::Original> originals;
    ASSERT_TRUE(subtree->findOriginal(outside / "a.copy", originals));
    ASSERT_EQ(originals.size(), 1u);
    ASSERT_EQ(originals[0].record.uuid, uuids[0]);
    ASSERT_TRUE(subtree->findOriginal(outside / "n.copy", originals));
    ASSERT_EQ(originals.size(), 1u);
    ASSERT_EQ(originals[0].subtreeRoot, root / "nested");
    ASSERT_TRUE(subtree->findOriginal(outside / "d.copy", originals));
    ASSERT_EQ(originals.size(), 1u);
    ASSERT_EQ(originals[0].record.removed, Removed::deleted);
    ASSERT_TRUE(subtree->findOriginal(outside / "none.copy", originals));
    ASSERT_TRUE(originals.empty());
}

TEST(DataAnnexTest, FileActions) {
    const fs::path base = testDirectory("files");
    const fs::path root = base / "one";
    const fs::path other = base / "two";
    writeText(root / "a.txt", "alpha");
    writeText(root / "b.txt", "beta");
    writeText(root / "c.txt", "gamma");
    writeText(root / "busy.txt", "busy");
    fs::create_directories(other);
    std::unique_ptr<Subtree> subtree;
    std::unique_ptr<Subtree> destination;
    ASSERT_TRUE(Subtree::create(root, subtree));
    ASSERT_TRUE(Subtree::create(other, destination));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("a.txt"), internal("b.txt"), internal("c.txt"), internal("busy.txt")},
        {{"k", "v"}}, uuids));

    printf("[files] move: into a new directory; onto an existing file refused\n");
    ASSERT_TRUE(subtree->moveFile(uuids[0], "dir/a.txt"));
    ASSERT_TRUE(fs::exists(root / "dir/a.txt"));
    ASSERT_FALSE(fs::exists(root / "a.txt"));
    std::optional<Record> record;
    ASSERT_TRUE(subtree->get(uuids[0], record));
    ASSERT_EQ(record->location.path, "dir/a.txt");
    ASSERT_FALSE(subtree->moveFile(uuids[1], "c.txt"));
    ASSERT_TRUE(fs::exists(root / "b.txt"));

    printf("[files] a modified file is not moved\n");
    writeText(root / "busy.txt", "busy 2");
    ASSERT_FALSE(subtree->moveFile(uuids[3], "busy2.txt"));

    printf("[files] file actions are refused inside a batch\n");
    {
        Batch batch(*subtree);
        ASSERT_TRUE(batch.begin("batch", ""));
        ASSERT_FALSE(subtree->moveFile(uuids[1], "b2.txt"));
    }
    ASSERT_TRUE(fs::exists(root / "b.txt"));

    printf("[files] remove\n");
    ASSERT_TRUE(subtree->removeFile(uuids[1]));
    ASSERT_FALSE(fs::exists(root / "b.txt"));
    ASSERT_TRUE(subtree->get(uuids[1], record));
    ASSERT_EQ(record->removed, Removed::deleted);

    printf("[files] transfer to another subtree: uuid and tags go along\n");
    ASSERT_TRUE(subtree->transferFile(uuids[2], *destination, "in/c.txt"));
    ASSERT_TRUE(fs::exists(other / "in/c.txt"));
    ASSERT_FALSE(fs::exists(root / "c.txt"));
    ASSERT_TRUE(subtree->get(uuids[2], record));
    ASSERT_EQ(record->removed, Removed::moved);
    ASSERT_TRUE(destination->get(uuids[2], record));
    ASSERT_TRUE(record.has_value());
    ASSERT_EQ(record->location.path, "in/c.txt");
    ASSERT_FALSE(record->removed.has_value());
    std::vector<Tag> tags;
    ASSERT_TRUE(destination->tagList(uuids[2], tags));
    ASSERT_EQ(tags.size(), 1u);
    ASSERT_FALSE(subtree->transferFile(uuids[0], *subtree, "x.txt"));

    std::vector<annex::Operation> operations;
    ASSERT_TRUE(subtree->pendingOperations(operations));
    ASSERT_TRUE(operations.empty());
}

TEST(DataAnnexTest, Recover) {
    const fs::path base = testDirectory("recover");
    const fs::path root = base / "one";
    const fs::path other = base / "two";
    for (const char* name : {"m.txt", "r.txt", "k.txt", "t.txt", "u.txt"}) {
        writeText(root / name, std::string("content of ") + name);
    }
    fs::create_directories(other);
    std::unique_ptr<Subtree> subtree;
    std::unique_ptr<Subtree> destination;
    ASSERT_TRUE(Subtree::create(root, subtree));
    ASSERT_TRUE(Subtree::create(other, destination));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("m.txt"), internal("r.txt"), internal("k.txt"), internal("t.txt"),
        internal("u.txt")}, {}, uuids));

    printf("[recover] failures after the file action: a move, a remove, a transfer\n");
    insertPendingOperation(root, "move", uuids[0], "m.txt", "moved/m.txt", "", "");
    fs::create_directories(root / "moved");
    fs::rename(root / "m.txt", root / "moved/m.txt");
    insertPendingOperation(root, "remove", uuids[1], "r.txt", "", "", "");
    fs::remove(root / "r.txt");
    insertPendingOperation(root, "transfer", uuids[3], "t.txt", "t.txt", destination->subtreeUuid(), other.string());
    fs::rename(root / "t.txt", other / "t.txt");
    printf("[recover] failures before the file action: a remove, a transfer\n");
    insertPendingOperation(root, "remove", uuids[2], "k.txt", "", "", "");
    insertPendingOperation(root, "transfer", uuids[4], "u.txt", "u.txt", destination->subtreeUuid(), other.string());

    subtree.reset();
    ASSERT_TRUE(Subtree::open(root, subtree));
    std::vector<annex::Operation> operations;
    ASSERT_TRUE(subtree->pendingOperations(operations));
    ASSERT_EQ(operations.size(), 5u);
    ASSERT_TRUE(subtree->recover(operations));
    ASSERT_EQ(operations.size(), 5u);
    ASSERT_EQ(operations[0].state, annex::OpState::done);
    ASSERT_EQ(operations[1].state, annex::OpState::done);
    ASSERT_EQ(operations[2].state, annex::OpState::done);
    ASSERT_EQ(operations[3].state, annex::OpState::aborted);
    ASSERT_EQ(operations[4].state, annex::OpState::aborted);

    std::optional<Record> record;
    ASSERT_TRUE(subtree->get(uuids[0], record));
    ASSERT_EQ(record->location.path, "moved/m.txt");
    ASSERT_TRUE(subtree->get(uuids[1], record));
    ASSERT_EQ(record->removed, Removed::deleted);
    ASSERT_TRUE(subtree->get(uuids[3], record));
    ASSERT_EQ(record->removed, Removed::moved);
    ASSERT_TRUE(destination->get(uuids[3], record));
    ASSERT_TRUE(record.has_value());
    ASSERT_TRUE(subtree->get(uuids[2], record));
    ASSERT_FALSE(record->removed.has_value());
    ASSERT_TRUE(fs::exists(root / "u.txt"));
    ASSERT_TRUE(subtree->pendingOperations(operations));
    ASSERT_TRUE(operations.empty());
}

static const annex::ListEntry* entryOf(const annex::Listing& listing, const std::string& path) {
    for (const annex::ListEntry& entry : listing.entries) {
        if (entry.path == path) { return &entry; }
    }
    return nullptr;
}

TEST(DataAnnexTest, ListRemainsDiscard) {
    using annex::FileState;
    using annex::Likeness;
    using annex::Listing;
    using annex::PathClass;
    using annex::RuleKind;
    using annex::RuleScope;
    const fs::path base = testDirectory("list");
    const fs::path root = base / "one";
    const fs::path other = base / "two";
    writeText(root / "a.txt", "alpha");
    writeText(root / "old.txt", "moving");
    writeText(root / "gone.txt", "gone");
    writeText(root / "d" / "b.txt", "beta");
    writeText(root / "d" / "e" / "c.FCBack", "backup");
    writeText(root / "d" / "junk.bin", "junk");
    writeText(root / "repo" / ".git" / "HEAD", "ref");
    writeText(root / "repo" / "src.cpp", "code");
    writeText(other / "x.txt", "from other");
    std::unique_ptr<Subtree> subtree;
    std::unique_ptr<Subtree> reference;
    ASSERT_TRUE(Subtree::create(root, subtree));
    ASSERT_TRUE(Subtree::create(other, reference));
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->add({internal("a.txt"), internal("old.txt"), internal("gone.txt"), internal("d/b.txt")}, {},
        uuids));
    std::vector<UuidBytes> otherUuids;
    ASSERT_TRUE(reference->add({internal("x.txt")}, {}, otherUuids));

    printf("[list] remains rule *.FCBack, .git container\n");
    std::int64_t id = 0;
    ASSERT_TRUE(subtree->ruleAdd({0, "*.FCBack", RuleScope::match, RuleKind::remains, 0}, id));
    ASSERT_TRUE(subtree->ruleAdd({0, ".git", RuleScope::container, RuleKind::foreign, 0}, id));
    annex::Classification classification;
    ASSERT_TRUE(subtree->classify("d/e/c.FCBack", classification));
    ASSERT_EQ(classification.pathClass, PathClass::remains);

    printf("[list] discard an unknown file: removed, remembered as deleted\n");
    UuidBytes junkUuid{};
    ASSERT_TRUE(subtree->discardFile("d/junk.bin", junkUuid));
    ASSERT_FALSE(fs::exists(root / "d/junk.bin"));
    std::optional<Record> record;
    ASSERT_TRUE(subtree->get(junkUuid, record));
    ASSERT_TRUE(record.has_value());
    ASSERT_EQ(record->removed, Removed::deleted);
    UuidBytes refused{};
    ASSERT_FALSE(subtree->discardFile("a.txt", refused)) << "registered: removeFile()";
    ASSERT_FALSE(subtree->discardFile("none.txt", refused));

    printf("[list] changes: a move, a vanishing, a modification, copies\n");
    fs::rename(root / "old.txt", root / "d" / "new.txt");
    fs::remove(root / "gone.txt");
    writeText(root / "d" / "b.txt", "beta!");
    writeText(root / "d" / "junk2.bin", "junk");
    writeText(root / "d" / "a_copy.txt", "alpha");
    writeText(root / "d" / "x_copy.txt", "from other");
    writeText(root / "d" / "new_unknown.txt", "brand new");

    printf("[list] the root, not recursive\n");
    Listing listing;
    ASSERT_TRUE(subtree->list("", false, annex::Depth::quick, {}, {}, listing));
    for (const annex::ListEntry& entry : listing.entries) { printf("[list]   %s\n", entry.path.c_str()); }
    ASSERT_TRUE(listing.complete);
    ASSERT_EQ(entryOf(listing, "a.txt")->pathClass, PathClass::registered);
    ASSERT_EQ(*entryOf(listing, "a.txt")->state, FileState::ok);
    ASSERT_TRUE(entryOf(listing, "d")->directory);
    ASSERT_EQ(entryOf(listing, "d")->pathClass, PathClass::unknown);
    ASSERT_EQ(entryOf(listing, "repo")->pathClass, PathClass::foreign);
    ASSERT_EQ(entryOf(listing, "d/b.txt"), nullptr) << "not recursive";
    ASSERT_EQ(listing.missing.size(), 2u);
    ASSERT_TRUE(listing.moves.empty()) << "the move candidate of old.txt (d/new.txt) is not in this listing";

    printf("[list] the root, recursive: old.txt has a move candidate\n");
    ASSERT_TRUE(subtree->list("", true, annex::Depth::quick, {}, {}, listing));
    ASSERT_EQ(listing.missing.size(), 2u) << "old.txt with its candidate stays missing";
    ASSERT_EQ(listing.moves.size(), 1u);
    ASSERT_EQ(listing.moves[0].uuid, uuids[1]);
    ASSERT_EQ(listing.moves[0].paths, std::vector<std::string>{"d/new.txt"});
    ASSERT_EQ(entryOf(listing, "repo")->pathClass, PathClass::foreign);
    ASSERT_EQ(entryOf(listing, "repo/src.cpp"), nullptr) << "a covered directory is one entry";

    printf("[list] d, recursive, with the reference subtree\n");
    ASSERT_TRUE(subtree->list("d", true, annex::Depth::quick, {reference.get()}, {}, listing));
    for (const annex::ListEntry& entry : listing.entries) {
        printf("[list]   %s %s %s\n", entry.path.c_str(), annex::pathClassText(entry.pathClass),
            annex::likenessText(entry.likeness));
    }
    ASSERT_EQ(*entryOf(listing, "d/b.txt")->state, FileState::modified);
    ASSERT_EQ(entryOf(listing, "d/e/c.FCBack")->pathClass, PathClass::remains);
    ASSERT_EQ(entryOf(listing, "d/new.txt")->likeness, Likeness::moveCandidate);
    ASSERT_EQ(*entryOf(listing, "d/new.txt")->uuid, uuids[1]);
    ASSERT_EQ(entryOf(listing, "d/junk2.bin")->likeness, Likeness::deletedCopy);
    ASSERT_EQ(*entryOf(listing, "d/junk2.bin")->uuid, junkUuid);
    ASSERT_EQ(entryOf(listing, "d/a_copy.txt")->likeness, Likeness::copy);
    ASSERT_EQ(*entryOf(listing, "d/a_copy.txt")->likePath, "a.txt");
    ASSERT_EQ(entryOf(listing, "d/x_copy.txt")->likeness, Likeness::copy);
    ASSERT_EQ(entryOf(listing, "d/x_copy.txt")->likeRoot, other);
    ASSERT_EQ(entryOf(listing, "d/new_unknown.txt")->likeness, Likeness::none);
    ASSERT_EQ(entryOf(listing, "d/e"), nullptr) << "plain directories are not entries in a recursive listing";
    ASSERT_TRUE(listing.missing.empty()) << "gone.txt is outside d";
    ASSERT_EQ(listing.moves.size(), 1u) << "old.txt is outside d, its candidate d/new.txt is inside";
    ASSERT_FALSE(subtree->list("a.txt", false, annex::Depth::quick, {}, {}, listing));

    printf("[list] rm of a deleted copy: no new record\n");
    std::vector<Record> records;
    Filter all;
    all.includeRemoved = true;
    ASSERT_TRUE(subtree->find(all, records));
    const std::size_t recordCount = records.size();
    UuidBytes copyUuid{};
    ASSERT_TRUE(subtree->discardFile("d/junk2.bin", copyUuid));
    ASSERT_EQ(copyUuid, junkUuid);
    ASSERT_FALSE(fs::exists(root / "d/junk2.bin"));
    ASSERT_TRUE(subtree->find(all, records));
    ASSERT_EQ(records.size(), recordCount);
    std::vector<annex::Operation> operations;
    ASSERT_TRUE(subtree->pendingOperations(operations));
    ASSERT_TRUE(operations.empty());
}

TEST(DataAnnexTest, AddMatching) {
    using annex::Likeness;
    const fs::path root = testDirectory("add_matching");
    writeText(root / "a.mp4", "video a");
    writeText(root / "v" / "b.mp4", "video b");
    writeText(root / "v" / "w" / "c.mp4", "video c");
    writeText(root / "v" / "w" / "c.txt", "text");
    writeText(root / "v" / "bad.mp4", "discarded");
    writeText(root / "v" / "x.FCBack.mp4", "backup");
    std::unique_ptr<Subtree> subtree;
    ASSERT_TRUE(Subtree::create(root, subtree));
    std::int64_t id = 0;
    ASSERT_TRUE(subtree->ruleAdd({0, "*.FCBack.mp4", annex::RuleScope::match, annex::RuleKind::remains, 0}, id));
    UuidBytes discarded{};
    ASSERT_TRUE(subtree->discardFile("v/bad.mp4", discarded));
    writeText(root / "v" / "bad.mp4", "discarded");

    printf("[pattern] a dry run of *.mp4 in v: remains and the deleted copy are skipped\n");
    std::vector<std::string> paths;
    std::vector<UuidBytes> uuids;
    ASSERT_TRUE(subtree->addMatching("v", "*.mp4", {}, true, paths, uuids));
    ASSERT_EQ(paths, (std::vector<std::string>{"v/b.mp4", "v/w/c.mp4"}));
    ASSERT_TRUE(uuids.empty());

    printf("[pattern] anchored w/*.mp4 from v\n");
    ASSERT_TRUE(subtree->addMatching("v", "w/*.mp4", {}, true, paths, uuids));
    ASSERT_EQ(paths, (std::vector<std::string>{"v/w/c.mp4"}));

    printf("[pattern] register *.mp4 from the root with a tag\n");
    ASSERT_TRUE(subtree->addMatching("", "*.mp4", {{"source", "cam"}}, false, paths, uuids));
    ASSERT_EQ(paths, (std::vector<std::string>{"a.mp4", "v/b.mp4", "v/w/c.mp4"}));
    ASSERT_EQ(uuids.size(), 3u);
    std::vector<Tag> tags;
    ASSERT_TRUE(subtree->tagList(uuids[2], tags));
    ASSERT_EQ(tags.size(), 1u);

    printf("[pattern] a repeated run: nothing new\n");
    ASSERT_TRUE(subtree->addMatching("", "*.mp4", {}, false, paths, uuids));
    ASSERT_TRUE(paths.empty());
    ASSERT_FALSE(subtree->addMatching("", "a/../b", {}, true, paths, uuids));
}
