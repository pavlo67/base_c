// Local level of the file data management: one subtree — one data_structure.sqlite in its root.
//
// Conventions:
//  * Paths are std::string with the bytes exactly as on the disk; they are compared byte by byte.
//  * Every method returns true on success and false on a real failure (I/O, SQLite, a violated constraint,
//    an unknown uuid) after printing "[Subtree.<method>()] ERROR: ..."; expected file states are results, not errors.
//  * One Subtree object = one connection = one thread. Another thread opens its own Subtree.
//  * Symbolic links are never followed: the walk does not enter them and reports them separately.

#ifndef DATA_ANNEX_SUBTREE_H
#define DATA_ANNEX_SUBTREE_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "lib/hashlib.h"
#include "lib/sqlitelib.h"
#include "lib/uuidlib.h"

namespace annex {

// ------------------------------------------------------------------ data

enum class Removed   { deleted, missing, moved, replaced };
enum class RuleKind  { description, derived, foreign, remains };
enum class RuleScope { match, container };

struct Location {
    std::optional<std::string> volumeUuid;   // nullopt = internal
    std::string                path;         // from the subtree root or from the volume root
};

struct Record {
    UuidBytes              uuid{};
    Location               location;
    std::uint64_t          size = 0;
    std::int64_t           mtimeNs = 0;
    Blake3Hash             hash{};
    std::int64_t           hashAt = 0;       // s
    std::optional<Removed> removed;          // nullopt = active
};

struct Tag {
    std::string type;
    std::string value;
};

struct Rule {
    std::int64_t id = 0;                     // 0 = not in the database yet
    std::string  subpathTemplate;
    RuleScope    scope = RuleScope::match;
    RuleKind     kind = RuleKind::foreign;
    std::int64_t priority = 0;               // the greater wins; equal ones — the greater id
};

struct EffectiveRule {                       // with the inheritance applied
    Rule                  rule;
    std::filesystem::path origin;            // the root of the subtree that holds the rule
    bool                  inherited = false;
};

// ------------------------------------------------------------------ check results

enum class PathClass { registered, description, derived, foreign, remains, nestedSubtree, symlink, unknown };

struct Classification {
    PathClass                    pathClass = PathClass::unknown;  // unknown = new, to be inspected
    std::optional<UuidBytes>     uuid;       // for registered
    std::optional<EffectiveRule> rule;       // for description / derived / foreign / remains
};

enum class Depth { quick, full };            // size + mtime | and the hash

enum class FileState {
    ok,
    touched,             // only mtime has changed (the same hash)
    modified,            // the content has changed
    suspectCorruption,   // the same size and mtime, another hash
    needsFull,           // quick: another mtime, the same size — only the hash decides
    missing,
    volumeUnavailable,   // external: the volume is not attached; it is NOT missing
};

struct MoveCandidates {                      // more than one candidate — a human decides
    UuidBytes                uuid{};
    std::vector<std::string> paths;
};

struct ChangedFile {
    UuidBytes uuid{};
    FileState state = FileState::ok;
};

struct ScanReport {
    std::vector<std::string>    unknown;     // new ones; move candidates are not here
    std::vector<UuidBytes>      missing;     // all vanished records
    std::vector<MoveCandidates> moves;       // additional: the vanished records with move candidates
    std::vector<ChangedFile>    changed;
    std::vector<std::string>    nested;      // roots of nested subtrees, the walk does not enter them
    std::vector<std::string>    symlinks;
    std::vector<std::string>    unreadable;  // no access, a read error
    bool                        complete = true;  // false = interrupted by the progress callback
};

// an unknown file that is like some record by its size and hash
enum class Likeness {
    none,
    moveCandidate,       // like a vanished record of this subtree
    copy,                // like an active record (this subtree or a reference one)
    deletedCopy,         // like a deleted record: its content was discarded consciously
};

struct ListEntry {
    std::string                  path;               // from the subtree root
    bool                         directory = false;
    PathClass                    pathClass = PathClass::unknown;  // a plain directory is unknown
    std::optional<UuidBytes>     uuid;               // registered; for a likeness — the record it is like
    std::optional<FileState>     state;              // registered
    std::optional<EffectiveRule> rule;               // description / derived / foreign / remains
    Likeness                     likeness = Likeness::none;
    std::optional<std::string>   likePath;           // the path of the record it is like
    std::filesystem::path        likeRoot;           // the root of the subtree that holds that record
};

struct Listing {
    std::vector<ListEntry>   entries;                // in the walk order (names sorted)
    std::vector<UuidBytes>   missing;                // registered under the directory, vanished
    std::vector<MoveCandidates> moves;               // additional: vanished records (here or elsewhere) with candidates among the entries
    std::vector<std::string> unreadable;
    bool                     complete = true;        // false = interrupted by the progress callback
};

struct Original {                            // record.removed shows the removed ones
    std::filesystem::path subtreeRoot;
    Record                record;
};

// Called periodically; false = interrupt. files/bytes — how many are processed already.
using annex_progress_t = std::function<bool(std::uint64_t files, std::uint64_t bytes)>;

// ------------------------------------------------------------------ operations and history

enum class OpState { pending, done, aborted };

struct Operation {
    std::int64_t                id = 0;
    std::string                 kind;
    OpState                     state = OpState::pending;
    std::int64_t                startedAt = 0;
    std::optional<std::int64_t> finishedAt;
    std::optional<UuidBytes>    uuid;
    std::optional<std::string>  pathFrom;
    std::optional<std::string>  pathTo;
    std::optional<std::string>  subtreeTo;
    std::optional<std::string>  note;
};

struct HistoryEntry {
    std::int64_t                at = 0;
    std::optional<std::int64_t> opId;        // nullopt = an edit bypassing the library
    std::string                 action;      // insert, update, delete
    std::optional<Record>       record;      // a register edit (hash_at is not journaled, here it is 0)
    std::optional<Tag>          tag;         // a tag edit
};

struct Filter {                              // the conditions are joined with AND
    std::optional<std::string> pathPrefix;   // a directory
    std::optional<Blake3Hash>  hash;
    std::vector<Tag>           tags;         // an empty value = any value of this type
    bool                       includeRemoved = false;
};

// ------------------------------------------------------------------ texts (as in the database)

const char* removedText(Removed removed);
bool        parseRemoved(const std::string& text, Removed& removed);
const char* ruleKindText(RuleKind kind);
bool        parseRuleKind(const std::string& text, RuleKind& kind);
const char* ruleScopeText(RuleScope scope);
bool        parseRuleScope(const std::string& text, RuleScope& scope);
const char* opStateText(OpState state);
bool        parseOpState(const std::string& text, OpState& state);
const char* fileStateText(FileState state);
const char* pathClassText(PathClass pathClass);
const char* likenessText(Likeness likeness);

// ------------------------------------------------------------------ subtree

class Subtree {
public:
    // If there is a subtree above, its records for the files under root move here keeping uuid and tags,
    // and become moved there.
    static bool create(const std::filesystem::path& root, std::unique_ptr<Subtree>& subtree);
    // Does not touch unfinished operations: see pendingOperations() and recover().
    static bool open(const std::filesystem::path& root, std::unique_ptr<Subtree>& subtree);
    // The nearest subtree that path belongs to; nullopt = none.
    static bool locate(const std::filesystem::path& path, std::optional<std::filesystem::path>& root);
    // The highest directory where locate() looks for a subtree, for the whole process (also for the inherited rules
    // and the adoption from a parent); a path outside it is not limited; empty = no limit (the default).
    static void setSearchCeiling(const std::filesystem::path& directory);
    static const std::filesystem::path& searchCeiling();
    // The nearest subtree above the directory; nullopt = none or the directory is the search ceiling.
    static bool locateParent(const std::filesystem::path& directory, std::optional<std::filesystem::path>& root);

