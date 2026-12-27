// anx: the console utility of the local data subtree (data-annex).
// Paths are given relative to the current directory (or absolute); the subtree is the nearest one above --dir.

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <cxxopts.hpp>

#include "data-annex/subtree.h"
#include "defines_base.h"
#include "lib/hashlib.h"
#include "lib/uuidlib.h"

namespace fs = std::filesystem;
using namespace annex;

namespace {
    constexpr const char* USAGE =
        "usage: anx COMMAND [ARGS] [OPTIONS]\n"
        "  init [DIR]                       create a subtree (records of the parent subtree move into it)\n"
        "  ls [DIR] [-r] [--full] [--ref SUBTREE]... [-u] [-s] [-g] [-m] [-n] [-o]\n"
        "                                   every file with its class, state, rule, likeness to records;\n"
        "                                   only: -u unknown, -s similar, -g registered, -m missing,\n"
        "                                   -n non-register (by rules), -o other\n"
        "  add PATH... [--tag T=V]...       register files\n"
        "  add --pattern TEMPLATE [DIR] [--dry-run] [--tag T=V]...\n"
        "                                   register the unknown files that match (the rules syntax)\n"
        "  verify PATH|UUID [--full]        check a registered file\n"
        "  info PATH|UUID                   the record, its tags and history\n"
        "  find [--prefix DIR] [--tag T[=V]]... [--removed]\n"
        "  tag PATH|UUID T=V, untag PATH|UUID T=V\n"
        "  touch PATH|UUID, replace PATH|UUID, mark PATH|UUID deleted|missing|moved|replaced\n"
        "  relocate UUID PATH               a vanished file is found at PATH\n"
        "  rm PATH|UUID                     remove; an unregistered file is remembered as deleted\n"
        "  mv PATH|UUID TO, transfer PATH|UUID DESTINATION_PATH\n"
        "  rules [--local], rule-add TEMPLATE [--scope match|container] [--kind K] [--priority N], rule-rm ID\n"
        "                                   K: description, derived, foreign, remains\n"
        "  original FILE                    registered originals of a file\n"
        "  pending, recover                 unfinished file actions\n"
        "  --ceiling DIR (any command)      do not look for subtrees above DIR (also for inherited rules)\n";

    bool openSubtree(const fs::path& directory, std::unique_ptr<Subtree>& subtree);
    bool subtreePath(const Subtree& subtree, const std::string& argument, std::string& path);
    bool recordUuid(const Subtree& subtree, const std::string& argument, UuidBytes& uuid);
    bool parseTag(const std::string& text, Tag& tag);
    void printRecord(const Record& record);
    // the groups of ls lines; no group chosen = all of them
    struct ListFilter {
        bool unknown = false;
        bool similar = false;
        bool registered = false;
        bool missing = false;
        bool nonRegister = false;
        bool other = false;
    };

    constexpr int RULES_ID_WIDTH = 4;
    constexpr int RULES_TEMPLATE_WIDTH = 48;
    constexpr int RULES_SCOPE_WIDTH = 10;
    constexpr int RULES_KIND_WIDTH = 12;
    constexpr int RULES_PRIORITY_WIDTH = 5;

    void printListing(const Subtree& subtree, const Listing& listing, const ListFilter& filter);
    bool listGroupShown(const ListFilter& filter, const std::string& kind, bool emptyDirectory);
    bool directoryHasRecords(const Subtree& subtree, const std::string& path);
    void printRule(const EffectiveRule& rule);
    std::string ruleText(const EffectiveRule& rule);
    std::string recordPathText(const Subtree& subtree, const UuidBytes& uuid);
}

