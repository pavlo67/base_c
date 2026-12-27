// Subtree: lifecycle, batches, register, tags, history, adoption from the parent subtree.

#include <cstdio>
#include <utility>

#include "data_annex_schema.h"
#include "defines_base.h"
#include "lib/pathlib.h"
#include "data-annex/subtree_internal.h"
#include "data-annex/subtree_rules.h"

namespace fs = std::filesystem;

namespace annex {

std::filesystem::path Subtree::searchCeiling_;

static constexpr const char* SCHEMA_VERSION = "1";
static constexpr const char* META_SCHEMA_VERSION = "schema_version";
static constexpr const char* META_SUBTREE_UUID = "subtree_uuid";
static constexpr const char* META_VOLUME_UUID = "volume_uuid";


// ------------------------------------------------------------------ lifecycle

Subtree::Subtree(fs::path root) : root_(std::move(root)) {}

Subtree::~Subtree() = default;

bool Subtree::create(const fs::path& root, std::unique_ptr<Subtree>& subtree) {
    constexpr const char* context = "[Subtree.create()]";
    std::error_code error;
    const fs::path canonical = fs::canonical(root, error);
    if (error || !fs::is_directory(canonical, error)) {
        printf("%s ERROR: not a directory: %s\n", context, root.c_str());
        return false;
    }
    const fs::path dbPath = canonical / DATA_ANNEX_DB_FILENAME;
    if (fs::exists(dbPath, error)) {
        printf("%s ERROR: the subtree already exists: %s\n", context, dbPath.c_str());
        return false;
    }
    VolumeInfo volume;
    if (!volumeOfPath(canonical, volume)) { return false; }
    UuidBytes uuid{};
    if (!makeUuidV7(uuid)) { return false; }

    // the database appears under its name only when it is complete
    const fs::path newPath = fs::path(dbPath.string() + NEW_FILE_EXTENSION);
    fs::remove(newPath, error);
    {
        SqliteDb db;
        if (!db.open(newPath, true)) { return false; }
        const bool initialized = db.exec("PRAGMA foreign_keys = ON") && db.exec(DATA_ANNEX_SCHEMA_SQL) &&
            db.begin() && writeMeta(db, META_SUBTREE_UUID, uuidText(uuid)) &&
            writeMeta(db, META_VOLUME_UUID, volume.uuid) && db.commit();
        if (!initialized) {
            db.close();
            fs::remove(newPath, error);
            printf("%s ERROR: cannot initialize %s\n", context, newPath.c_str());
            return false;
        }
    }
    fs::rename(newPath, dbPath, error);
    if (error) {
        printf("%s ERROR: cannot rename %s: %s\n", context, newPath.c_str(), error.message().c_str());
        return false;
    }
    if (!open(canonical, subtree)) { return false; }
    std::size_t adopted = 0;
    return subtree->adoptFromParent(adopted);
}

bool Subtree::open(const fs::path& root, std::unique_ptr<Subtree>& subtree) {
    constexpr const char* context = "[Subtree.open()]";
    std::error_code error;
    const fs::path canonical = fs::canonical(root, error);
    if (error) {
        printf("%s ERROR: %s: %s\n", context, root.c_str(), error.message().c_str());
        return false;
    }
    const fs::path dbPath = canonical / DATA_ANNEX_DB_FILENAME;
    if (!fs::is_regular_file(dbPath, error)) {
        printf("%s ERROR: no subtree at %s\n", context, canonical.c_str());
        return false;
    }
    std::unique_ptr<Subtree> opened(new Subtree(canonical));
    SqliteDb& db = opened->db_;
    if (!db.open(dbPath, false) || !db.exec("PRAGMA foreign_keys = ON")) { return false; }

    std::string version;
    bool found = false;
    if (!readMeta(db, META_SCHEMA_VERSION, version, found)) { return false; }
    if (!found || version != SCHEMA_VERSION) {
        printf("%s ERROR: %s: schema version '%s' instead of '%s'\n", context, dbPath.c_str(), version.c_str(),
            SCHEMA_VERSION);
        return false;
    }
    if (!readMeta(db, META_SUBTREE_UUID, opened->subtreeUuid_, found)) { return false; }
    if (!found || opened->subtreeUuid_.empty()) {
        printf("%s ERROR: %s has no %s\n", context, dbPath.c_str(), META_SUBTREE_UUID);
        return false;
    }

    // the volume where the subtree is seen now
    VolumeInfo volume;
    if (!volumeOfPath(canonical, volume)) { return false; }
    std::string lastVolume;
    if (!readMeta(db, META_VOLUME_UUID, lastVolume, found)) { return false; }
    if (lastVolume != volume.uuid) {
        if (!db.begin() || !writeMeta(db, META_VOLUME_UUID, volume.uuid) || !db.commit()) {
            db.rollback();
            return false;
        }
        printf("%s the subtree %s moved from the volume '%s' to %s\n", context, canonical.c_str(),
            lastVolume.c_str(), volume.uuid.c_str());
    }

    std::vector<Operation> pending;
    if (!opened->pendingOperations(pending)) { return false; }
    if (!pending.empty()) {
        printf("%s %zu unfinished operation(s) in %s, see recover()\n", context, pending.size(), canonical.c_str());
    }
    subtree = std::move(opened);
    return true;
}

bool Subtree::locate(const fs::path& path, std::optional<fs::path>& root) {
    root.reset();
    std::error_code error;
    const fs::path start = fs::weakly_canonical(path, error);
    if (error) {
        printf("[Subtree.locate()] ERROR: %s: %s\n", path.c_str(), error.message().c_str());
        return false;
    }
    fs::path ceiling;
    if (!searchCeiling_.empty()) {
        ceiling = fs::weakly_canonical(searchCeiling_, error);
        if (error) {
            printf("[Subtree.locate()] ERROR: the search ceiling %s: %s\n", searchCeiling_.c_str(), error.message().c_str());
            return false;
        }
    }
    fs::path directory;
    if (findAncestorDirectoryWithFile(start, DATA_ANNEX_DB_FILENAME, ceiling, directory)) { root = directory; }
    return true;
}

bool Subtree::locateParent(const fs::path& directory, std::optional<fs::path>& root) {
    root.reset();
    std::error_code error;
    const fs::path start = fs::weakly_canonical(directory, error);
    if (error) {
        printf("[Subtree.locateParent()] ERROR: %s: %s\n", directory.c_str(), error.message().c_str());
        return false;
    }
    if (!start.has_relative_path()) { return true; }
    if (!searchCeiling_.empty()) {
        const fs::path ceiling = fs::weakly_canonical(searchCeiling_, error);
        if (error) {
            printf("[Subtree.locateParent()] ERROR: the search ceiling %s: %s\n", searchCeiling_.c_str(),
                error.message().c_str());
            return false;
        }
        if (start == ceiling) { return true; }
    }
    return locate(start.parent_path(), root);
}

void Subtree::setSearchCeiling(const fs::path& directory) {
    searchCeiling_ = directory;
}

const fs::path& Subtree::searchCeiling() {
    return searchCeiling_;
}

bool Subtree::adoptFromParent(std::size_t& adopted) {
    constexpr const char* context = "[Subtree.adoptFromParent()]";
    adopted = 0;
    std::optional<fs::path> parentRoot;
    if (!locateParent(root_, parentRoot)) { return false; }
    if (!parentRoot) { return true; }
    std::unique_ptr<Subtree> parent;
    if (!open(*parentRoot, parent)) { return false; }

    const std::string prefix = root_.lexically_relative(*parentRoot).string() + "/";
    const std::string sql = std::string("SELECT ") + REGISTER_COLUMNS + " FROM register WHERE volume_uuid IS NULL"
        " AND removed IS NULL AND substr(CAST(path AS BLOB), 1, " + std::to_string(prefix.size()) +
        ") = CAST(?2 AS BLOB) ORDER BY path";
    std::vector<Record> records;
    if (!selectRecords(parent->db_, sql, {prefix}, nullptr, records)) { return false; }
    if (records.empty()) { return true; }

    // here first: a repeated adoption after a failure skips the uuids already adopted
    if (!beginEdit("adopt", nullptr, parent->subtreeUuid())) { return false; }
    bool ok = true;
    for (std::size_t recordI = 0; recordI < records.size() && ok; recordI++) {
        Record record = records[recordI];
        std::optional<Record> existing;
        std::vector<Tag> tags;
        ok = get(record.uuid, existing) && parent->tagList(record.uuid, tags);
        if (ok && !existing) {
            record.location.path = record.location.path.substr(prefix.size());
            ok = insertRecord(record) && insertTags(db_, record.uuid, tags);
        }
        if (!ok) {
            printf("%s ERROR: record %zu: cannot adopt %s\n", context, recordI, records[recordI].location.path.c_str());
        }
    }
    if (!endEdit(ok)) { return false; }

    if (!parent->beginEdit("adopted_by", nullptr, subtreeUuid_)) { return false; }
    SqliteStatement update;
    ok = parent->db_.prepare("UPDATE register SET removed = 'moved' WHERE uuid = ?1", update);
    for (std::size_t recordI = 0; recordI < records.size() && ok; recordI++) {
        ok = update.reset() && update.bindBlob(1, records[recordI].uuid.data(), records[recordI].uuid.size()) &&
            update.run();
    }
    update.finalize();
    if (!parent->endEdit(ok)) {
        printf("%s ERROR: the records are adopted, but not marked moved in %s\n", context, parentRoot->c_str());
        return false;
    }
    adopted = records.size();
    printf("%s %zu record(s) adopted from %s\n", context, adopted, parentRoot->c_str());
    return true;
}

bool Subtree::pendingOperations(std::vector<Operation>& operations) const {
    return readOperations("state = 'pending'", operations);
}

// ------------------------------------------------------------------ register

bool Subtree::add(const std::vector<Location>& files, const std::vector<Tag>& tags, std::vector<UuidBytes>& uuids) {
    constexpr const char* context = "[Subtree.add()]";
    uuids.clear();
    std::vector<Record> records;
    for (std::size_t fileI = 0; fileI < files.size(); fileI++) {
        const Location& location = files[fileI];
        if (!location.volumeUuid && !checkInternalPath(location.path, context)) { return false; }
        if (location.volumeUuid && !isCleanRelativePath(location.path)) {
            printf("%s ERROR: file %zu: not a clean relative path: '%s'\n", context, fileI, location.path.c_str());
            return false;
        }
        std::optional<fs::path> path;
        if (!absolutePath(location, path)) { return false; }
        if (!path) {
            printf("%s ERROR: file %zu: the volume %s is not attached\n", context, fileI, location.volumeUuid->c_str());
            return false;
        }
        Record record;
        PathStat stat;
        bool interrupted = false;
        if (!makeUuidV7(record.uuid) || !hashStableFile(*path, {}, stat, record.hash, interrupted)) {
            printf("%s ERROR: file %zu: cannot register %s\n", context, fileI, path->c_str());
            return false;
        }
        record.location = location;
        record.size = stat.size;
        record.mtimeNs = stat.mtimeNs;
        record.hashAt = unixNow();
        records.push_back(record);
    }
    if (records.empty()) { return true; }

    if (!beginEdit("add", records.size() == 1 ? &records[0].uuid : nullptr, {})) { return false; }
    bool ok = true;
    for (std::size_t recordI = 0; recordI < records.size() && ok; recordI++) {
        ok = insertRecord(records[recordI]) && insertTags(db_, records[recordI].uuid, tags);
        if (!ok) {
            printf("%s ERROR: file %zu: cannot insert %s\n", context, recordI,
                locationText(records[recordI].location).c_str());
        }
    }
    if (!endEdit(ok)) { return false; }
    for (const Record& record : records) { uuids.push_back(record.uuid); }
    return true;
}

bool Subtree::addMatching(std::string_view directory, std::string_view pattern, const std::vector<Tag>& tags,
        bool dryRun, std::vector<std::string>& paths, std::vector<UuidBytes>& uuids) {
    constexpr const char* context = "[Subtree.addMatching()]";
    paths.clear();
    uuids.clear();
    std::vector<std::string> components;
    bool anchored = false;
    if (!compileTemplate(pattern, components, anchored)) {
        printf("%s ERROR: invalid template '%.*s'\n", context, int(pattern.size()), pattern.data());
        return false;
    }
    Listing listing;
    if (!list(directory, true, Depth::quick, {}, {}, listing)) { return false; }
    std::string prefix(directory);
    while (!prefix.empty() && prefix.back() == '/') { prefix.pop_back(); }
    if (!prefix.empty()) { prefix += "/"; }
    for (const ListEntry& entry : listing.entries) {
        if (entry.directory || entry.pathClass != PathClass::unknown) { continue; }
        const std::vector<std::string> relative = splitPath(entry.path.substr(prefix.size()));
        const bool matched = anchored ? matchTemplateFull(components, relative) :
            matchTemplateComponent(components[0], relative.back());
        if (!matched) { continue; }
        if (entry.likeness == Likeness::moveCandidate || entry.likeness == Likeness::deletedCopy) {
            printf("%s %s is skipped: %s %s\n", context, entry.path.c_str(), likenessText(entry.likeness),
                entry.likePath ? entry.likePath->c_str() : "");
            continue;
        }
        paths.push_back(entry.path);
    }
    if (dryRun || paths.empty()) { return true; }
    std::vector<Location> files;
    for (const std::string& path : paths) { files.push_back({std::nullopt, path}); }
    return add(files, tags, uuids);
}

bool Subtree::get(const UuidBytes& uuid, std::optional<Record>& record) const {
    record.reset();
    SqliteStatement select;
    if (!db_.prepare(std::string("SELECT ") + REGISTER_COLUMNS +
            " FROM register WHERE uuid = ?1", select) || !select.bindBlob(1, uuid.data(), uuid.size())) {
        return false;
    }
    bool row = false;
    if (!select.step(row)) { return false; }
    if (!row) { return true; }
    Record found;
    if (!readRecord(select, 0, found)) { return false; }
    record = found;
    return true;
}

bool Subtree::find(const Filter& filter, std::vector<Record>& records) const {
    records.clear();
    std::string sql = std::string("SELECT ") + REGISTER_COLUMNS + " FROM register WHERE 1";
    std::vector<std::string> texts;
    if (!filter.includeRemoved) { sql += " AND removed IS NULL"; }
    if (filter.hash) { sql += " AND hash = ?1"; }
    if (filter.pathPrefix) {
        std::string prefix = *filter.pathPrefix;
        while (!prefix.empty() && prefix.back() == '/') { prefix.pop_back(); }
        sql += " AND volume_uuid IS NULL";
        if (!prefix.empty()) {
            prefix += "/";
            texts.push_back(prefix);
            sql += " AND substr(CAST(path AS BLOB), 1, " + std::to_string(prefix.size()) + ") = CAST(?" +
                std::to_string(texts.size() + 1) + " AS BLOB)";
        }
    }
    for (const Tag& tag : filter.tags) {
        texts.push_back(tag.type);
        sql += " AND EXISTS (SELECT 1 FROM tags t WHERE t.uuid = register.uuid AND t.type = ?" +
            std::to_string(texts.size() + 1);
        if (!tag.value.empty()) {
            texts.push_back(tag.value);
            sql += " AND t.value = ?" + std::to_string(texts.size() + 1);
        }
        sql += ")";
    }
    sql += " ORDER BY coalesce(volume_uuid, ''), path";
    return selectRecords(db_, sql, texts, filter.hash ? &*filter.hash : nullptr, records);
}

bool Subtree::resolve(const UuidBytes& uuid, std::optional<fs::path>& path) const {
    path.reset();
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record) {
        printf("[Subtree.resolve()] ERROR: unknown uuid %s\n", uuidText(uuid).c_str());
        return false;
    }
    if (record->removed) { return true; }
    return absolutePath(record->location, path);
}

