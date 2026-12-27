// Subtree: checks of the files against the register — verify(), scan(), list(), findOriginal().

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "defines_base.h"
#include "data-annex/subtree_internal.h"
#include "data-annex/subtree_rules.h"

namespace fs = std::filesystem;

namespace annex {

struct scan_directory_t {
    std::string            path;          // from the subtree root, "" = the root
    const compiled_rule_t* container;     // the best container rule of the ancestors
    bool                   covered = false;  // list(): inside a directory covered by a rule
};

// an unknown file of a listing and its hash (computed on the first size match)
struct list_unknown_t {
    std::size_t               entryI = 0;
    PathStat                  stat;
    std::optional<Blake3Hash> hash;
    bool                      unreadable = false;
};

static bool fileStateOf(const Record& record, const fs::path& path, const PathStat& stat, Depth depth,
            const hash_progress_t& progress, FileState& state, bool& hashMatched, bool& interrupted);
static bool hasRegisteredUnder(const std::map<std::string, Record>& registered, const std::string& directory);
static bool listDirectory(const fs::path& directory, std::vector<std::string>& names);
static bool updateHashAt(SqliteDb& db, bool ownTransaction, const std::vector<UuidBytes>& uuids);
static bool unknownHash(const fs::path& root, const std::string& path, list_unknown_t& unknown);

bool Subtree::verify(const UuidBytes& uuid, Depth depth, FileState& state) {
    constexpr const char* context = "[Subtree.verify()]";
    std::optional<Record> record;
    if (!get(uuid, record)) { return false; }
    if (!record || record->removed) {
        printf("%s ERROR: %s is not an active record\n", context, uuidText(uuid).c_str());
        return false;
    }
    std::optional<fs::path> path;
    if (!absolutePath(record->location, path)) { return false; }
    if (!path) {
        state = FileState::volumeUnavailable;
        return true;
    }
    PathStat stat;
    if (!statPath(*path, stat)) { return false; }
    bool hashMatched = false;
    bool interrupted = false;
    if (!fileStateOf(*record, *path, stat, depth, {}, state, hashMatched, interrupted)) { return false; }
    return !hashMatched || updateHashAt(db_, batchOpId_ == 0, {uuid});
}

bool Subtree::scan(Depth depth, const annex_progress_t& progress, ScanReport& report) {
    constexpr const char* context = "[Subtree.scan()]";
    report = ScanReport{};
    RuleSet rules;
    if (!rules.load(root_, db_)) { return false; }
    Filter internalOnly;
    internalOnly.pathPrefix = "";
    std::vector<Record> records;
    if (!find(internalOnly, records)) { return false; }
    std::map<std::string, Record> registered;
    for (const Record& record : records) { registered[record.location.path] = record; }

    std::set<std::string> seen;
    std::vector<std::string> unknownFiles;
    std::vector<UuidBytes> hashChecked;
    std::uint64_t files = 0;
    std::uint64_t bytes = 0;
    bool stop = false;
    std::vector<scan_directory_t> stack = {{"", nullptr}};
    while (!stack.empty() && !stop) {
        const scan_directory_t directory = stack.back();
        stack.pop_back();
        const fs::path directoryPath = directory.path.empty() ? root_ : root_ / directory.path;
        std::vector<std::string> names;
        if (!listDirectory(directoryPath, names)) {
            report.unreadable.push_back(directory.path.empty() ? "." : directory.path);
            continue;
        }
        const std::vector<std::string> directoryComponents = splitPath(directory.path);
        const compiled_rule_t* container =
            RuleSet::betterRule(directory.container, rules.bestContainerRule(directoryComponents, names));
        std::vector<scan_directory_t> subdirectories;
        for (std::size_t nameI = 0; nameI < names.size() && !stop; nameI++) {
            const std::string& name = names[nameI];
            if (directory.path.empty() && isDatabaseName(name)) { continue; }
            const std::string path = directory.path.empty() ? name : directory.path + "/" + name;
            const fs::path absolute = directoryPath / name;
            PathStat stat;
            if (!statPath(absolute, stat)) {
                report.unreadable.push_back(path);
                continue;
            }
            if (stat.type == PathType::none) { continue; }
            if (stat.type == PathType::symlink) {
                report.symlinks.push_back(path);
                continue;
            }
            std::vector<std::string> components = directoryComponents;
            components.push_back(name);
            const compiled_rule_t* rule = RuleSet::betterRule(container, rules.bestMatchRule(components));
            if (stat.type == PathType::directory) {
                PathStat db;
                if (statPath(absolute / DATA_ANNEX_DB_FILENAME, db) && db.type != PathType::none) {
                    report.nested.push_back(path);
                    continue;
                }
                // a directory covered by a rule is entered only for the registered files in it
                if (rule && !hasRegisteredUnder(registered, path)) { continue; }
                subdirectories.push_back({path, container});
                continue;
            }
            const auto recordIt = registered.find(path);
            if (recordIt == registered.end()) {
                if (!rule) { unknownFiles.push_back(path); }
                continue;
            }
            files++;
            seen.insert(path);
            const Record& record = recordIt->second;
            const std::uint64_t bytesBefore = bytes;
            const hash_progress_t hashProgress = [&](std::uint64_t hashed) {
                return !progress || progress(files, bytesBefore + hashed);
            };
            FileState state = FileState::ok;
            bool hashMatched = false;
            bool interrupted = false;
            if (!fileStateOf(record, absolute, stat, depth, hashProgress, state, hashMatched, interrupted)) {
                if (interrupted) {
                    stop = true;
                } else {
                    report.unreadable.push_back(path);
                }
                continue;
            }
            if (depth == Depth::full) { bytes += stat.size; }
            if (hashMatched) { hashChecked.push_back(record.uuid); }
            if (state != FileState::ok) { report.changed.push_back({record.uuid, state}); }
            if (progress && !progress(files, bytes)) { stop = true; }
        }
        // reversed: the stack pops the subdirectories in the name order
        stack.insert(stack.end(), subdirectories.rbegin(), subdirectories.rend());
    }
    report.complete = !stop;
    if (!updateHashAt(db_, batchOpId_ == 0, hashChecked)) { return false; }
    std::sort(unknownFiles.begin(), unknownFiles.end());
    if (!report.complete) {
        report.unknown = unknownFiles;
        printf("%s the scan of %s is interrupted after %llu file(s)\n", context, root_.c_str(),
            static_cast<unsigned long long>(files));
        return true;
    }

    // vanished: not seen and not reachable otherwise (an unreadable directory on the way is not a vanishing)
    std::vector<const Record*> vanished;
    for (const auto& [path, record] : registered) {
        if (seen.count(path) > 0) { continue; }
        PathStat stat;
        if (!statPath(root_ / path, stat)) { continue; }
        if (stat.type == PathType::none) { vanished.push_back(&record); }
    }

    // moves: an unknown file with the same size and hash
    std::map<std::string, Blake3Hash> unknownHashes;
    std::set<std::string> moved;
    for (const Record* record : vanished) {
        MoveCandidates candidates;
        candidates.uuid = record->uuid;
        for (const std::string& path : unknownFiles) {
            PathStat stat;
            if (!statPath(root_ / path, stat) || stat.type != PathType::regular || stat.size != record->size) {
                continue;
            }
            auto hashIt = unknownHashes.find(path);
            if (hashIt == unknownHashes.end()) {
                Blake3Hash hash{};
                PathStat stable;
                bool interrupted = false;
                if (!hashStableFile(root_ / path, {}, stable, hash, interrupted)) {
                    report.unreadable.push_back(path);
                    continue;
                }
                hashIt = unknownHashes.emplace(path, hash).first;
            }
            if (hashIt->second == record->hash) { candidates.paths.push_back(path); }
        }
        report.missing.push_back(record->uuid);
        if (!candidates.paths.empty()) {
            moved.insert(candidates.paths.begin(), candidates.paths.end());
            report.moves.push_back(candidates);
        }
    }
    for (const std::string& path : unknownFiles) {
        if (moved.count(path) == 0) { report.unknown.push_back(path); }
    }
    return true;
}

bool Subtree::list(std::string_view directory, bool recursive, Depth depth, const std::vector<const Subtree*>& references,
        const annex_progress_t& progress, Listing& listing) {
    constexpr const char* context = "[Subtree.list()]";
    listing = Listing{};
    std::string start(directory);
    while (!start.empty() && start.back() == '/') { start.pop_back(); }
    RuleSet rules;
    if (!rules.load(root_, db_)) { return false; }
    const std::vector<std::string> startComponents = splitPath(start);
    const compiled_rule_t* inherited = nullptr;
    if (!start.empty()) {
        Classification classification;
        if (!classify(start, classification)) { return false; }
        PathStat stat;
        if (!statPath(root_ / start, stat)) { return false; }
        if (stat.type != PathType::directory || classification.pathClass == PathClass::symlink ||
                classification.pathClass == PathClass::nestedSubtree) {
            printf("%s ERROR: '%s' is not a directory of the subtree (%s)\n", context, start.c_str(),
                stat.type == PathType::directory ? pathClassText(classification.pathClass) : "not a directory");
            return false;
        }
        // the container rules of the ancestors
        for (std::size_t depthI = 0; depthI < startComponents.size(); depthI++) {
            const std::vector<std::string> ancestor(startComponents.begin(), startComponents.begin() + long(depthI));
            std::vector<std::string> names;
            if (!listDirectory(root_ / joinPath(ancestor, ancestor.size()), names)) { return false; }
            inherited = RuleSet::betterRule(inherited, rules.bestContainerRule(ancestor, names));
        }
    }
    Filter internalOnly;
    internalOnly.pathPrefix = "";
    std::vector<Record> records;
    if (!find(internalOnly, records)) { return false; }
    std::map<std::string, Record> registered;
    for (const Record& record : records) { registered[record.location.path] = record; }

    std::set<std::string> seen;
    std::vector<list_unknown_t> unknowns;
    std::vector<UuidBytes> hashChecked;
    std::uint64_t files = 0;
    std::uint64_t bytes = 0;
    bool stop = false;
    std::vector<scan_directory_t> stack = {{start, inherited, false}};
    while (!stack.empty() && !stop) {
        const scan_directory_t current = stack.back();
        stack.pop_back();
        const fs::path directoryPath = current.path.empty() ? root_ : root_ / current.path;
        std::vector<std::string> names;
        if (!listDirectory(directoryPath, names)) {
            listing.unreadable.push_back(current.path.empty() ? "." : current.path);
            continue;
        }
        const std::vector<std::string> directoryComponents = splitPath(current.path);
        const compiled_rule_t* container =
            RuleSet::betterRule(current.container, rules.bestContainerRule(directoryComponents, names));
        std::vector<scan_directory_t> subdirectories;
        for (std::size_t nameI = 0; nameI < names.size() && !stop; nameI++) {
            const std::string& name = names[nameI];
            if (current.path.empty() && isDatabaseName(name)) { continue; }
            const std::string path = current.path.empty() ? name : current.path + "/" + name;
            const fs::path absolute = directoryPath / name;
            PathStat stat;
            if (!statPath(absolute, stat)) {
                listing.unreadable.push_back(path);
                continue;
            }
            if (stat.type == PathType::none) { continue; }
            ListEntry entry;
            entry.path = path;
            if (stat.type == PathType::symlink) {
                entry.pathClass = PathClass::symlink;
                listing.entries.push_back(entry);
                continue;
            }
            std::vector<std::string> components = directoryComponents;
            components.push_back(name);
            const compiled_rule_t* rule = RuleSet::betterRule(container, rules.bestMatchRule(components));
            // a directory with a container match in it is covered as a whole (as classify() sees it)
            std::vector<std::string> children;
            if (stat.type == PathType::directory && rules.hasContainerRules() && listDirectory(absolute, children)) {
                rule = RuleSet::betterRule(rule, rules.bestContainerRule(components, children));
            }
            if (rule) {
                entry.pathClass = pathClassOfRule(rule->effective.rule.kind);
                entry.rule = rule->effective;
            }
            if (stat.type == PathType::directory) {
                entry.directory = true;
                PathStat db;
                if (statPath(absolute / DATA_ANNEX_DB_FILENAME, db) && db.type != PathType::none) {
                    entry.pathClass = PathClass::nestedSubtree;
                    entry.rule.reset();
                    listing.entries.push_back(entry);
                    continue;
                }
                const bool covered = current.covered || rule != nullptr;
                // a covered directory is one entry; it is entered only for the registered files in it
                if ((!covered && !recursive) || (rule && !current.covered)) { listing.entries.push_back(entry); }
                if (recursive && (!covered || hasRegisteredUnder(registered, path))) {
                    subdirectories.push_back({path, container, covered});
                }
                continue;
            }
            const auto recordIt = registered.find(path);
            if (recordIt == registered.end()) {
                if (current.covered) { continue; }
                if (!rule) { unknowns.push_back({listing.entries.size(), stat, std::nullopt, false}); }
                listing.entries.push_back(entry);
                continue;
            }
            files++;
            seen.insert(path);
            const Record& record = recordIt->second;
            entry.pathClass = PathClass::registered;
            entry.rule.reset();
            entry.uuid = record.uuid;
            const std::uint64_t bytesBefore = bytes;
            const hash_progress_t hashProgress = [&](std::uint64_t hashed) {
                return !progress || progress(files, bytesBefore + hashed);
            };
            FileState state = FileState::ok;
            bool hashMatched = false;
            bool interrupted = false;
            if (!fileStateOf(record, absolute, stat, depth, hashProgress, state, hashMatched, interrupted)) {
                if (interrupted) {
                    stop = true;
                } else {
                    listing.unreadable.push_back(path);
                }
                continue;
            }
            entry.state = state;
            listing.entries.push_back(entry);
            if (depth == Depth::full) { bytes += stat.size; }
            if (hashMatched) { hashChecked.push_back(record.uuid); }
            if (progress && !progress(files, bytes)) { stop = true; }
        }
        // reversed: the stack pops the subdirectories in the name order
        stack.insert(stack.end(), subdirectories.rbegin(), subdirectories.rend());
    }
    listing.complete = !stop;
    if (!updateHashAt(db_, batchOpId_ == 0, hashChecked)) { return false; }
    if (!listing.complete) {
        printf("%s the listing of %s is interrupted after %llu file(s)\n", context,
            (root_ / start).c_str(), static_cast<unsigned long long>(files));
        return true;
    }

    // vanished records of the whole subtree: a file may come into the directory from elsewhere
    const std::string scopePrefix = start.empty() ? "" : start + "/";
    for (const auto& [path, record] : registered) {
        if (seen.count(path) > 0) { continue; }
        PathStat stat;
        if (!statPath(root_ / path, stat) || stat.type != PathType::none) { continue; }
        MoveCandidates candidates;
        candidates.uuid = record.uuid;
        for (list_unknown_t& unknown : unknowns) {
            if (unknown.stat.size != record.size || unknown.unreadable) { continue; }
            ListEntry& entry = listing.entries[unknown.entryI];
            if (!unknownHash(root_, entry.path, unknown)) {
                listing.unreadable.push_back(entry.path);
                continue;
            }
            if (*unknown.hash != record.hash) { continue; }
            candidates.paths.push_back(entry.path);
            entry.likeness = Likeness::moveCandidate;
            entry.uuid = record.uuid;
            entry.likePath = path;
            entry.likeRoot = root_;
        }
        const bool inScope = path.compare(0, scopePrefix.size(), scopePrefix) == 0 &&
            (recursive || path.find('/', scopePrefix.size()) == std::string::npos);
        if (inScope) { listing.missing.push_back(record.uuid); }
        if (!candidates.paths.empty()) { listing.moves.push_back(candidates); }
    }

    // copies: of an active record (wins) or of a deleted one, here and in the references
    std::vector<const Subtree*> subtrees = {this};
    subtrees.insert(subtrees.end(), references.begin(), references.end());
    for (list_unknown_t& unknown : unknowns) {
        ListEntry& entry = listing.entries[unknown.entryI];
        if (entry.likeness != Likeness::none || unknown.unreadable) { continue; }
        for (const Subtree* subtree : subtrees) {
            std::vector<Record> sameSize;
            if (!subtree->recordsOfSize(unknown.stat.size, sameSize)) { return false; }
            for (const Record& record : sameSize) {
                const bool active = !record.removed;
                const bool deleted = record.removed && *record.removed == Removed::deleted;
                if (!active && !deleted) { continue; }
                if (entry.likeness == Likeness::copy || (deleted && entry.likeness == Likeness::deletedCopy)) {
                    continue;
                }
                if (!unknownHash(root_, entry.path, unknown)) {
                    listing.unreadable.push_back(entry.path);
                    break;
                }
                if (*unknown.hash != record.hash) { continue; }
                entry.likeness = active ? Likeness::copy : Likeness::deletedCopy;
                entry.uuid = record.uuid;
                entry.likePath = record.location.volumeUuid ? *record.location.volumeUuid + ":" +
                    record.location.path : record.location.path;
                entry.likeRoot = subtree->root();
            }
            if (unknown.unreadable || entry.likeness == Likeness::copy) { break; }
        }
    }
    return true;
}

bool Subtree::findOriginal(const fs::path& file, std::vector<Original>& originals) const {
    constexpr const char* context = "[Subtree.findOriginal()]";
    originals.clear();
    PathStat stat;
    if (!statPath(file, stat)) { return false; }
    if (stat.type != PathType::regular) {
        printf("%s ERROR: not a regular file: %s\n", context, file.c_str());
        return false;
    }

    // this subtree and all the nested ones
    std::vector<fs::path> roots = {root_};
    std::error_code error;
    fs::recursive_directory_iterator walk(root_, fs::directory_options::skip_permission_denied, error);
    for (; !error && walk != fs::recursive_directory_iterator(); walk.increment(error)) {
        if (walk->is_symlink(error) || !walk->is_directory(error)) { continue; }
        PathStat db;
        if (statPath(walk->path() / DATA_ANNEX_DB_FILENAME, db) && db.type == PathType::regular) {
            roots.push_back(walk->path());
        }
    }
    if (error) {
        printf("%s ERROR: cannot walk %s: %s\n", context, root_.c_str(), error.message().c_str());
        return false;
    }

    // the size first, the hash only for a match
    std::optional<Blake3Hash> hash;
    const std::string sql = std::string("SELECT ") + REGISTER_COLUMNS + " FROM register WHERE size = " +
        std::to_string(stat.size) + " ORDER BY path";
    for (const fs::path& root : roots) {
        std::vector<Record> records;
        SqliteDb nestedDb;
        SqliteDb* db = &db_;
        if (root != root_) {
            if (!nestedDb.open(root / DATA_ANNEX_DB_FILENAME, false)) { return false; }
            db = &nestedDb;
        }
        if (!selectRecords(*db, sql, {}, nullptr, records)) { return false; }
        if (records.empty()) { continue; }
        if (!hash) {
            Blake3Hash fileHash{};
            PathStat stable;
            bool interrupted = false;
            if (!hashStableFile(file, {}, stable, fileHash, interrupted)) { return false; }
            hash = fileHash;
        }
        for (const Record& record : records) {
            if (record.hash == *hash) { originals.push_back({root, record}); }
        }
    }
    return true;
}

// ------------------------------------------------------------------ helpers

static bool fileStateOf(const Record& record, const fs::path& path, const PathStat& stat, Depth depth,
        const hash_progress_t& progress, FileState& state, bool& hashMatched, bool& interrupted) {
    hashMatched = false;
    interrupted = false;
    if (stat.type != PathType::regular) {
        state = FileState::missing;
        return true;
    }
    if (stat.size != record.size) {
        state = FileState::modified;
        return true;
    }
    if (depth == Depth::quick) {
        state = stat.mtimeNs == record.mtimeNs ? FileState::ok : FileState::needsFull;
        return true;
    }
    Blake3Hash hash{};
    if (!blake3File(path, progress, hash, interrupted)) { return false; }
    if (hash == record.hash) {
        hashMatched = true;
        state = stat.mtimeNs == record.mtimeNs ? FileState::ok : FileState::touched;
    } else {
        state = stat.mtimeNs == record.mtimeNs ? FileState::suspectCorruption : FileState::modified;
    }
    return true;
}

static bool hasRegisteredUnder(const std::map<std::string, Record>& registered, const std::string& directory) {
    const std::string prefix = directory + "/";
    const auto it = registered.lower_bound(prefix);
    return it != registered.end() && it->first.compare(0, prefix.size(), prefix) == 0;
}

static bool listDirectory(const fs::path& directory, std::vector<std::string>& names) {
    names.clear();
    std::error_code error;
    fs::directory_iterator entries(directory, error);
    for (; !error && entries != fs::directory_iterator(); entries.increment(error)) {
        names.push_back(entries->path().filename().string());
    }
    if (error) {
        printf("[listDirectory()] ERROR: %s: %s\n", directory.c_str(), error.message().c_str());
        return false;
    }
    std::sort(names.begin(), names.end());
    return true;
}

static bool unknownHash(const fs::path& root, const std::string& path, list_unknown_t& unknown) {
    if (unknown.hash) { return true; }
    if (unknown.unreadable) { return false; }
    Blake3Hash hash{};
    PathStat stable;
    bool interrupted = false;
    if (!hashStableFile(root / path, {}, stable, hash, interrupted)) {
        unknown.unreadable = true;
        return false;
    }
    unknown.hash = hash;
    return true;
}

// hash_at is not journaled and needs no operation
static bool updateHashAt(SqliteDb& db, bool ownTransaction, const std::vector<UuidBytes>& uuids) {
    if (uuids.empty()) { return true; }
    if (ownTransaction && !db.begin()) { return false; }
    SqliteStatement update;
    bool ok = db.prepare("UPDATE register SET hash_at = ?1 WHERE uuid = ?2", update);
    for (std::size_t uuidI = 0; uuidI < uuids.size() && ok; uuidI++) {
        ok = update.reset() && update.bindInt64(1, unixNow()) &&
            update.bindBlob(2, uuids[uuidI].data(), uuids[uuidI].size()) && update.run();
    }
    update.finalize();
    if (!ownTransaction) { return ok; }
    if (!ok || !db.commit()) {
        db.rollback();
        return false;
    }
    return true;
}

}  // namespace annex
