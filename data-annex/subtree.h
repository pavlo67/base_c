// Локальний рівень системи керування файлами: одне піддерево — одна data_structure.sqlite.
// C++20. Лише інтерфейс, на погодження.
//
// Домовленості:
//  * Шляхи — std::string із байтами точно як на диску; порівняння побайтове.
//  * Очікувані стани файлів повертаються значеннями; Error — лише для справжніх збоїв
//    (I/O, SQLite, порушення обмежень, невідомий uuid).
//  * Один об'єкт Subtree = одне з'єднання = один потік. Іншому потокові — свій Subtree.
//  * Символічні посилання не розгортаються: обхід у них не заходить і подає їх окремо.

#ifndef PAN_TILT_SUBTREE_H
#define PAN_TILT_SUBTREE_H

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace freg {

namespace fs = std::filesystem;

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

using Uuid = std::array<std::uint8_t, 16>;   // v7
using Hash = std::array<std::uint8_t, 32>;   // BLAKE3

// ------------------------------------------------------------------ дані

enum class Removed { deleted, missing, moved, replaced };
enum class Kind    { description, derived, foreign };
enum class Scope   { match, container };

struct Location {
    std::optional<std::string> volume_uuid;  // nullopt = internal
    std::string path;                        // від кореня піддерева або від кореня тому
};

struct Record {
    Uuid uuid{};
    Location location;
    std::uint64_t size = 0;
    std::int64_t mtime = 0;                  // нс
    Hash hash{};
    std::int64_t hash_at = 0;                // с
    std::optional<Removed> removed;          // nullopt = активний
};

struct Tag { std::string type, value; };

struct Rule {
    std::int64_t id = 0;                     // 0 = ще не в базі
    std::string subpath_template;
    Scope scope = Scope::match;
    Kind kind = Kind::foreign;
    std::int64_t priority = 0;
};

struct EffectiveRule {                       // з урахуванням успадкування
    Rule rule;
    fs::path origin;                         // корінь піддерева, де правило записане
    bool inherited = false;
};

// ------------------------------------------------------------------ результати перевірок

enum class PathClass { registered, description, derived, foreign, nested_subtree, symlink, unknown };

struct Classification {
    PathClass cls = PathClass::unknown;      // unknown = нове, підлягає інспекції
    std::optional<Uuid> uuid;                // для registered
    std::optional<EffectiveRule> rule;       // для description / derived / foreign
};

enum class Depth { quick, full };            // size + mtime | ще й хеш

enum class FileState {
    ok,
    touched,             // змінився лише mtime (хеш той самий)
    modified,            // змінився вміст
    suspect_corruption,  // size і mtime ті самі, хеш інший
    needs_full,          // quick: mtime інший, size той самий — вирішить лише хеш
    missing,
    volume_unavailable,  // external: том не під'єднано; це НЕ missing
};

struct Move { Uuid uuid{}; std::vector<std::string> candidates; };  // >1 кандидата — вирішує людина

struct ScanReport {
    std::vector<std::string> unknown;        // нові; кандидати на переїзд сюди не входять
    std::vector<Uuid> missing;               // без кандидатів на переїзд
    std::vector<Move> moves;
    std::vector<std::pair<Uuid, FileState>> changed;
    std::vector<std::string> nested;         // корені вкладених піддерев, усередину не заходимо
    std::vector<std::string> symlinks;
    std::vector<std::string> unreadable;     // немає прав, помилка читання
    bool complete = true;                    // false = перервано через Progress
};

struct Original { fs::path subtree_root; Record record; };          // record.removed показує вилучені

// Викликається періодично; false = перервати. files/bytes — скільки вже опрацьовано.
using Progress = std::function<bool(std::uint64_t files, std::uint64_t bytes)>;

// ------------------------------------------------------------------ операції та історія

enum class OpState { pending, done, aborted };

struct Operation {
    std::int64_t id = 0;
    std::string kind;
    OpState state = OpState::pending;
    std::int64_t started_at = 0;
    std::optional<std::int64_t> finished_at;
    std::optional<Uuid> uuid;
    std::optional<std::string> path_from, path_to, subtree_to, note;
};

struct HistoryEntry {
    std::int64_t at = 0;
    std::optional<std::int64_t> op_id;       // nullopt = правка в обхід бібліотеки
    std::string action;                      // insert, update, delete
    std::optional<Record> record;            // правка register (hash_at не журналюється, тут 0)
    std::optional<Tag> tag;                  // правка тега
};

struct Filter {                              // умови об'єднуються через AND
    std::optional<std::string> path_prefix;  // каталог
    std::optional<Hash> hash;
    std::vector<Tag> tags;                   // порожнє value = будь-яке значення цього типу
    bool include_removed = false;
};

// ------------------------------------------------------------------ піддерево

class Subtree {
public:
    // Якщо вище є піддерево, його записи для файлів під root переносяться сюди
    // зі збереженням uuid і тегів, а там стають moved.
    static Subtree create(const fs::path& root);

    // Незавершені операції не чіпає: див. pending() і recover().
    static Subtree open(const fs::path& root);

    // Найближче піддерево, якому належить path; nullopt = жодному.
    static std::optional<fs::path> locate(const fs::path& path);

    Subtree(Subtree&&) noexcept;
    Subtree& operator=(Subtree&&) noexcept;
    ~Subtree();

    const fs::path& root() const;
    std::string subtree_uuid() const;

    // Те саме перенесення записів, що й у create, але для готового піддерева,
    // яке поклали всередину іншого. Повертає кількість перенесених.
    std::size_t adopt_from_parent();

    std::vector<Operation> pending() const;
    std::vector<Operation> recover();        // завершує або скасовує; повертає, що з чим сталося

    // --- перевірки: нічого не змінюють, крім hash_at після успішної повної звірки
    Classification classify(std::string_view path) const;
    ScanReport scan(Depth depth = Depth::quick, const Progress& progress = {});
    FileState verify(const Uuid& uuid, Depth depth);
    std::vector<Original> find_original(const fs::path& file) const;

    // --- register
    std::vector<Uuid> add(std::span<const Location> files, std::span<const Tag> tags = {});
    std::optional<Record> get(const Uuid& uuid) const;
    std::vector<Record> find(const Filter& filter) const;
    std::optional<fs::path> resolve(const Uuid& uuid) const;  // nullopt = том не під'єднано або removed
    void relocate(const Uuid& uuid, const Location& to);      // звіряє хеш; знімає missing
    void touch(const Uuid& uuid);                             // звіряє хеш; приймає новий mtime
    Uuid replace(const Uuid& uuid);                           // новий запис із тегами старого
    void mark_removed(const Uuid& uuid, Removed kind);        // лише запис, не файл

    // --- дії над файлами (намір у operations -> ФС -> фіксація); лише internal
    void move(const Uuid& uuid, std::string_view to);         // наявний файл не перезаписує
    void transfer(const Uuid& uuid, Subtree& dst, std::string_view to);
    void remove(const Uuid& uuid);                            // вилучає файл, ставить deleted

    // --- теги
    void tag_add(const Uuid& uuid, const Tag& tag);
    void tag_remove(const Uuid& uuid, const Tag& tag);
    std::vector<Tag> tag_list(const Uuid& uuid) const;

    // --- правила
    std::int64_t rule_add(const Rule& rule);
    void rule_update(const Rule& rule);                       // за rule.id
    void rule_remove(std::int64_t id);
    std::vector<EffectiveRule> rule_list(bool with_inherited = true) const;

    std::vector<HistoryEntry> history(const Uuid& uuid) const;

private:
    friend class Batch;
    struct Impl;
    explicit Subtree(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl_;
};

// Кілька правок як одна операція й одна транзакція. Без commit() — відкат.
// Дії над файлами всередині Batch заборонені: їхній намір має бути зафіксований до дії.
class Batch {
public:
    Batch(Subtree& subtree, std::string_view kind, std::string_view note = {});
    ~Batch();
    Batch(const Batch&) = delete;
    Batch& operator=(const Batch&) = delete;
    void commit();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace freg

#endif //PAN_TILT_SUBTREE_H