bool Subtree::relocate(const UuidBytes& uuid, const Location& to) {
    constexpr const char* context = "[Subtree.relocate()]";
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record) {
        printf("%s ERROR: unknown uuid %s\n", context, uuidText(uuid).c_str());
        return false;
    }
    if (record->removed && *record->removed != Removed::missing) {
        printf("%s ERROR: %s is %s; only active and missing records are relocated\n", context,
            uuidText(uuid).c_str(), removedText(*record->removed));
        return false;
    }
    if (!to.volumeUuid && !checkInternalPath(to.path, context)) { return false; }
    if (to.volumeUuid && !isCleanRelativePath(to.path)) {
        printf("%s ERROR: not a clean relative path: '%s'\n", context, to.path.c_str());
        return false;
    }
    std::optional<fs::path> path;
    if (!absolutePath(to, path)) { return false; }
    if (!path) {
        printf("%s ERROR: the volume %s is not attached\n", context, to.volumeUuid->c_str());
        return false;
    }
    PathStat stat;
    Blake3Hash hash{};
    bool interrupted = false;
    if (!hashStableFile(*path, {}, stat, hash, interrupted)) { return false; }
    if (stat.size != record->size || hash != record->hash) {
        printf("%s ERROR: %s has another content than %s\n", context, path->c_str(), uuidText(uuid).c_str());
        return false;
    }
    if (!beginEdit("relocate", &uuid, locationText(to))) { return false; }
    SqliteStatement update;
    const bool ok = db_.prepare("UPDATE register SET volume_uuid = ?1, path = ?2, mtime = ?3, hash_at = ?4,"
        " removed = NULL WHERE uuid = ?5", update) && bindLocation(update, 1, 2, to) &&
        update.bindInt64(3, stat.mtimeNs) && update.bindInt64(4, unixNow()) &&
        update.bindBlob(5, uuid.data(), uuid.size()) && update.run();
    update.finalize();
    return endEdit(ok);
}