int main(int argc, char** argv) {
    try {
        cxxopts::Options options("anx", "The local data subtree: registration and checks of files");
        options.add_options()
            ("command", "Command", cxxopts::value<std::string>())
            ("args", "Arguments", cxxopts::value<std::vector<std::string>>()->default_value(""))
            ("d,dir", "A directory inside the subtree", cxxopts::value<std::string>()->default_value("."))
            ("ceiling", "The highest directory to look for subtrees in", cxxopts::value<std::string>())
            ("full", "Full checks (hashes)", cxxopts::value<bool>()->default_value("false"))
            ("t,tag", "A tag T=V (for find: T or T=V)", cxxopts::value<std::vector<std::string>>())
            ("prefix", "find: a directory", cxxopts::value<std::string>())
            ("removed", "find: with removed records", cxxopts::value<bool>()->default_value("false"))
            ("r,recursive", "ls: with the subdirectories", cxxopts::value<bool>()->default_value("false"))
            ("ref", "ls: a reference subtree (a directory inside it)", cxxopts::value<std::vector<std::string>>())
            ("u,unknown", "ls: only unknown (and directories without registered files)", cxxopts::value<bool>()->default_value("false"))
            ("s,similar", "ls: only moved?, copy, deleted_copy", cxxopts::value<bool>()->default_value("false"))
            ("g,registered", "ls: only registered", cxxopts::value<bool>()->default_value("false"))
            ("m,missing", "ls: only missing", cxxopts::value<bool>()->default_value("false"))
            ("n,non-register", "ls: only description, derived, foreign, remains", cxxopts::value<bool>()->default_value("false"))
            ("o,other", "ls: only other directories, nested subtrees, symlinks, unreadable", cxxopts::value<bool>()->default_value("false"))
            ("pattern", "add: a template of the files", cxxopts::value<std::string>())
            ("dry-run", "add --pattern: only list the files", cxxopts::value<bool>()->default_value("false"))
            ("local", "rules: without inherited rules", cxxopts::value<bool>()->default_value("false"))
            ("scope", "rule-add: match or container", cxxopts::value<std::string>()->default_value("match"))
            ("kind", "rule-add: description, derived, foreign or remains", cxxopts::value<std::string>()->default_value("foreign"))
            ("priority", "rule-add: the greater wins", cxxopts::value<long long>()->default_value("0"))
            ("h,help", "Help");
        options.parse_positional({"command", "args"});
        const cxxopts::ParseResult values = options.parse(argc, argv);
        if (values.count("help") || !values.count("command")) {
            printf("%s", USAGE);
            return values.count("help") ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        const std::string command = values["command"].as<std::string>();
        std::vector<std::string> args;
        for (const std::string& arg : values["args"].as<std::vector<std::string>>()) {
            if (!arg.empty()) { args.push_back(arg); }
        }
        const fs::path directory = values["dir"].as<std::string>();
        const bool full = values["full"].as<bool>();
        const std::vector<std::string> tagTexts = values.count("tag") ?
            values["tag"].as<std::vector<std::string>>() : std::vector<std::string>();
        const bool recursive = values["recursive"].as<bool>();
        const std::vector<std::string> refTexts = values.count("ref") ?
            values["ref"].as<std::vector<std::string>>() : std::vector<std::string>();
        const std::string pattern = values.count("pattern") ? values["pattern"].as<std::string>() : "";
        const bool dryRun = values["dry-run"].as<bool>();

                if (values.count("ceiling")) { Subtree::setSearchCeiling(values["ceiling"].as<std::string>()); }

        std::unique_ptr<Subtree> subtree;
        if (command == "init") {
            const fs::path root = args.empty() ? directory : fs::path(args[0]);
            if (!Subtree::create(root, subtree)) { return EXIT_FAILURE; }
            printf("subtree %s created in %s\n", subtree->subtreeUuid().c_str(), subtree->root().c_str());
            return EXIT_SUCCESS;
        }
        if (!openSubtree(directory, subtree)) { return EXIT_FAILURE; }
        printf("subtree %s: %s\n", subtree->subtreeUuid().c_str(), subtree->root().c_str());
        const Depth depth = full ? Depth::full : Depth::quick;

        if (command == "ls" && args.size() <= 1) {
            std::string path;
            if (!subtreePath(*subtree, args.empty() ? directory.string() : args[0], path)) { return EXIT_FAILURE; }
            std::vector<std::unique_ptr<Subtree>> opened(refTexts.size());
            std::vector<const Subtree*> references;
            for (std::size_t refI = 0; refI < refTexts.size(); refI++) {
                if (!openSubtree(refTexts[refI], opened[refI])) { return EXIT_FAILURE; }
                references.push_back(opened[refI].get());
            }
            Listing listing;
            if (!subtree->list(path, recursive, depth, references, {}, listing)) { return EXIT_FAILURE; }
            ListFilter filter;
            filter.unknown = values["unknown"].as<bool>();
            filter.similar = values["similar"].as<bool>();
            filter.registered = values["registered"].as<bool>();
            filter.missing = values["missing"].as<bool>();
            filter.nonRegister = values["non-register"].as<bool>();
            filter.other = values["other"].as<bool>();
            printListing(*subtree, listing, filter);
            return EXIT_SUCCESS;
        }
        if (command == "add") {
            std::vector<Tag> tags;
            for (const std::string& text : tagTexts) {
                Tag tag;
                if (!parseTag(text, tag) || tag.value.empty()) {
                    printf("ERROR: a tag must be T=V: '%s'\n", text.c_str());
                    return EXIT_FAILURE;
                }
                tags.push_back(tag);
            }
            if (!pattern.empty()) {
                std::string path;
                if (args.size() > 1 || !subtreePath(*subtree, args.empty() ? directory.string() : args[0], path)) {
                    printf("ERROR: add --pattern takes one DIR at most\n");
                    return EXIT_FAILURE;
                }
                std::vector<std::string> paths;
                std::vector<UuidBytes> uuids;
                if (!subtree->addMatching(path, pattern, tags, dryRun, paths, uuids)) { return EXIT_FAILURE; }
                for (std::size_t fileI = 0; fileI < paths.size(); fileI++) {
                    if (dryRun) {
                        printf("would add\t%s\n", paths[fileI].c_str());
                    } else {
                        printf("added %s %s\n", uuidText(uuids[fileI]).c_str(), paths[fileI].c_str());
                    }
                }
                printf("%zu file(s)%s\n", paths.size(), dryRun ? " (dry run)" : "");
                return EXIT_SUCCESS;
            }
            std::vector<Location> files;
            for (const std::string& arg : args) {
                std::string path;
                if (!subtreePath(*subtree, arg, path)) { return EXIT_FAILURE; }
                files.push_back({std::nullopt, path});
            }
            std::vector<UuidBytes> uuids;
            if (files.empty() || !subtree->add(files, tags, uuids)) {
                printf("ERROR: nothing is registered\n");
                return EXIT_FAILURE;
            }
            for (std::size_t fileI = 0; fileI < uuids.size(); fileI++) {
                printf("added %s %s\n", uuidText(uuids[fileI]).c_str(), files[fileI].path.c_str());
            }
            return EXIT_SUCCESS;
        }
        if (command == "rm" && args.size() == 1) {
            UuidBytes uuid{};
            if (parseUuidText(args[0], uuid)) { return subtree->removeFile(uuid) ? EXIT_SUCCESS : EXIT_FAILURE; }
            std::string path;
            Classification classification;
            if (!subtreePath(*subtree, args[0], path) || !subtree->classify(path, classification)) {
                return EXIT_FAILURE;
            }
            if (classification.uuid) {
                return subtree->removeFile(*classification.uuid) ? EXIT_SUCCESS : EXIT_FAILURE;
            }
            if (!subtree->discardFile(path, uuid)) { return EXIT_FAILURE; }
            printf("removed %s, the deleted record %s\n", path.c_str(), uuidText(uuid).c_str());
            return EXIT_SUCCESS;
        }
        if (command == "find") {
            Filter filter;
            if (values.count("prefix")) {
                std::string prefix;
                if (!subtreePath(*subtree, values["prefix"].as<std::string>(), prefix)) { return EXIT_FAILURE; }
                filter.pathPrefix = prefix;
            }
            for (const std::string& text : tagTexts) {
                Tag tag;
                if (!parseTag(text, tag)) {
                    printf("ERROR: invalid tag '%s'\n", text.c_str());
                    return EXIT_FAILURE;
                }
                filter.tags.push_back(tag);
            }
            filter.includeRemoved = values["removed"].as<bool>();
            std::vector<Record> records;
            if (!subtree->find(filter, records)) { return EXIT_FAILURE; }
            for (const Record& record : records) { printRecord(record); }
            printf("%zu record(s)\n", records.size());
            return EXIT_SUCCESS;
        }
        if (command == "rules") {
            std::vector<EffectiveRule> rules;
            if (!subtree->ruleList(!values["local"].as<bool>(), rules)) { return EXIT_FAILURE; }
            for (const EffectiveRule& rule : rules) { printRule(rule); }
            return EXIT_SUCCESS;
        }
        if (command == "rule-add" && args.size() == 1) {
            Rule rule;
            rule.subpathTemplate = args[0];
            if (!parseRuleScope(values["scope"].as<std::string>(), rule.scope) ||
                    !parseRuleKind(values["kind"].as<std::string>(), rule.kind)) { return EXIT_FAILURE; }
            rule.priority = values["priority"].as<long long>();
            std::int64_t id = 0;
            if (!subtree->ruleAdd(rule, id)) { return EXIT_FAILURE; }
            printf("rule %lld added\n", static_cast<long long>(id));
            return EXIT_SUCCESS;
        }
        if (command == "rule-rm" && args.size() == 1) {
            return subtree->ruleRemove(std::stoll(args[0])) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "original" && args.size() == 1) {
            std::vector<Original> originals;
            if (!subtree->findOriginal(args[0], originals)) { return EXIT_FAILURE; }
            for (const Original& original : originals) {
                printf("%s\t", original.subtreeRoot.c_str());
                printRecord(original.record);
            }
            printf("%zu original(s)\n", originals.size());
            return EXIT_SUCCESS;
        }
        if (command == "pending" || command == "recover") {
            std::vector<Operation> operations;
            const bool ok = command == "pending" ? subtree->pendingOperations(operations) : subtree->recover(operations);
            if (!ok) { return EXIT_FAILURE; }
            for (const Operation& operation : operations) {
                printf("%lld\t%s\t%s\t%s -> %s\n", static_cast<long long>(operation.id), operation.kind.c_str(),
                    operation.uuid ? uuidText(*operation.uuid).c_str() : "-",
                    operation.pathFrom ? operation.pathFrom->c_str() : "-",
                    operation.pathTo ? operation.pathTo->c_str() : "-");
            }
            printf("%zu operation(s)\n", operations.size());
            return EXIT_SUCCESS;
        }

        // commands on one record ---------------------------------------------------------------------------------------
        UuidBytes uuid{};
        if (args.empty() || !recordUuid(*subtree, args[0], uuid)) {
            printf("ERROR: '%s' needs a registered PATH or UUID\n%s", command.c_str(), USAGE);
            return EXIT_FAILURE;
        }
        if (command == "verify") {
            FileState state = FileState::ok;
            if (!subtree->verify(uuid, depth, state)) { return EXIT_FAILURE; }
            printf("%s\t%s\n", fileStateText(state), recordPathText(*subtree, uuid).c_str());
            return state == FileState::ok ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "info") {
            std::optional<Record> record;
            std::vector<Tag> tags;
            std::vector<HistoryEntry> history;
            if (!subtree->get(uuid, record) || !record || !subtree->tagList(uuid, tags) ||
                    !subtree->history(uuid, history)) {
                return EXIT_FAILURE;
            }
            printRecord(*record);
            for (const Tag& tag : tags) { printf("tag\t%s=%s\n", tag.type.c_str(), tag.value.c_str()); }
            for (const HistoryEntry& entry : history) {
                printf("history\t%lld\top %s\t%s\t", static_cast<long long>(entry.at),
                    entry.opId ? std::to_string(*entry.opId).c_str() : "-", entry.action.c_str());
                if (entry.record) {
                    printf("%s%s\n", entry.record->location.path.c_str(),
                        entry.record->removed ? (std::string(" ") + removedText(*entry.record->removed)).c_str() : "");
                } else if (entry.tag) {
                    printf("tag %s=%s\n", entry.tag->type.c_str(), entry.tag->value.c_str());
                }
            }
            return EXIT_SUCCESS;
        }
        if ((command == "tag" || command == "untag") && args.size() == 2) {
            Tag tag;
            if (!parseTag(args[1], tag)) {
                printf("ERROR: invalid tag '%s'\n", args[1].c_str());
                return EXIT_FAILURE;
            }
            const bool ok = command == "tag" ? subtree->tagAdd(uuid, tag) : subtree->tagRemove(uuid, tag);
            return ok ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "touch") {
            return subtree->touch(uuid) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "replace") {
            UuidBytes replacement{};
            if (!subtree->replace(uuid, replacement)) { return EXIT_FAILURE; }
            printf("replaced by %s\n", uuidText(replacement).c_str());
            return EXIT_SUCCESS;
        }
        if (command == "mark" && args.size() == 2) {
            Removed removed = Removed::deleted;
            if (!parseRemoved(args[1], removed)) { return EXIT_FAILURE; }
            return subtree->markRemoved(uuid, removed) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "relocate" && args.size() == 2) {
            std::string path;
            if (!subtreePath(*subtree, args[1], path)) { return EXIT_FAILURE; }
            return subtree->relocate(uuid, {std::nullopt, path}) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "mv" && args.size() == 2) {
            std::string path;
            if (!subtreePath(*subtree, args[1], path)) { return EXIT_FAILURE; }
            return subtree->moveFile(uuid, path) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (command == "transfer" && args.size() == 2) {
            const fs::path target = fs::absolute(args[1]).lexically_normal();
            std::unique_ptr<Subtree> destination;
            std::string path;
            if (!openSubtree(target.parent_path(), destination) || !subtreePath(*destination, args[1], path)) {
                return EXIT_FAILURE;
            }
            return subtree->transferFile(uuid, *destination, path) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        printf("ERROR: unknown command or arguments: %s\n%s", command.c_str(), USAGE);
        return EXIT_FAILURE;
    } catch (const std::exception& exception) {
        printf("ERROR: %s\n%s", exception.what(), USAGE);
        return EXIT_FAILURE;
    }
}

namespace {

bool openSubtree(const fs::path& directory, std::unique_ptr<Subtree>& subtree) {
    std::optional<fs::path> root;
    if (!Subtree::locate(directory, root)) { return false; }
    if (!root) {
        printf("[openSubtree()] ERROR: no subtree (%s) above %s\n", DATA_ANNEX_DB_FILENAME, directory.c_str());
        return false;
    }
    return Subtree::open(*root, subtree);
}

// the last component is not resolved: a symlink stays itself
bool subtreePath(const Subtree& subtree, const std::string& argument, std::string& path) {
    const fs::path absolute = fs::absolute(argument).lexically_normal();
    std::error_code error;
    fs::path parent = fs::weakly_canonical(absolute.parent_path(), error);
    if (error) {
        printf("[subtreePath()] ERROR: %s: %s\n", argument.c_str(), error.message().c_str());
        return false;
    }
    const fs::path full = absolute.filename().empty() ? parent : parent / absolute.filename();
    const fs::path relative = full.lexically_relative(subtree.root());
    if (relative.empty() || *relative.begin() == "..") {
        printf("[subtreePath()] ERROR: %s is outside the subtree %s\n", argument.c_str(), subtree.root().c_str());
        return false;
    }
    path = relative == "." ? "" : relative.string();
    return true;
}

bool recordUuid(const Subtree& subtree, const std::string& argument, UuidBytes& uuid) {
    if (parseUuidText(argument, uuid)) { return true; }
    std::string path;
    Classification classification;
    if (!subtreePath(subtree, argument, path) || !subtree.classify(path, classification)) { return false; }
    if (!classification.uuid) {
        printf("[recordUuid()] ERROR: %s is not registered (%s)\n", path.c_str(), pathClassText(classification.pathClass));
        return false;
    }
    uuid = *classification.uuid;
    return true;
}

bool parseTag(const std::string& text, Tag& tag) {
    const std::size_t equal = text.find('=');
    tag.type = text.substr(0, equal);
    tag.value = equal == std::string::npos ? "" : text.substr(equal + 1);
    return !tag.type.empty();
}



void printRecord(const Record& record) {
    printf("%s\t%s%s\t%llu\t%s\t%s\n", uuidText(record.uuid).c_str(),
        record.location.volumeUuid ? (*record.location.volumeUuid + ":").c_str() : "", record.location.path.c_str(),
        static_cast<unsigned long long>(record.size), blake3Text(record.hash).substr(0, 16).c_str(),
        record.removed ? removedText(*record.removed) : "active");
}

// paths are from the subtree root; a directory ends with "/"; the summary counts the shown lines
void printListing(const Subtree& subtree, const Listing& listing, const ListFilter& filter) {
    std::map<std::string, std::size_t> counts;
    for (const ListEntry& entry : listing.entries) {
        std::string kind = entry.likeness != Likeness::none ? likenessText(entry.likeness) :
            pathClassText(entry.pathClass);
        bool emptyDirectory = false;
        if (entry.directory && entry.pathClass == PathClass::unknown) {
            kind = "dir";
            emptyDirectory = !directoryHasRecords(subtree, entry.path);
        }
        if (!listGroupShown(filter, kind, emptyDirectory)) { continue; }
        counts[kind]++;
        printf("%s\t%s%s", kind.c_str(), entry.path.c_str(), entry.directory ? "/" : "");
        if (entry.state) { printf("\t%s", fileStateText(*entry.state)); }
        if (entry.likePath) {
            printf("\tlike %s", entry.likePath->c_str());
            if (entry.likeRoot != subtree.root()) { printf(" in %s", entry.likeRoot.c_str()); }
        }
        if (entry.uuid) { printf("\t%s", uuidText(*entry.uuid).c_str()); }
        if (entry.rule) { printf("\t%s", ruleText(*entry.rule).c_str()); }
        printf("\n");
    }
    if (listGroupShown(filter, "missing", false)) {
        for (const UuidBytes& uuid : listing.missing) {
            counts["missing"]++;
            printf("missing\t%s\t%s", recordPathText(subtree, uuid).c_str(), uuidText(uuid).c_str());
            for (const MoveCandidates& move : listing.moves) {
                if (move.uuid != uuid) { continue; }
                std::string paths;
                for (const std::string& path : move.paths) { paths += (paths.empty() ? "" : ", ") + path; }
                printf("\t%s %s", move.paths.size() > 1 ? "candidates" : "candidate", paths.c_str());
            }
            printf("\n");
        }
    }
    if (listGroupShown(filter, "unreadable", false)) {
        for (const std::string& path : listing.unreadable) {
            counts["unreadable"]++;
            printf("unreadable\t%s\n", path.c_str());
        }
    }
    std::string summary;
    for (const auto& [kind, count] : counts) {
        summary += (summary.empty() ? "" : ", ") + kind + " " + std::to_string(count);
    }
    printf("---\n%s%s\n", summary.empty() ? "empty" : summary.c_str(), listing.complete ? "" : " (interrupted)");
}

// a plain directory without registered files goes with unknown, otherwise with other
bool listGroupShown(const ListFilter& filter, const std::string& kind, bool emptyDirectory) {
    if (!filter.unknown && !filter.similar && !filter.registered && !filter.missing && !filter.nonRegister &&
            !filter.other) {
        return true;
    }
    if (kind == "unknown" || (kind == "dir" && emptyDirectory)) { return filter.unknown; }
    if (kind == "moved?" || kind == "copy" || kind == "deleted_copy") { return filter.similar; }
    if (kind == "registered") { return filter.registered; }
    if (kind == "missing") { return filter.missing; }
    if (kind == "description" || kind == "derived" || kind == "foreign" || kind == "remains") {
        return filter.nonRegister;
    }
    return filter.other;
}

// active records (vanished included) anywhere below the directory
bool directoryHasRecords(const Subtree& subtree, const std::string& path) {
    Filter recordFilter;
    recordFilter.pathPrefix = path;
    std::vector<Record> records;
    if (!subtree.find(recordFilter, records)) { return true; }
    return !records.empty();
}

// a template longer than its column moves the next columns to a new line
void printRule(const EffectiveRule& rule) {
    const std::string& subpathTemplate = rule.rule.subpathTemplate;
    printf("%*lld %s", RULES_ID_WIDTH, static_cast<long long>(rule.rule.id), subpathTemplate.c_str());
    const int templateLength = static_cast<int>(subpathTemplate.size());
    if (templateLength >= RULES_TEMPLATE_WIDTH) {
        printf("\n%*s", RULES_ID_WIDTH + 1 + RULES_TEMPLATE_WIDTH, "");
    } else {
        printf("%*s", RULES_TEMPLATE_WIDTH - templateLength, "");
    }
    printf("%-*s%-*s%*lld   %s\n", RULES_SCOPE_WIDTH, ruleScopeText(rule.rule.scope), RULES_KIND_WIDTH,
        ruleKindText(rule.rule.kind), RULES_PRIORITY_WIDTH, static_cast<long long>(rule.rule.priority),
        rule.inherited ? rule.origin.c_str() : "local");
}

std::string ruleText(const EffectiveRule& rule) {
    std::string text = "rule " + std::to_string(rule.rule.id) + " '" + rule.rule.subpathTemplate + "'";
    if (rule.inherited) { text += " from " + rule.origin.string(); }
    return text;
}

std::string recordPathText(const Subtree& subtree, const UuidBytes& uuid) {
    std::optional<Record> record;
    if (!subtree.get(uuid, record) || !record) { return "?"; }
    return record->location.path;
}





}  // namespace
