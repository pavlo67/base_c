// non_register rules of a subtree with the inherited ones: template matching and precedence.
//
// Template syntax: "*", "?", "[..]" within one path component, "**" — any number of components;
// without "/" it matches a component on any depth, with "/" — from the root of the subtree that holds the rule.
// Precedence: a nearer subtree wins (local rules first), then the greater priority, then the greater id.

#ifndef DATA_ANNEX_SUBTREE_RULES_H
#define DATA_ANNEX_SUBTREE_RULES_H

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "data-annex/subtree.h"

namespace annex {

struct compiled_rule_t {
    EffectiveRule            effective;
    int                      level = 0;     // 0 = local, 1 = the parent subtree...
    bool                     anchored = false;
    std::vector<std::string> components;    // the template split by "/"
};

class RuleSet {
public:
    bool load(const std::filesystem::path& root, SqliteDb& db);

    [[nodiscard]] const std::vector<compiled_rule_t>& rules() const { return rules_; }
    [[nodiscard]] bool hasContainerRules() const;

    // the best match-scope rule for a path (components from the subtree root)
    [[nodiscard]] const compiled_rule_t* bestMatchRule(const std::vector<std::string>& components) const;
    // the best container-scope rule of a directory (components from the subtree root) with these children
    [[nodiscard]] const compiled_rule_t* bestContainerRule(const std::vector<std::string>& directory,
        const std::vector<std::string>& children) const;

    static const compiled_rule_t* betterRule(const compiled_rule_t* a, const compiled_rule_t* b);

private:
    bool loadLevel(SqliteDb& db, const std::filesystem::path& origin, int level);
    std::vector<std::string> fullComponents(const compiled_rule_t& rule, const std::vector<std::string>& components,
        const std::string* child) const;

    std::vector<compiled_rule_t>          rules_;
    std::vector<std::vector<std::string>> prefixes_;  // per level: the subtree root relative to that origin
};

// "/a/b/" -> {"a", "b"}, anchored; validates the components
bool compileTemplate(std::string_view text, std::vector<std::string>& components, bool& anchored);
// the whole components match the template components ("**" — any number of them)
bool                     matchTemplateFull(const std::vector<std::string>& pattern,
                         const std::vector<std::string>& components);
// one template component ("*", "?", "[..]") against one path component
bool                     matchTemplateComponent(const std::string& pattern, const std::string& component);
std::vector<std::string> splitPath(std::string_view path);
std::string              joinPath(const std::vector<std::string>& components, std::size_t count);

}  // namespace annex

#endif // DATA_ANNEX_SUBTREE_RULES_H