bool Subtree::touch(const UuidBytes& uuid) {
    constexpr const char* context = "[Subtree.touch()]";
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record || record->removed) {
        printf("%s ERROR: %s is not an active record\n", context, uuidText(uuid).c_str());
        return false;
    }
    std::optional<fs::path> path;
    if (!absolutePath(record->location, path)) { return false; }
    if (!path) {
        printf("%s ERROR: the volume %s is not attached\n", context, record->location.volumeUuid->c_str());
        return false;
    }
    PathStat stat;
    Blake3Hash hash{};
    bool interrupted = false;
    if (!hashStableFile(*path, {}, stat, hash, interrupted)) { return false; }
    if (stat.size != record->size || hash != record->hash) {
        printf("%s ERROR: the content of %s has changed; use replace()\n", context, path->c_str());
        return false;
    }
    if (!beginEdit("touch", &uuid, {})) { return false; }
    SqliteStatement update;
    const bool ok = db_.prepare("UPDATE register SET mtime = ?1, hash_at = ?2 WHERE uuid = ?3", update) &&
        update.bindInt64(1, stat.mtimeNs) && update.bindInt64(2, unixNow()) &&
        update.bindBlob(3, uuid.data(), uuid.size()) && update.run();
    update.finalize();
    return endEdit(ok);
}

