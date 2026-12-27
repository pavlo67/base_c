// Subtree: non_register rules (CRUD, inheritance) and classify().

#include <cstdio>
#include <fnmatch.h>

#include "defines_base.h"
#include "lib/pathlib.h"
#include "data-annex/subtree_internal.h"
#include "data-annex/subtree_rules.h"

namespace fs = std::filesystem;

namespace annex {

static bool matchPrefix(const std::vector<std::string>& pattern, std::size_t patternI,
            const std::vector<std::string>& components, std::size_t componentI);
static bool matchFull(const std::vector<std::string>& pattern, std::size_t patternI,
            const std::vector<std::string>& components, std::size_t componentI);
static bool matchComponent(const std::string& pattern, const std::string& component);
static bool bindRule(SqliteStatement& statement, const Rule& rule);

// ------------------------------------------------------------------ rules CRUD

bool Subtree::ruleAdd(const Rule& rule, std::int64_t& id) {
    constexpr const char* context = "[Subtree.ruleAdd()]";
    std::vector<std::string> components;
    bool anchored = false;
    if (!compileTemplate(rule.subpathTemplate, components, anchored)) {
        printf("%s ERROR: invalid template '%s'\n", context, rule.subpathTemplate.c_str());
        return false;
    }
    if (!beginEdit("rule_add", nullptr, rule.subpathTemplate)) { return false; }
    SqliteStatement insert;
    const bool ok = db_.prepare("INSERT INTO non_register(subpath_template, scope, kind, priority)"
        " VALUES (?1, ?2, ?3, ?4)", insert) && bindRule(insert, rule) && insert.run();
    const std::int64_t inserted = db_.lastInsertRowid();
    insert.finalize();
    if (!endEdit(ok)) { return false; }
    id = inserted;
    return true;
}

bool Subtree::ruleUpdate(const Rule& rule) {
    constexpr const char* context = "[Subtree.ruleUpdate()]";
    std::vector<std::string> components;
    bool anchored = false;
    if (!compileTemplate(rule.subpathTemplate, components, anchored)) {
        printf("%s ERROR: invalid template '%s'\n", context, rule.subpathTemplate.c_str());
        return false;
    }
    if (!beginEdit("rule_update", nullptr, rule.subpathTemplate)) { return false; }
    SqliteStatement update;
    bool ok = db_.prepare("UPDATE non_register SET subpath_template = ?1, scope = ?2, kind = ?3, priority = ?4"
        " WHERE id = ?5", update) && bindRule(update, rule) && update.bindInt64(5, rule.id) && update.run();
    if (ok && db_.changes() != 1) {
        printf("%s ERROR: no rule %lld\n", context, static_cast<long long>(rule.id));
        ok = false;
    }
    update.finalize();
    return endEdit(ok);
}

bool Subtree::ruleRemove(std::int64_t id) {
    constexpr const char* context = "[Subtree.ruleRemove()]";
    if (!beginEdit("rule_remove", nullptr, std::to_string(id))) { return false; }
    SqliteStatement remove;
    bool ok = db_.prepare("DELETE FROM non_register WHERE id = ?1", remove) && remove.bindInt64(1, id) &&
        remove.run();
    if (ok && db_.changes() != 1) {
        printf("%s ERROR: no rule %lld\n", context, static_cast<long long>(id));
        ok = false;
    }
    remove.finalize();
    return endEdit(ok);
}

bool Subtree::ruleList(bool withInherited, std::vector<EffectiveRule>& rules) const {
    rules.clear();
    RuleSet ruleSet;
    if (!ruleSet.load(root_, db_)) { return false; }
    for (const compiled_rule_t& rule : ruleSet.rules()) {
        if (withInherited || rule.level == 0) { rules.push_back(rule.effective); }
    }
    return true;
}

// ------------------------------------------------------------------ classify

bool Subtree::classify(std::string_view path, Classification& classification) const {
    constexpr const char* context = "[Subtree.classify()]";
    classification = Classification{};
    const std::string text(path);
    if (!isCleanRelativePath(path)) {
        printf("%s ERROR: not a clean relative path: '%s'\n", context, text.c_str());
        return false;
    }
    if (isDatabaseName(text)) {                       // the service files of the subtree itself
        classification.pathClass = PathClass::description;
        return true;
    }

    // the way: symlinks and nested subtrees
    const std::vector<std::string> components = splitPath(text);
    fs::path current = root_;
    bool isDirectory = false;
    for (std::size_t componentI = 0; componentI < components.size(); componentI++) {
        current /= components[componentI];
        PathStat stat;
        if (!statPath(current, stat)) { return false; }
        if (stat.type == PathType::none) { break; }
        if (stat.type == PathType::symlink) {
            classification.pathClass = PathClass::symlink;
            return true;
        }
        if (stat.type != PathType::directory) { break; }
        PathStat db;
        if (!statPath(current / DATA_ANNEX_DB_FILENAME, db)) { return false; }
        if (db.type != PathType::none) {
            classification.pathClass = PathClass::nestedSubtree;
            return true;
        }
        isDirectory = componentI + 1 == components.size();
    }

    // registered files win over the rules
    SqliteStatement select;
    if (!db_.prepare("SELECT uuid FROM register WHERE volume_uuid IS NULL AND removed IS NULL AND path = ?1",
            select) || !select.bindText(1, text)) {
        return false;
    }
    bool row = false;
    if (!select.step(row)) { return false; }
    if (row) {
        UuidBytes uuid{};
        if (!select.columnBlob(0, uuid.data(), uuid.size())) { return false; }
        classification.pathClass = PathClass::registered;
        classification.uuid = uuid;
        return true;
    }
    select.finalize();

    RuleSet ruleSet;
    if (!ruleSet.load(root_, db_)) { return false; }
    const compiled_rule_t* best = ruleSet.bestMatchRule(components);
    if (ruleSet.hasContainerRules()) {
        // the directories from the subtree root (the boundary) down to the path (when it is a directory)
        const std::size_t last = isDirectory ? components.size() : components.size() - 1;
        for (std::size_t depth = 0; depth <= last; depth++) {
            const std::vector<std::string> directory(components.begin(), components.begin() + long(depth));
            std::vector<std::string> children;
            std::error_code error;
            const fs::path directoryPath = root_ / joinPath(directory, directory.size());
            for (const fs::directory_entry& entry : fs::directory_iterator(directoryPath, error)) {
                children.push_back(entry.path().filename().string());
            }
            best = RuleSet::betterRule(best, ruleSet.bestContainerRule(directory, children));
        }
    }
    if (!best) { return true; }
    classification.pathClass = pathClassOfRule(best->effective.rule.kind);
    classification.rule = best->effective;
    return true;
}

// ------------------------------------------------------------------ RuleSet

bool RuleSet::load(const fs::path& root, SqliteDb& db) {
    constexpr const char* context = "[RuleSet.load()]";
    rules_.clear();
    prefixes_.clear();
    prefixes_.push_back({});
    if (!loadLevel(db, root, 0)) { return false; }
    fs::path current = root;
    int level = 0;
    while (current.has_relative_path()) {
        std::optional<fs::path> parent;
        if (!Subtree::locate(current.parent_path(), parent)) { return false; }
        if (!parent) { break; }
        level++;
        prefixes_.push_back(splitPath(root.lexically_relative(*parent).string()));
        SqliteDb parentDb;
        if (!parentDb.open(*parent / DATA_ANNEX_DB_FILENAME, false) || !loadLevel(parentDb, *parent, level)) {
            printf("%s ERROR: cannot read the rules of %s\n", context, parent->c_str());
            return false;
        }
        current = *parent;
    }
    return true;
}

bool RuleSet::hasContainerRules() const {
    for (const compiled_rule_t& rule : rules_) {
        if (rule.effective.rule.scope == RuleScope::container) { return true; }
    }
    return false;
}

const compiled_rule_t* RuleSet::bestMatchRule(const std::vector<std::string>& components) const {
    const compiled_rule_t* best = nullptr;
    for (const compiled_rule_t& rule : rules_) {
        if (rule.effective.rule.scope != RuleScope::match) { continue; }
        bool matched = false;
        if (rule.anchored) {
            matched = matchPrefix(rule.components, 0, fullComponents(rule, components, nullptr), 0);
        } else {
            for (const std::string& component : components) {
                if (matchComponent(rule.components[0], component)) {
                    matched = true;
                    break;
                }
            }
        }
        if (matched) { best = betterRule(best, &rule); }
    }
    return best;
}

const compiled_rule_t* RuleSet::bestContainerRule(const std::vector<std::string>& directory,
        const std::vector<std::string>& children) const {
    const compiled_rule_t* best = nullptr;
    for (const compiled_rule_t& rule : rules_) {
        if (rule.effective.rule.scope != RuleScope::container) { continue; }
        for (const std::string& child : children) {
            const bool matched = rule.anchored ? matchFull(rule.components, 0,
                fullComponents(rule, directory, &child), 0) : matchComponent(rule.components[0], child);
            if (matched) {
                best = betterRule(best, &rule);
                break;
            }
        }
    }
    return best;
}

const compiled_rule_t* RuleSet::betterRule(const compiled_rule_t* a, const compiled_rule_t* b) {
    if (!a) { return b; }
    if (!b) { return a; }
    if (a->level != b->level) { return a->level < b->level ? a : b; }
    if (a->effective.rule.priority != b->effective.rule.priority) {
        return a->effective.rule.priority > b->effective.rule.priority ? a : b;
    }
    return a->effective.rule.id > b->effective.rule.id ? a : b;
}

bool RuleSet::loadLevel(SqliteDb& db, const fs::path& origin, int level) {
    constexpr const char* context = "[RuleSet.loadLevel()]";
    SqliteStatement select;
    if (!db.prepare("SELECT id, subpath_template, scope, kind, priority FROM non_register ORDER BY id", select)) {
        return false;
    }
    bool row = false;
    while (select.step(row) && row) {
        compiled_rule_t compiled;
        Rule& rule = compiled.effective.rule;
        rule.id = select.columnInt64(0);
        rule.subpathTemplate = select.columnText(1);
        if (!parseRuleScope(select.columnText(2), rule.scope) || !parseRuleKind(select.columnText(3), rule.kind)) {
            return false;
        }
        rule.priority = select.columnInt64(4);
        if (!compileTemplate(rule.subpathTemplate, compiled.components, compiled.anchored)) {
            printf("%s ERROR: %s: rule %lld has an invalid template '%s'\n", context, origin.c_str(),
                static_cast<long long>(rule.id), rule.subpathTemplate.c_str());
            return false;
        }
        compiled.effective.origin = origin;
        compiled.effective.inherited = level > 0;
        compiled.level = level;
        rules_.push_back(compiled);
    }
    return !row;
}

std::vector<std::string> RuleSet::fullComponents(const compiled_rule_t& rule,
        const std::vector<std::string>& components, const std::string* child) const {
    std::vector<std::string> full = prefixes_[std::size_t(rule.level)];
    full.insert(full.end(), components.begin(), components.end());
    if (child) { full.push_back(*child); }
    return full;
}

// ------------------------------------------------------------------ templates and paths

bool compileTemplate(std::string_view text, std::vector<std::string>& components, bool& anchored) {
    std::string_view rest = text;
    while (!rest.empty() && rest.back() == '/') { rest.remove_suffix(1); }
    anchored = rest.find('/') != std::string_view::npos;
    while (!rest.empty() && rest.front() == '/') { rest.remove_prefix(1); }
    components = splitPath(rest);
    if (components.empty()) { return false; }
    for (const std::string& component : components) {
        if (component.empty() || component == "." || component == "..") { return false; }
    }
    return true;
}

bool matchTemplateFull(const std::vector<std::string>& pattern, const std::vector<std::string>& components) {
    return matchFull(pattern, 0, components, 0);
}

bool matchTemplateComponent(const std::string& pattern, const std::string& component) {
    return matchComponent(pattern, component);
}

std::vector<std::string> splitPath(std::string_view path) {
    std::vector<std::string> components;
    if (path.empty()) { return components; }
    std::size_t start = 0;
    while (true) {
        const std::size_t end = path.find('/', start);
        components.emplace_back(path.substr(start, end == std::string_view::npos ? end : end - start));
        if (end == std::string_view::npos) { break; }
        start = end + 1;
    }
    return components;
}

std::string joinPath(const std::vector<std::string>& components, std::size_t count) {
    std::string path;
    for (std::size_t componentI = 0; componentI < count && componentI < components.size(); componentI++) {
        if (componentI > 0) { path += '/'; }
        path += components[componentI];
    }
    return path;
}

// ------------------------------------------------------------------ helpers

// the pattern matches some prefix of the components: a matched directory covers all its content
static bool matchPrefix(const std::vector<std::string>& pattern, std::size_t patternI,
        const std::vector<std::string>& components, std::size_t componentI) {
    if (patternI == pattern.size()) { return true; }
    if (pattern[patternI] == "**") {
        return matchPrefix(pattern, patternI + 1, components, componentI) ||
            (componentI < components.size() && matchPrefix(pattern, patternI, components, componentI + 1));
    }
    if (componentI == components.size()) { return false; }
    return matchComponent(pattern[patternI], components[componentI]) &&
        matchPrefix(pattern, patternI + 1, components, componentI + 1);
}

static bool matchFull(const std::vector<std::string>& pattern, std::size_t patternI,
        const std::vector<std::string>& components, std::size_t componentI) {
    if (patternI == pattern.size()) { return componentI == components.size(); }
    if (pattern[patternI] == "**") {
        return matchFull(pattern, patternI + 1, components, componentI) ||
            (componentI < components.size() && matchFull(pattern, patternI, components, componentI + 1));
    }
    if (componentI == components.size()) { return false; }
    return matchComponent(pattern[patternI], components[componentI]) &&
        matchFull(pattern, patternI + 1, components, componentI + 1);
}

static bool matchComponent(const std::string& pattern, const std::string& component) {
    if (pattern == "**") { return true; }
    return fnmatch(pattern.c_str(), component.c_str(), 0) == 0;
}

static bool bindRule(SqliteStatement& statement, const Rule& rule) {
    return statement.bindText(1, rule.subpathTemplate) && statement.bindText(2, ruleScopeText(rule.scope)) &&
        statement.bindText(3, ruleKindText(rule.kind)) && statement.bindInt64(4, rule.priority);
}


}  // namespace annex
