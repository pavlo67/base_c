#include <cstdio>
#include <ctime>

#include "data-annex/subtree_internal.h"
#include "defines_base.h"

namespace annex {

const char* removedText(Removed removed) {
    switch (removed) {
        case Removed::deleted:  return "deleted";
        case Removed::missing:  return "missing";
        case Removed::moved:    return "moved";
        case Removed::replaced: return "replaced";
    }
    return "?";
}

bool parseRemoved(const std::string& text, Removed& removed) {
    for (const Removed value : {Removed::deleted, Removed::missing, Removed::moved, Removed::replaced}) {
        if (text == removedText(value)) {
            removed = value;
            return true;
        }
    }
    printf("[parseRemoved()] ERROR: unknown removed kind '%s'\n", text.c_str());
    return false;
}

const char* ruleKindText(RuleKind kind) {
    switch (kind) {
        case RuleKind::description: return "description";
        case RuleKind::derived:     return "derived";
        case RuleKind::foreign:     return "foreign";
        case RuleKind::remains:     return "remains";
    }
    return "?";
}

bool parseRuleKind(const std::string& text, RuleKind& kind) {
    for (const RuleKind value : {RuleKind::description, RuleKind::derived, RuleKind::foreign, RuleKind::remains}) {
        if (text == ruleKindText(value)) {
            kind = value;
            return true;
        }
    }
    printf("[parseRuleKind()] ERROR: unknown rule kind '%s'\n", text.c_str());
    return false;
}

const char* ruleScopeText(RuleScope scope) {
    switch (scope) {
        case RuleScope::match:     return "match";
        case RuleScope::container: return "container";
    }
    return "?";
}

bool parseRuleScope(const std::string& text, RuleScope& scope) {
    for (const RuleScope value : {RuleScope::match, RuleScope::container}) {
        if (text == ruleScopeText(value)) {
            scope = value;
            return true;
        }
    }
    printf("[parseRuleScope()] ERROR: unknown rule scope '%s'\n", text.c_str());
    return false;
}

const char* opStateText(OpState state) {
    switch (state) {
        case OpState::pending: return "pending";
        case OpState::done:    return "done";
        case OpState::aborted: return "aborted";
    }
    return "?";
}

bool parseOpState(const std::string& text, OpState& state) {
    for (const OpState value : {OpState::pending, OpState::done, OpState::aborted}) {
        if (text == opStateText(value)) {
            state = value;
            return true;
        }
    }
    printf("[parseOpState()] ERROR: unknown operation state '%s'\n", text.c_str());
    return false;
}

const char* fileStateText(FileState state) {
    switch (state) {
        case FileState::ok:                return "ok";
        case FileState::touched:           return "touched";
        case FileState::modified:          return "modified";
        case FileState::suspectCorruption: return "suspect_corruption";
        case FileState::needsFull:         return "needs_full";
        case FileState::missing:           return "missing";
        case FileState::volumeUnavailable: return "volume_unavailable";
    }
    return "?";
}

const char* pathClassText(PathClass pathClass) {
    switch (pathClass) {
        case PathClass::registered:    return "registered";
        case PathClass::description:   return "description";
        case PathClass::derived:       return "derived";
        case PathClass::foreign:       return "foreign";
        case PathClass::remains:       return "remains";
        case PathClass::nestedSubtree: return "nested_subtree";
        case PathClass::symlink:       return "symlink";
        case PathClass::unknown:       return "unknown";
    }
    return "?";
}

PathClass pathClassOfRule(RuleKind kind) {
    switch (kind) {
        case RuleKind::description: return PathClass::description;
        case RuleKind::derived:     return PathClass::derived;
        case RuleKind::foreign:     return PathClass::foreign;
        case RuleKind::remains:     return PathClass::remains;
    }
    return PathClass::unknown;
}

const char* likenessText(Likeness likeness) {
    switch (likeness) {
        case Likeness::none:          return "none";
        case Likeness::moveCandidate: return "moved?";
        case Likeness::copy:          return "copy";
        case Likeness::deletedCopy:   return "deleted_copy";
    }
    return "?";
}

bool readRecord(const SqliteStatement& statement, int first, Record& record) {
    record = Record{};
    if (!statement.columnBlob(first, record.uuid.data(), record.uuid.size())) { return false; }
    if (!statement.columnIsNull(first + 1)) { record.location.volumeUuid = statement.columnText(first + 1); }
    record.location.path = statement.columnText(first + 2);
    record.size = std::uint64_t(statement.columnInt64(first + 3));
    record.mtimeNs = statement.columnInt64(first + 4);
    if (!statement.columnBlob(first + 5, record.hash.data(), record.hash.size())) { return false; }
    record.hashAt = statement.columnInt64(first + 6);
    if (!statement.columnIsNull(first + 7)) {
        Removed removed = Removed::deleted;
        if (!parseRemoved(statement.columnText(first + 7), removed)) { return false; }
        record.removed = removed;
    }
    return true;
}

bool bindLocation(SqliteStatement& statement, int volumeIndex, int pathIndex, const Location& location) {
    const bool volumeBound = location.volumeUuid ? statement.bindText(volumeIndex, *location.volumeUuid)
                                                 : statement.bindNull(volumeIndex);
    return volumeBound && statement.bindText(pathIndex, location.path);
}

std::int64_t unixNow() {
    return std::int64_t(std::time(nullptr));
}

std::string locationText(const Location& location) {
    return location.volumeUuid ? *location.volumeUuid + ":" + location.path : location.path;
}

bool isDatabaseName(const std::string& path) {
    const std::string name = DATA_ANNEX_DB_FILENAME;
    return path == name || path == name + "-journal" || path == name + NEW_FILE_EXTENSION;
}

bool hashStableFile(const std::filesystem::path& path, const hash_progress_t& progress, PathStat& stat,
        Blake3Hash& hash, bool& interrupted) {
    constexpr const char* context = "[hashStableFile()]";
    interrupted = false;
    PathStat before;
    if (!statPath(path, before)) { return false; }
    if (before.type != PathType::regular) {
        printf("%s ERROR: not a regular file: %s\n", context, path.c_str());
        return false;
    }
    if (!blake3File(path, progress, hash, interrupted)) { return false; }
    PathStat after;
    if (!statPath(path, after)) { return false; }
    if (after.type != PathType::regular || after.size != before.size || after.mtimeNs != before.mtimeNs) {
        printf("%s ERROR: the file has changed while hashed: %s\n", context, path.c_str());
        return false;
    }
    stat = after;
    return true;
}

bool selectRecords(SqliteDb& db, const std::string& sql, const std::vector<std::string>& texts,
        const Blake3Hash* hash, std::vector<Record>& records) {
    records.clear();
    SqliteStatement select;
    if (!db.prepare(sql, select)) { return false; }
    if (hash && !select.bindBlob(1, hash->data(), hash->size())) { return false; }
    for (std::size_t textI = 0; textI < texts.size(); textI++) {
        if (!select.bindText(int(textI) + 2, texts[textI])) { return false; }
    }
    bool row = false;
    while (select.step(row) && row) {
        Record record;
        if (!readRecord(select, 0, record)) { return false; }
        records.push_back(record);
    }
    return !row;
}

// ------------------------------------------------------------------ database

bool readMeta(SqliteDb& db, std::string_view type, std::string& value, bool& found) {
    found = false;
    value.clear();
    SqliteStatement select;
    if (!db.prepare("SELECT value FROM meta WHERE type = ?1", select) || !select.bindText(1, type)) { return false; }
    bool row = false;
    if (!select.step(row)) { return false; }
    if (row) {
        value = select.columnText(0);
        found = true;
    }
    return true;
}

bool writeMeta(SqliteDb& db, std::string_view type, std::string_view value) {
    SqliteStatement upsert;
    return db.prepare("INSERT INTO meta(type, value) VALUES (?1, ?2)"
        " ON CONFLICT(type) DO UPDATE SET value = excluded.value", upsert) &&
        upsert.bindText(1, type) && upsert.bindText(2, value) && upsert.run();
}

bool deleteMeta(SqliteDb& db, std::string_view type) {
    SqliteStatement remove;
    return db.prepare("DELETE FROM meta WHERE type = ?1", remove) && remove.bindText(1, type) && remove.run();
}

bool insertOperation(SqliteDb& db, std::string_view kind, OpState state, const UuidBytes* uuid,
        std::string_view pathFrom, std::string_view pathTo, std::string_view subtreeTo, std::string_view note,
        std::int64_t& id) {
    SqliteStatement insert;
    const bool ok = db.prepare("INSERT INTO operations(kind, state, finished_at, uuid, path_from, path_to,"
        " subtree_to, note) VALUES (?1, ?2, CASE WHEN ?2 = 'pending' THEN NULL ELSE unixepoch() END, ?3, ?4, ?5,"
        " ?6, ?7)", insert) &&
        insert.bindText(1, kind) && insert.bindText(2, opStateText(state)) &&
        (uuid ? insert.bindBlob(3, uuid->data(), uuid->size()) : insert.bindNull(3)) &&
        bindOptionalText(insert, 4, pathFrom) && bindOptionalText(insert, 5, pathTo) &&
        bindOptionalText(insert, 6, subtreeTo) && bindOptionalText(insert, 7, note) && insert.run();
    if (ok) { id = db.lastInsertRowid(); }
    return ok;
}

bool insertTags(SqliteDb& db, const UuidBytes& uuid, const std::vector<Tag>& tags) {
    if (tags.empty()) { return true; }
    SqliteStatement insert;
    if (!db.prepare("INSERT OR IGNORE INTO tags(uuid, type, value) VALUES (?1, ?2, ?3)", insert)) { return false; }
    for (const Tag& tag : tags) {
        if (!insert.reset() || !insert.bindBlob(1, uuid.data(), uuid.size()) || !insert.bindText(2, tag.type) ||
                !insert.bindText(3, tag.value) || !insert.run()) {
            return false;
        }
    }
    return true;
}

bool bindOptionalText(SqliteStatement& statement, int index, std::string_view text) {
    return text.empty() ? statement.bindNull(index) : statement.bindText(index, text);
}

}  // namespace annex