bool Subtree::replace(const UuidBytes& uuid, UuidBytes& newUuid) {
    constexpr const char* context = "[Subtree.replace()]";
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record || record->removed) {
        printf("%s ERROR: %s is not an active record\n", context, uuidText(uuid).c_str());
        return false;
    }
    std::optional<fs::path> path;
    if (!absolutePath(record->location, path)) { return false; }
    if (!path) {
        printf("%s ERROR: the volume %s is not attached\n", context, record->location.volumeUuid->c_str());
        return false;
    }
    Record replacement;
    PathStat stat;
    bool interrupted = false;
    if (!makeUuidV7(replacement.uuid) || !hashStableFile(*path, {}, stat, replacement.hash, interrupted)) {
        return false;
    }
    if (replacement.hash == record->hash) {
        printf("%s ERROR: the content of %s is unchanged; use touch()\n", context, path->c_str());
        return false;
    }
    replacement.location = record->location;
    replacement.size = stat.size;
    replacement.mtimeNs = stat.mtimeNs;
    replacement.hashAt = unixNow();

    if (!beginEdit("replace", &uuid, uuidText(replacement.uuid))) { return false; }
    SqliteStatement update;
    SqliteStatement copyTags;
    const bool ok = db_.prepare("UPDATE register SET removed = 'replaced' WHERE uuid = ?1", update) &&
        update.bindBlob(1, uuid.data(), uuid.size()) && update.run() && insertRecord(replacement) &&
        db_.prepare("INSERT INTO tags(uuid, type, value) SELECT ?1, type, value FROM tags WHERE uuid = ?2",
            copyTags) && copyTags.bindBlob(1, replacement.uuid.data(), replacement.uuid.size()) &&
        copyTags.bindBlob(2, uuid.data(), uuid.size()) && copyTags.run();
    update.finalize();
    copyTags.finalize();
    if (!endEdit(ok)) { return false; }
    newUuid = replacement.uuid;
    return true;
}