    Subtree(const Subtree&) = delete;
    Subtree& operator=(const Subtree&) = delete;
    ~Subtree();

    [[nodiscard]] const std::filesystem::path& root() const { return root_; }
    [[nodiscard]] const std::string& subtreeUuid() const { return subtreeUuid_; }

    // The same move of records as in create(), but for a ready subtree that was put inside another one.
    bool adoptFromParent(std::size_t& adopted);

    bool pendingOperations(std::vector<Operation>& operations) const;
    bool recover(std::vector<Operation>& operations);  // finishes or aborts; returns what happened to what

    // --- checks: change nothing except hash_at after a successful full check
    bool classify(std::string_view path, Classification& classification) const;
    bool scan(Depth depth, const annex_progress_t& progress, ScanReport& report);
    bool verify(const UuidBytes& uuid, Depth depth, FileState& state);
    bool findOriginal(const std::filesystem::path& file, std::vector<Original>& originals) const;
    // The entries of a directory ("" = the root), with recursive — of all its subdirectories (a directory covered by a
    // rule is one entry; nested subtrees are not entered). Unknown files are compared with the records of this subtree
    // and of the references (other subtrees, e.g. on other disks) by size and hash.
    bool list(std::string_view directory, bool recursive, Depth depth, const std::vector<const Subtree*>& references,
        const annex_progress_t& progress, Listing& listing);

