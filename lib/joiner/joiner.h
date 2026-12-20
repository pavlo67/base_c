#ifndef BASE_JOINER_H
#define BASE_JOINER_H

#include <any>
#include <cstdio>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using InterfaceKey = std::string;

// Interfaces are kept in the registration order; a key can be registered only once (until Clear()).
class Joiner {
public:
    template<typename... BaseTypes, typename T>
    [[nodiscard]] bool Set(const InterfaceKey& key, T value) {
        static_assert(std::is_pointer_v<T>,
                      "Joiner::Set requires a pointer");
        static_assert((std::is_base_of_v<BaseTypes, std::remove_pointer_t<T>> && ...),
                      "Joiner::Set base type must be a base of the pointer target");

        constexpr const char* onSet = "[Joiner.Set()]";
        if (key.empty()) {
            printf("%s ERROR: interface key is empty\n", onSet);
            return false;
        }
        if (!value) {
            printf("%s ERROR: interface %s is null\n", onSet, key.c_str());
            return false;
        }

        std::unique_lock lock(mutex_);
        if (findEntry(key)) {
            printf("%s ERROR: interface %s is already registered\n", onSet, key.c_str());
            return false;
        }
        joiner_entry_t entry{key, {}};
        entry.interfaces.emplace_back(value);
        (entry.interfaces.emplace_back(static_cast<BaseTypes*>(value)), ...);
        entries_.push_back(std::move(entry));
        return true;
    }

    template<typename T>
    T Get(const InterfaceKey& key) const {
        static_assert(std::is_pointer_v<T>,
                      "Joiner::Get requires a pointer");

        std::shared_lock lock(mutex_);
        const joiner_entry_t* entry = findEntry(key);
        if (!entry) {
            return nullptr;
        }
        return findInterface<T>(entry->interfaces);
    }

    template<typename T>
    [[nodiscard]] std::vector<T> GetAll() const {
        static_assert(std::is_pointer_v<T>,
                      "Joiner::GetAll requires a pointer");

        std::shared_lock lock(mutex_);
        std::vector<T> result;
        for (const auto& entry : entries_) {
            const auto interface = findInterface<T>(entry.interfaces);
            if (interface) {
                result.push_back(interface);
            }
        }
        return result;
    }

    template<typename T>
    [[nodiscard]] std::vector<std::pair<InterfaceKey, T>> GetAllNamed() const {
        static_assert(std::is_pointer_v<T>,
                      "Joiner::GetAllNamed requires a pointer");

        std::shared_lock lock(mutex_);
        std::vector<std::pair<InterfaceKey, T>> result;
        for (const auto& entry : entries_) {
            const auto interface = findInterface<T>(entry.interfaces);
            if (interface) {
                result.emplace_back(entry.key, interface);
            }
        }
        return result;
    }

    void Clear() {
        std::unique_lock lock(mutex_);
        entries_.clear();
    }

private:
    struct joiner_entry_t {
        InterfaceKey          key;
        std::vector<std::any> interfaces;
    };

    const joiner_entry_t* findEntry(const InterfaceKey& key) const {
        for (const auto& entry : entries_) {
            if (entry.key == key) {
                return &entry;
            }
        }
        return nullptr;
    }

    template<typename T>
    static T findInterface(const std::vector<std::any>& interfaces) {
        for (const auto& interface : interfaces) {
            const auto* ptr = std::any_cast<T>(&interface);
            if (ptr && *ptr) {
                return *ptr;
            }
        }
        return nullptr;
    }

    mutable std::shared_mutex     mutex_;
    std::vector<joiner_entry_t>   entries_;
};

#endif