bool Subtree::markRemoved(const UuidBytes& uuid, Removed removed) {
    constexpr const char* context = "[Subtree.markRemoved()]";
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record) {
        printf("%s ERROR: unknown uuid %s\n", context, uuidText(uuid).c_str());
        return false;
    }
    if (!beginEdit("mark_removed", &uuid, removedText(removed))) { return false; }
    SqliteStatement update;
    const bool ok = db_.prepare("UPDATE register SET removed = ?1 WHERE uuid = ?2", update) &&
        update.bindText(1, removedText(removed)) && update.bindBlob(2, uuid.data(), uuid.size()) && update.run();
    update.finalize();
    return endEdit(ok);
}

// ------------------------------------------------------------------ tags

bool Subtree::tagAdd(const UuidBytes& uuid, const Tag& tag) {
    constexpr const char* context = "[Subtree.tagAdd()]";
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record || tag.type.empty()) {
        printf("%s ERROR: unknown uuid %s or an empty tag type\n", context, uuidText(uuid).c_str());
        return false;
    }
    if (!beginEdit("tag", &uuid, {})) { return false; }
    return endEdit(insertTags(db_, uuid, {tag}));
}

bool Subtree::tagRemove(const UuidBytes& uuid, const Tag& tag) {
    if (!beginEdit("untag", &uuid, {})) { return false; }
    SqliteStatement remove;
    const bool ok = db_.prepare("DELETE FROM tags WHERE uuid = ?1 AND type = ?2 AND value = ?3", remove) &&
        remove.bindBlob(1, uuid.data(), uuid.size()) && remove.bindText(2, tag.type) &&
        remove.bindText(3, tag.value) && remove.run();
    remove.finalize();
    return endEdit(ok);
}

