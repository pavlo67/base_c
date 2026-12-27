// Shared private helpers of the Subtree implementation files.

#ifndef DATA_ANNEX_SUBTREE_INTERNAL_H
#define DATA_ANNEX_SUBTREE_INTERNAL_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "data-annex/subtree.h"
#include "lib/volumelib.h"

namespace annex {

// the column order readRecord() expects
inline constexpr const char* REGISTER_COLUMNS = "uuid, volume_uuid, path, size, mtime, hash, hash_at, removed";
inline constexpr const char* OPERATION_COLUMNS =
    "id, kind, state, started_at, finished_at, uuid, path_from, path_to, subtree_to, note";

// the hash (when given) is bound as ?1, texts — from ?2
bool         selectRecords(SqliteDb& db, const std::string& sql, const std::vector<std::string>& texts,
             const Blake3Hash* hash, std::vector<Record>& records);
bool         readRecord(const SqliteStatement& statement, int first, Record& record);
bool         bindLocation(SqliteStatement& statement, int volumeIndex, int pathIndex, const Location& location);
std::int64_t unixNow();
PathClass    pathClassOfRule(RuleKind kind);
std::string  locationText(const Location& location);
// the service files of a subtree in its root: the database, its journal, its unfinished copy
bool         isDatabaseName(const std::string& path);

inline constexpr const char* META_CURRENT_OP = "current_op";

bool readMeta(SqliteDb& db, std::string_view type, std::string& value, bool& found);
bool writeMeta(SqliteDb& db, std::string_view type, std::string_view value);
bool deleteMeta(SqliteDb& db, std::string_view type);
// empty texts are written as NULL
bool insertOperation(SqliteDb& db, std::string_view kind, OpState state, const UuidBytes* uuid,
     std::string_view pathFrom, std::string_view pathTo, std::string_view subtreeTo, std::string_view note,
     std::int64_t& id);
bool insertTags(SqliteDb& db, const UuidBytes& uuid, const std::vector<Tag>& tags);
bool bindOptionalText(SqliteStatement& statement, int index, std::string_view text);

// BLAKE3 of a regular file that does not change while it is hashed (stat before and after)
bool hashStableFile(const std::filesystem::path& path, const hash_progress_t& progress, PathStat& stat,
     Blake3Hash& hash, bool& interrupted);

}  // namespace annex

#endif // DATA_ANNEX_SUBTREE_INTERNAL_H
