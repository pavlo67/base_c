#ifndef BASE_CONFIG_H
#define BASE_CONFIG_H

#include "yaml-cpp/yaml.h"

#include <string>
#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// Returns filename in the current directory if it exists; otherwise the resolved $HOME/filename if it exists;
// otherwise filename (loading then reports the missing configuration).
std::string resolveConfigPath(const std::string& filename);

bool replaceYamlSectionScalar(const std::string& text, const std::string& section, const std::string& key,
    const std::string& value, std::string& updated, std::string& error);
bool updateYamlSectionScalarsFiles(const std::string& configPath, const std::string& examplePath,
    const std::string& section, const std::vector<std::pair<std::string, std::string>>& values, std::string& error);

struct ConfigScalarField {
    uint8_t id_ = 0;
    std::string section_;
    std::string name_;
    std::string value_;
};

bool rebuildConfigScalarIdsFile(const std::string& configPath, const std::string& idsPath,
    const std::vector<std::string>& includedSections, std::vector<ConfigScalarField>& fields, std::string& error);
bool findConfigScalarFieldById(const std::string& idsPath, uint8_t id, ConfigScalarField& field,
    std::string& error);

class Config {
public:
    Config() = default;
    explicit Config(const std::string& filePath);
    explicit Config(YAML::Node root);

    YAML::Node get(const std::string& name) const {
        return root_[name];
    }

    bool loadedOk() const {
        return loaded_;
    }

    bool save(const std::string& filePath) const;

private:
    YAML::Node root_;
    bool loaded_ = false;
};

// Publish immutable snapshots; readers retain their snapshot while loading a section.
using SharedConfig = std::atomic<std::shared_ptr<const Config>>;

#endif //BASE_CONFIG_H