bool Subtree::tagList(const UuidBytes& uuid, std::vector<Tag>& tags) const {
    tags.clear();
    SqliteStatement select;
    if (!db_.prepare("SELECT type, value FROM tags WHERE uuid = ?1 ORDER BY type, value",
            select) || !select.bindBlob(1, uuid.data(), uuid.size())) {
        return false;
    }
    bool row = false;
    while (select.step(row) && row) { tags.push_back({select.columnText(0), select.columnText(1)}); }
    return !row;
}

// ------------------------------------------------------------------ history

bool Subtree::history(const UuidBytes& uuid, std::vector<HistoryEntry>& entries) const {
    entries.clear();
    SqliteStatement select;
    if (!db_.prepare(
            // an edit bypassing the library goes after the last operation started before it
            "SELECT src, id, at, op_id, action, volume_uuid, path, size, mtime, hash, removed, type, value FROM ("
            " SELECT 0 AS src, id, at, op_id, action, volume_uuid, path, size, mtime, hash, removed,"
            "  NULL AS type, NULL AS value FROM register_journal WHERE uuid = ?1"
            " UNION ALL"
            " SELECT 1, id, at, op_id, action, NULL, NULL, NULL, NULL, NULL, NULL, type, value"
            " FROM tags_journal WHERE uuid = ?1) j"
            " ORDER BY at, coalesce(op_id, (SELECT coalesce(max(o.id), 0) FROM operations o WHERE o.started_at <= j.at)),"
            " op_id IS NULL, src, id", select) || !select.bindBlob(1, uuid.data(), uuid.size())) {
        return false;
    }
    bool row = false;
    while (select.step(row) && row) {
        HistoryEntry entry;
        entry.at = select.columnInt64(2);
        if (!select.columnIsNull(3)) { entry.opId = select.columnInt64(3); }
        entry.action = select.columnText(4);
        if (select.columnInt64(0) == 0) {
            Record record;
            record.uuid = uuid;
            if (!select.columnIsNull(5)) { record.location.volumeUuid = select.columnText(5); }
            record.location.path = select.columnText(6);
            record.size = std::uint64_t(select.columnInt64(7));
            record.mtimeNs = select.columnInt64(8);
            if (!select.columnBlob(9, record.hash.data(), record.hash.size())) { return false; }
            if (!select.columnIsNull(10)) {
                Removed removed = Removed::deleted;
                if (!parseRemoved(select.columnText(10), removed)) { return false; }
                record.removed = removed;
            }
            entry.record = record;
        } else {
            entry.tag = Tag{select.columnText(11), select.columnText(12)};
        }
        entries.push_back(entry);
    }
    return !row;
}