    // --- register
    bool add(const std::vector<Location>& files, const std::vector<Tag>& tags, std::vector<UuidBytes>& uuids);
    // Registers the unknown files under directory that match the template (the rules syntax; without "/" — the file
    // name on any depth, with "/" — from directory). Move candidates and deleted copies are skipped.
    // With dryRun only paths are filled.
    bool addMatching(std::string_view directory, std::string_view pattern, const std::vector<Tag>& tags, bool dryRun,
        std::vector<std::string>& paths, std::vector<UuidBytes>& uuids);
    bool get(const UuidBytes& uuid, std::optional<Record>& record) const;
    bool find(const Filter& filter, std::vector<Record>& records) const;
    bool resolve(const UuidBytes& uuid, std::optional<std::filesystem::path>& path) const;  // nullopt = no volume or removed
    bool relocate(const UuidBytes& uuid, const Location& to);       // checks the hash; clears missing
    bool touch(const UuidBytes& uuid);                              // checks the hash; accepts the new mtime
    bool replace(const UuidBytes& uuid, UuidBytes& newUuid);        // a new record with the old one's tags
    bool markRemoved(const UuidBytes& uuid, Removed removed);       // only the record, not the file

    // --- file actions (an intent in operations -> FS -> commit); internal only
    bool moveFile(const UuidBytes& uuid, std::string_view to);      // does not overwrite an existing file
    bool transferFile(const UuidBytes& uuid, Subtree& destination, std::string_view to);
    bool removeFile(const UuidBytes& uuid);                         // removes the file, sets deleted
    // Removes an unregistered file and remembers its content as a deleted record, so its copies are recognized
    // (Likeness::deletedCopy). A copy of an already deleted record is removed without a new record. uuid — the record.
    bool discardFile(std::string_view path, UuidBytes& uuid);

    // --- tags
    bool tagAdd(const UuidBytes& uuid, const Tag& tag);
    bool tagRemove(const UuidBytes& uuid, const Tag& tag);
    bool tagList(const UuidBytes& uuid, std::vector<Tag>& tags) const;

    // --- rules
    bool ruleAdd(const Rule& rule, std::int64_t& id);
    bool ruleUpdate(const Rule& rule);                              // by rule.id
    bool ruleRemove(std::int64_t id);
    bool ruleList(bool withInherited, std::vector<EffectiveRule>& rules) const;

    bool history(const UuidBytes& uuid, std::vector<HistoryEntry>& entries) const;

private:
    friend class Batch;

    explicit Subtree(std::filesystem::path root);

    // An edit of the register, tags or rules: inside a Batch it joins the batch operation, otherwise it is
    // its own operation and transaction; endEdit(false) rolls it back (or spoils the batch).
    bool beginEdit(std::string_view kind, const UuidBytes* uuid, std::string_view note);
    bool endEdit(bool ok);
    // A file action: the pending intent is committed before the action, endFileAction() finishes it with
    // the register changes made between the two calls (in one transaction).
    bool beginFileAction(std::string_view kind, const UuidBytes& uuid, std::string_view pathFrom,
        std::string_view pathTo, std::string_view subtreeTo, std::string_view note, std::int64_t& opId);
    bool openFileActionCommit(std::int64_t opId);
    bool endFileAction(std::int64_t opId);
    bool setOperationState(std::int64_t opId, OpState state);
    // the active internal record that matches its file (size + mtime)
    bool movableRecord(const UuidBytes& uuid, const char* context, Record& record) const;
    // the file is at its destination: the destination record, the source file away, the source record moved
    bool finishTransfer(std::int64_t opId, const Record& record, Subtree& destination, std::string_view to);
    bool recoverOperation(const Operation& operation, OpState& state);

    // nullopt: the volume of an external location is not attached
    bool absolutePath(const Location& location, std::optional<std::filesystem::path>& path) const;
    // a clean relative path without symlinks and nested subtrees on the way, not the database itself
    bool checkInternalPath(std::string_view path, const char* context) const;
    bool readOperations(std::string_view where, std::vector<Operation>& operations) const;
    bool insertRecord(const Record& record);
    // the records with this size (all, the removed ones too)
    bool recordsOfSize(std::uint64_t size, std::vector<Record>& records) const;

    static std::filesystem::path searchCeiling_;

    std::filesystem::path root_;
    std::string           subtreeUuid_;
    mutable SqliteDb      db_;
    std::int64_t          batchOpId_ = 0;   // != 0 while a Batch is active
    bool                  batchFailed_ = false;
};

// Several edits as one operation and one transaction. Without commit() — a rollback.
// File actions inside a Batch are forbidden: their intent must be committed before the action.
class Batch {
public:
    explicit Batch(Subtree& subtree) : subtree_(subtree) {}
    Batch(const Batch&) = delete;
    Batch& operator=(const Batch&) = delete;
    ~Batch();

    bool begin(std::string_view kind, std::string_view note);
    bool commit();

private:
    Subtree& subtree_;
    bool     active_ = false;
};

}  // namespace annex

#endif // DATA_ANNEX_SUBTREE_H
