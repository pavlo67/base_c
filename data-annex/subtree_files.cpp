// Subtree: file actions through an intent in operations — moveFile(), removeFile(), discardFile(), transferFile(),
// recover().
//
// Every action: 1) the pending intent is committed; 2) the filesystem action; 3) the register changes and
// the done state are committed in one transaction. After a failure between 1 and 3 recover() sees the intent
// and finishes or aborts it by the state of the files.

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <unistd.h>

#include "defines_base.h"
#include "lib/filelib.h"
#include "data-annex/subtree_internal.h"

namespace fs = std::filesystem;

namespace annex {

static constexpr const char* OP_MOVE = "move";
static constexpr const char* OP_REMOVE = "remove";
static constexpr const char* OP_TRANSFER = "transfer";
static constexpr const char* OP_DISCARD_COPY = "discard_copy";
static constexpr const char* NOTE_DISCARD = "discard";

static bool prepareParent(const fs::path& path, const char* context);
static bool sameContent(const fs::path& path, const Record& record);

bool Subtree::moveFile(const UuidBytes& uuid, std::string_view to) {
    constexpr const char* context = "[Subtree.moveFile()]";
    Record record;
    if (!movableRecord(uuid, context, record) || !checkInternalPath(to, context)) { return false; }
    const std::string destination(to);
    if (destination == record.location.path) {
        printf("%s ERROR: %s is at '%s' already\n", context, uuidText(uuid).c_str(), destination.c_str());
        return false;
    }
    const fs::path source = root_ / record.location.path;
    const fs::path target = root_ / destination;
    if (!prepareParent(target, context)) { return false; }

    std::int64_t opId = 0;
    if (!beginFileAction(OP_MOVE, uuid, record.location.path, destination, {}, {}, opId)) { return false; }
    bool exists = false;
    if (!renameNoReplace(source, target, exists)) {
        setOperationState(opId, OpState::aborted);
        return false;
    }
    syncDirectory(target.parent_path());
    SqliteStatement update;
    const bool ok = openFileActionCommit(opId) &&
        db_.prepare("UPDATE register SET path = ?1 WHERE uuid = ?2", update) && update.bindText(1, destination) &&
        update.bindBlob(2, uuid.data(), uuid.size()) && update.run();
    update.finalize();
    if (!ok || !endFileAction(opId)) {
        db_.rollback();
        printf("%s ERROR: %s is moved to %s, but not committed; see recover()\n", context, source.c_str(),
            target.c_str());
        return false;
    }
    return true;
}

bool Subtree::removeFile(const UuidBytes& uuid) {
    constexpr const char* context = "[Subtree.removeFile()]";
    Record record;
    if (!movableRecord(uuid, context, record)) { return false; }
    const fs::path source = root_ / record.location.path;

    std::int64_t opId = 0;
    if (!beginFileAction(OP_REMOVE, uuid, record.location.path, {}, {}, {}, opId)) { return false; }
    if (unlink(source.c_str()) != 0) {
        printf("%s ERROR: cannot remove %s: %s\n", context, source.c_str(), strerror(errno));
        setOperationState(opId, OpState::aborted);
        return false;
    }
    syncDirectory(source.parent_path());
    SqliteStatement update;
    const bool ok = openFileActionCommit(opId) &&
        db_.prepare("UPDATE register SET removed = 'deleted' WHERE uuid = ?1", update) &&
        update.bindBlob(1, uuid.data(), uuid.size()) && update.run();
    update.finalize();
    if (!ok || !endFileAction(opId)) {
        db_.rollback();
        printf("%s ERROR: %s is removed, but not committed; see recover()\n", context, source.c_str());
        return false;
    }
    return true;
}

bool Subtree::discardFile(std::string_view path, UuidBytes& uuid) {
    constexpr const char* context = "[Subtree.discardFile()]";
    const std::string relative(path);
    Classification classification;
    if (!checkInternalPath(path, context) || !classify(path, classification)) { return false; }
    if (classification.pathClass == PathClass::registered) {
        printf("%s ERROR: %s is registered; use removeFile()\n", context, relative.c_str());
        return false;
    }
    if (classification.pathClass == PathClass::symlink || classification.pathClass == PathClass::nestedSubtree) {
        printf("%s ERROR: %s is a %s\n", context, relative.c_str(), pathClassText(classification.pathClass));
        return false;
    }
    if (batchOpId_ != 0) {
        printf("%s ERROR: a file action is forbidden inside a batch\n", context);
        return false;
    }
    const fs::path source = root_ / relative;
    Record record;
    PathStat stat;
    bool interrupted = false;
    if (!hashStableFile(source, {}, stat, record.hash, interrupted)) {
        printf("%s ERROR: cannot hash %s\n", context, source.c_str());
        return false;
    }

    // a copy of a deleted record: only the file goes away
    std::vector<Record> sameSize;
    if (!recordsOfSize(stat.size, sameSize)) { return false; }
    for (const Record& existing : sameSize) {
        if (!existing.removed || *existing.removed != Removed::deleted || existing.hash != record.hash) { continue; }
        if (unlink(source.c_str()) != 0) {
            printf("%s ERROR: cannot remove %s: %s\n", context, source.c_str(), strerror(errno));
            return false;
        }
        syncDirectory(source.parent_path());
        uuid = existing.uuid;
        // the operation is only a trace of the removal
        return beginEdit(OP_DISCARD_COPY, &existing.uuid, relative) && endEdit(true);
    }

    // the record is inserted together with the intent: after a failure recover() finishes it as a remove
    if (!makeUuidV7(record.uuid)) { return false; }
    record.location = {std::nullopt, relative};
    record.size = stat.size;
    record.mtimeNs = stat.mtimeNs;
    record.hashAt = unixNow();
    std::int64_t opId = 0;
    if (!db_.begin()) { return false; }
    if (!insertOperation(db_, OP_REMOVE, OpState::pending, &record.uuid, relative, {}, {}, NOTE_DISCARD, opId) ||
            !writeMeta(db_, META_CURRENT_OP, std::to_string(opId)) || !insertRecord(record) ||
            !deleteMeta(db_, META_CURRENT_OP) || !db_.commit()) {
        db_.rollback();
        printf("%s ERROR: cannot register %s\n", context, relative.c_str());
        return false;
    }
    if (unlink(source.c_str()) != 0) {
        printf("%s ERROR: cannot remove %s: %s\n", context, source.c_str(), strerror(errno));
        SqliteStatement remove;
        bool undone = openFileActionCommit(opId) && db_.prepare("DELETE FROM register WHERE uuid = ?1", remove) &&
            remove.bindBlob(1, record.uuid.data(), record.uuid.size()) && remove.run();
        remove.finalize();
        undone = undone && deleteMeta(db_, META_CURRENT_OP) && db_.commit();
        if (!undone) {
            db_.rollback();
            printf("%s ERROR: %s stays registered\n", context, relative.c_str());
        }
        setOperationState(opId, OpState::aborted);
        return false;
    }
    syncDirectory(source.parent_path());
    SqliteStatement update;
    const bool ok = openFileActionCommit(opId) &&
        db_.prepare("UPDATE register SET removed = 'deleted' WHERE uuid = ?1", update) &&
        update.bindBlob(1, record.uuid.data(), record.uuid.size()) && update.run();
    update.finalize();
    if (!ok || !endFileAction(opId)) {
        db_.rollback();
        printf("%s ERROR: %s is removed, but not committed; see recover()\n", context, source.c_str());
        return false;
    }
    uuid = record.uuid;
    return true;
}

bool Subtree::transferFile(const UuidBytes& uuid, Subtree& destination, std::string_view to) {
    constexpr const char* context = "[Subtree.transferFile()]";
    if (&destination == this || destination.subtreeUuid() == subtreeUuid_) {
        printf("%s ERROR: the destination is this subtree; use moveFile()\n", context);
        return false;
    }
    if (destination.batchOpId_ != 0) {
        printf("%s ERROR: a batch is active in the destination %s\n", context, destination.root().c_str());
        return false;
    }
    Record record;
    if (!movableRecord(uuid, context, record) || !destination.checkInternalPath(to, context)) { return false; }
    const fs::path source = root_ / record.location.path;
    const fs::path target = destination.root() / std::string(to);
    if (!prepareParent(target, context)) { return false; }
    PathStat sourceStat;
    PathStat targetDirectory;
    if (!statPath(source, sourceStat) || !statPath(target.parent_path(), targetDirectory)) { return false; }
    const bool sameVolume = sourceStat.device == targetDirectory.device;

    // the destination root in the note lets recover() reach the destination
    std::int64_t opId = 0;
    if (!beginFileAction(OP_TRANSFER, uuid, record.location.path, to, destination.subtreeUuid(),
            destination.root().string(), opId)) {
        return false;
    }
    bool exists = false;
    if (sameVolume) {
        if (!renameNoReplace(source, target, exists)) {
            setOperationState(opId, OpState::aborted);
            return false;
        }
    } else {
        // between volumes: a copy, the hash check, then the copy is put in place
        const fs::path partial = fs::path(target.string() + NEW_FILE_EXTENSION);
        if (!copyFileSynced(source, partial) || !sameContent(partial, record) ||
                !renameNoReplace(partial, target, exists)) {
            unlink(partial.c_str());
            setOperationState(opId, OpState::aborted);
            printf("%s ERROR: cannot copy %s to %s\n", context, source.c_str(), target.c_str());
            return false;
        }
    }
    syncDirectory(target.parent_path());
    if (!finishTransfer(opId, record, destination, to)) {
        printf("%s ERROR: %s is at %s, but the transfer is not committed; see recover()\n", context,
            uuidText(uuid).c_str(), target.c_str());
        return false;
    }
    return true;
}

bool Subtree::recover(std::vector<Operation>& operations) {
    constexpr const char* context = "[Subtree.recover()]";
    if (!pendingOperations(operations)) { return false; }
    for (Operation& operation : operations) {
        OpState state = OpState::pending;
        if (!recoverOperation(operation, state)) { return false; }
        operation.state = state;
        printf("%s operation %lld (%s %s): %s\n", context, static_cast<long long>(operation.id),
            operation.kind.c_str(), operation.uuid ? uuidText(*operation.uuid).c_str() : "-", opStateText(state));
    }
    return true;
}

// ------------------------------------------------------------------ private

bool Subtree::beginFileAction(std::string_view kind, const UuidBytes& uuid, std::string_view pathFrom,
        std::string_view pathTo, std::string_view subtreeTo, std::string_view note, std::int64_t& opId) {
    if (batchOpId_ != 0) {
        printf("[Subtree.beginFileAction()] ERROR: '%.*s' is a file action, it is forbidden inside a batch\n",
            int(kind.size()), kind.data());
        return false;
    }
    if (!db_.begin()) { return false; }
    if (!insertOperation(db_, kind, OpState::pending, &uuid, pathFrom, pathTo, subtreeTo, note, opId) ||
            !db_.commit()) {
        db_.rollback();
        return false;
    }
    return true;
}

bool Subtree::openFileActionCommit(std::int64_t opId) {
    if (!db_.begin()) { return false; }
    if (!writeMeta(db_, META_CURRENT_OP, std::to_string(opId))) {
        db_.rollback();
        return false;
    }
    return true;
}

bool Subtree::endFileAction(std::int64_t opId) {
    SqliteStatement update;
    const bool ok = db_.prepare("UPDATE operations SET state = 'done', finished_at = unixepoch() WHERE id = ?1",
        update) && update.bindInt64(1, opId) && update.run() && deleteMeta(db_, META_CURRENT_OP) && db_.commit();
    if (!ok) { db_.rollback(); }
    return ok;
}

bool Subtree::setOperationState(std::int64_t opId, OpState state) {
    SqliteStatement update;
    const bool ok = db_.prepare("UPDATE operations SET state = ?1, finished_at = unixepoch() WHERE id = ?2",
        update) && update.bindText(1, opStateText(state)) && update.bindInt64(2, opId) && update.run();
    if (!ok) {
        printf("[Subtree.setOperationState()] ERROR: operation %lld stays pending\n", static_cast<long long>(opId));
    }
    return ok;
}

bool Subtree::movableRecord(const UuidBytes& uuid, const char* context, Record& record) const {
    std::optional<Record> found;
    if (!get(uuid, found)) { return false; }
    if (!found || found->removed || found->location.volumeUuid) {
        printf("%s ERROR: %s is not an active internal record\n", context, uuidText(uuid).c_str());
        return false;
    }
    PathStat stat;
    if (!statPath(root_ / found->location.path, stat)) { return false; }
    if (stat.type != PathType::regular || stat.size != found->size || stat.mtimeNs != found->mtimeNs) {
        printf("%s ERROR: %s does not match its record; verify it first\n", context, found->location.path.c_str());
        return false;
    }
    record = *found;
    return true;
}

bool Subtree::finishTransfer(std::int64_t opId, const Record& record, Subtree& destination, std::string_view to) {
    constexpr const char* context = "[Subtree.finishTransfer()]";
    const fs::path target = destination.root() / std::string(to);
    PathStat stat;
    if (!statPath(target, stat)) { return false; }

    // the destination record keeps the uuid and the tags
    std::optional<Record> existing;
    std::vector<Tag> tags;
    if (!destination.get(record.uuid, existing) || !tagList(record.uuid, tags)) { return false; }
    if (!existing || existing->removed || existing->location.path != to) {
        if (!destination.beginEdit("transfer_in", &record.uuid, subtreeUuid_)) { return false; }
        bool ok = true;
        if (existing) {
            SqliteStatement update;
            ok = destination.db_.prepare("UPDATE register SET volume_uuid = NULL, path = ?1, mtime = ?2,"
                " removed = NULL WHERE uuid = ?3", update) && update.bindText(1, to) &&
                update.bindInt64(2, stat.mtimeNs) && update.bindBlob(3, record.uuid.data(), record.uuid.size()) &&
                update.run();
        } else {
            Record arrived = record;
            arrived.location = Location{std::nullopt, std::string(to)};
            arrived.mtimeNs = stat.mtimeNs;
            ok = destination.insertRecord(arrived) && insertTags(destination.db_, record.uuid, tags);
        }
        if (!destination.endEdit(ok)) {
            printf("%s ERROR: cannot register %s in %s\n", context, uuidText(record.uuid).c_str(),
                destination.root().c_str());
            return false;
        }
    }

    // a copy leaves the source file: it goes away only after the destination record is committed
    const fs::path source = root_ / record.location.path;
    PathStat sourceStat;
    if (!statPath(source, sourceStat)) { return false; }
    if (sourceStat.type == PathType::regular) {
        if (unlink(source.c_str()) != 0) {
            printf("%s ERROR: cannot remove the source %s: %s\n", context, source.c_str(), strerror(errno));
            return false;
        }
        syncDirectory(source.parent_path());
    }

    SqliteStatement update;
    const bool ok = openFileActionCommit(opId) &&
        db_.prepare("UPDATE register SET removed = 'moved' WHERE uuid = ?1", update) &&
        update.bindBlob(1, record.uuid.data(), record.uuid.size()) && update.run();
    update.finalize();
    if (!ok || !endFileAction(opId)) {
        db_.rollback();
        return false;
    }
    return true;
}

bool Subtree::recoverOperation(const Operation& operation, OpState& state) {
    constexpr const char* context = "[Subtree.recoverOperation()]";
    state = OpState::pending;
    std::optional<Record> record;
    if (operation.uuid && !get(*operation.uuid, record)) { return false; }
    if (!record || !operation.pathFrom) {
        printf("%s ERROR: operation %lld has no record or source path, it stays pending\n", context,
            static_cast<long long>(operation.id));
        return true;
    }
    const fs::path source = root_ / *operation.pathFrom;
    PathStat sourceStat;
    if (!statPath(source, sourceStat)) { return false; }
    const bool sourceThere = sourceStat.type != PathType::none;

    if (operation.kind == OP_REMOVE) {
        if (sourceThere) {
            if (!setOperationState(operation.id, OpState::aborted)) { return false; }
            state = OpState::aborted;
            return true;
        }
        SqliteStatement update;
        const bool ok = openFileActionCommit(operation.id) &&
            db_.prepare("UPDATE register SET removed = 'deleted' WHERE uuid = ?1", update) &&
            update.bindBlob(1, record->uuid.data(), record->uuid.size()) && update.run();
        update.finalize();
        if (!ok || !endFileAction(operation.id)) {
            db_.rollback();
            return false;
        }
        state = OpState::done;
        return true;
    }

    if (!operation.pathTo) {
        printf("%s ERROR: operation %lld has no destination path, it stays pending\n", context,
            static_cast<long long>(operation.id));
        return true;
    }

    if (operation.kind == OP_MOVE) {
        const fs::path target = root_ / *operation.pathTo;
        PathStat targetStat;
        if (!statPath(target, targetStat)) { return false; }
        if (!sourceThere && targetStat.type == PathType::regular && sameContent(target, *record)) {
            SqliteStatement update;
            const bool ok = openFileActionCommit(operation.id) &&
                db_.prepare("UPDATE register SET path = ?1 WHERE uuid = ?2", update) &&
                update.bindText(1, *operation.pathTo) &&
                update.bindBlob(2, record->uuid.data(), record->uuid.size()) && update.run();
            update.finalize();
            if (!ok || !endFileAction(operation.id)) {
                db_.rollback();
                return false;
            }
            state = OpState::done;
        } else if (sourceThere && targetStat.type == PathType::none) {
            if (!setOperationState(operation.id, OpState::aborted)) { return false; }
            state = OpState::aborted;
        } else {
            printf("%s ERROR: operation %lld: neither the source %s alone nor the moved file %s is there, it stays pending\n", context,
                static_cast<long long>(operation.id), source.c_str(), target.c_str());
        }
        return true;
    }

    if (operation.kind == OP_TRANSFER) {
        std::unique_ptr<Subtree> destination;
        if (!operation.note || !operation.subtreeTo || !open(*operation.note, destination) ||
                destination->subtreeUuid() != *operation.subtreeTo) {
            printf("%s ERROR: operation %lld: the destination subtree %s is not reachable, it stays pending\n",
                context, static_cast<long long>(operation.id), operation.note ? operation.note->c_str() : "-");
            return true;
        }
        const fs::path target = destination->root() / *operation.pathTo;
        const fs::path partial = fs::path(target.string() + NEW_FILE_EXTENSION);
        PathStat targetStat;
        if (!statPath(target, targetStat)) { return false; }
        if (targetStat.type == PathType::regular && sameContent(target, *record)) {
            if (!finishTransfer(operation.id, *record, *destination, *operation.pathTo)) { return false; }
            state = OpState::done;
        } else if (targetStat.type == PathType::none && sourceThere) {
            unlink(partial.c_str());
            if (!setOperationState(operation.id, OpState::aborted)) { return false; }
            state = OpState::aborted;
        } else {
            printf("%s ERROR: operation %lld: %s is not the transferred file and the source %s, it stays pending\n",
                context, static_cast<long long>(operation.id), target.c_str(),
                sourceThere ? "is there" : "is gone");
        }
        return true;
    }

    printf("%s ERROR: operation %lld of an unknown kind '%s' stays pending\n", context,
        static_cast<long long>(operation.id), operation.kind.c_str());
    return true;
}

// ------------------------------------------------------------------ helpers

static bool prepareParent(const fs::path& path, const char* context) {
    PathStat stat;
    if (!statPath(path, stat)) { return false; }
    if (stat.type != PathType::none) {
        printf("%s ERROR: %s exists already\n", context, path.c_str());
        return false;
    }
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error) {
        printf("%s ERROR: cannot create %s: %s\n", context, path.parent_path().c_str(), error.message().c_str());
        return false;
    }
    return true;
}

static bool sameContent(const fs::path& path, const Record& record) {
    PathStat stat;
    Blake3Hash hash{};
    bool interrupted = false;
    if (!hashStableFile(path, {}, stat, hash, interrupted)) { return false; }
    if (stat.size != record.size || hash != record.hash) {
        printf("[sameContent()] ERROR: %s is not the content of %s\n", path.c_str(), uuidText(record.uuid).c_str());
        return false;
    }
    return true;
}

}  // namespace annex