// ------------------------------------------------------------------ Batch

Batch::~Batch() {
    if (!active_) { return; }
    subtree_.db_.rollback();
    subtree_.batchOpId_ = 0;
    subtree_.batchFailed_ = false;
}

bool Batch::begin(std::string_view kind, std::string_view note) {
    constexpr const char* context = "[Batch.begin()]";
    if (active_ || subtree_.batchOpId_ != 0) {
        printf("%s ERROR: a batch is already active in %s\n", context, subtree_.root().c_str());
        return false;
    }
    SqliteDb& db = subtree_.db_;
    std::int64_t opId = 0;
    if (!db.begin()) { return false; }
    if (!insertOperation(db, kind, OpState::done, nullptr, {}, {}, {}, note, opId) ||
            !writeMeta(db, META_CURRENT_OP, std::to_string(opId))) {
        db.rollback();
        return false;
    }
    subtree_.batchOpId_ = opId;
    subtree_.batchFailed_ = false;
    active_ = true;
    return true;
}

bool Batch::commit() {
    constexpr const char* context = "[Batch.commit()]";
    if (!active_) {
        printf("%s ERROR: no active batch\n", context);
        return false;
    }
    SqliteDb& db = subtree_.db_;
    const bool failed = subtree_.batchFailed_;
    active_ = false;
    subtree_.batchOpId_ = 0;
    subtree_.batchFailed_ = false;
    if (failed) {
        db.rollback();
        printf("%s ERROR: an edit of the batch has failed, the batch is rolled back\n", context);
        return false;
    }
    if (!deleteMeta(db, META_CURRENT_OP) || !db.commit()) {
        db.rollback();
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ private

bool Subtree::beginEdit(std::string_view kind, const UuidBytes* uuid, std::string_view note) {
    if (batchOpId_ != 0) {
        if (batchFailed_) {
            printf("[Subtree.beginEdit()] ERROR: the batch has failed already, '%.*s' is refused\n",
                int(kind.size()), kind.data());
            return false;
        }
        return true;
    }
    std::int64_t opId = 0;
    if (!db_.begin()) { return false; }
    if (!insertOperation(db_, kind, OpState::done, uuid, {}, {}, {}, note, opId) ||
            !writeMeta(db_, META_CURRENT_OP, std::to_string(opId))) {
        db_.rollback();
        return false;
    }
    return true;
}

bool Subtree::endEdit(bool ok) {
    if (batchOpId_ != 0) {
        if (!ok) { batchFailed_ = true; }
        return ok;
    }
    if (!ok) {
        db_.rollback();
        return false;
    }
    if (!deleteMeta(db_, META_CURRENT_OP) || !db_.commit()) {
        db_.rollback();
        return false;
    }
    return true;
}

bool Subtree::absolutePath(const Location& location, std::optional<fs::path>& path) const {
    path.reset();
    if (!location.volumeUuid) {
        path = root_ / location.path;
        return true;
    }
    fs::path mountRoot;
    bool found = false;
    if (!mountRootOfVolume(*location.volumeUuid, mountRoot, found)) { return false; }
    if (found) { path = mountRoot / location.path; }
    return true;
}

bool Subtree::checkInternalPath(std::string_view path, const char* context) const {
    const std::string text(path);
    if (!isCleanRelativePath(path)) {
        printf("%s ERROR: not a clean relative path: '%s'\n", context, text.c_str());
        return false;
    }
    if (isDatabaseName(text)) {
        printf("%s ERROR: '%s' is the subtree database\n", context, text.c_str());
        return false;
    }
    fs::path current = root_;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = text.find('/', start);
        if (end == std::string::npos) { return true; }
        current /= text.substr(start, end - start);
        start = end + 1;
        PathStat stat;
        if (!statPath(current, stat)) { return false; }
        if (stat.type == PathType::none) { return true; }
        if (stat.type != PathType::directory) {
            printf("%s ERROR: '%s': %s is not a directory (a symlink?)\n", context, text.c_str(), current.c_str());
            return false;
        }
        PathStat db;
        if (!statPath(current / DATA_ANNEX_DB_FILENAME, db)) { return false; }
        if (db.type != PathType::none) {
            printf("%s ERROR: '%s' is inside the nested subtree %s\n", context, text.c_str(), current.c_str());
            return false;
        }
    }
}

bool Subtree::readOperations(std::string_view where, std::vector<Operation>& operations) const {
    operations.clear();
    SqliteStatement select;
    if (!db_.prepare(std::string("SELECT ") + OPERATION_COLUMNS + " FROM operations WHERE " +
            std::string(where) + " ORDER BY id", select)) {
        return false;
    }
    bool row = false;
    while (select.step(row) && row) {
        Operation operation;
        operation.id = select.columnInt64(0);
        operation.kind = select.columnText(1);
        if (!parseOpState(select.columnText(2), operation.state)) { return false; }
        operation.startedAt = select.columnInt64(3);
        if (!select.columnIsNull(4)) { operation.finishedAt = select.columnInt64(4); }
        if (!select.columnIsNull(5)) {
            UuidBytes uuid{};
            if (!select.columnBlob(5, uuid.data(), uuid.size())) { return false; }
            operation.uuid = uuid;
        }
        if (!select.columnIsNull(6)) { operation.pathFrom = select.columnText(6); }
        if (!select.columnIsNull(7)) { operation.pathTo = select.columnText(7); }
        if (!select.columnIsNull(8)) { operation.subtreeTo = select.columnText(8); }
        if (!select.columnIsNull(9)) { operation.note = select.columnText(9); }
        operations.push_back(operation);
    }
    return !row;
}

bool Subtree::recordsOfSize(std::uint64_t size, std::vector<Record>& records) const {
    return selectRecords(db_, std::string("SELECT ") + REGISTER_COLUMNS + " FROM register WHERE size = " +
        std::to_string(size) + " ORDER BY path", {}, nullptr, records);
}

bool Subtree::insertRecord(const Record& record) {
    SqliteStatement insert;
    const bool ok = db_.prepare("INSERT INTO register(uuid, volume_uuid, path, size, mtime, hash, hash_at, removed)"
        " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)", insert) &&
        insert.bindBlob(1, record.uuid.data(), record.uuid.size()) && bindLocation(insert, 2, 3, record.location) &&
        insert.bindInt64(4, std::int64_t(record.size)) && insert.bindInt64(5, record.mtimeNs) &&
        insert.bindBlob(6, record.hash.data(), record.hash.size()) && insert.bindInt64(7, record.hashAt) &&
        (record.removed ? insert.bindText(8, removedText(*record.removed)) : insert.bindNull(8)) && insert.run();
    return ok;
}

}  // namespace annex
