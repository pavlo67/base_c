-- data_structure.sqlite — локальний опис піддерева файлів. Версія схеми 1.
-- Потрібен SQLite >= 3.38 (STRICT, unixepoch).
--
-- Для КОЖНОГО з'єднання бібліотека виконує:
--     PRAGMA foreign_keys = ON;
-- Режим журналу SQLite — типовий DELETE (не WAL).
--
-- Час: mtime — наносекунди Unix; усе інше — секунди Unix.
-- UUID файлів — 16 байтів (v7), хеш — 32 байти (BLAKE3).

BEGIN;

------------------------------------------------------------------ meta

CREATE TABLE meta (
                      type   TEXT PRIMARY KEY,
                      value  TEXT NOT NULL
) STRICT, WITHOUT ROWID;
-- subtree_uuid    постійний ідентифікатор піддерева
-- volume_uuid     том, на якому піддерево бачили востаннє (оновлюється при відкритті)
-- schema_version
-- current_op      службове: id поточної операції, існує лише всередині транзакції

INSERT INTO meta VALUES ('schema_version', '1');

------------------------------------------------------------------ operations
-- Група правок, а для дій над файлами ще й намір:
-- pending пишеться ДО дії у ФС, done — разом зі змінами в register.

CREATE TABLE operations (
                            id           INTEGER PRIMARY KEY AUTOINCREMENT,
                            kind         TEXT NOT NULL,      -- add, move, transfer, remove, tag, rule ...
                            state        TEXT NOT NULL DEFAULT 'pending'
                                CHECK (state IN ('pending', 'done', 'aborted')),
                            started_at   INTEGER NOT NULL DEFAULT (unixepoch()),
                            finished_at  INTEGER,
    -- заповнюються лише для дій над файлом:
                            uuid         BLOB CHECK (uuid IS NULL OR length(uuid) = 16),
                            path_from    TEXT,
                            path_to      TEXT,
                            subtree_to   TEXT,               -- subtree_uuid призначення; NULL = це саме піддерево
                            note         TEXT
) STRICT;

CREATE INDEX operations_pending ON operations(id) WHERE state = 'pending';

------------------------------------------------------------------ register

CREATE TABLE register (
                          uuid         BLOB PRIMARY KEY CHECK (length(uuid) = 16),
                          volume_uuid  TEXT,               -- NULL = internal; інакше external
                          path         TEXT NOT NULL,      -- від кореня піддерева або від кореня тому; байти як на диску
                          size         INTEGER NOT NULL CHECK (size >= 0),
    mtime        INTEGER NOT NULL,
    hash         BLOB NOT NULL CHECK (length(hash) = 32),
    hash_at      INTEGER NOT NULL,
    removed      TEXT                -- NULL = активний
                 CHECK (removed IN ('deleted',     -- вилучено свідомо
                                    'missing',     -- зник невідомо куди
                                    'moved',       -- переїхав в інше піддерево (з тим самим uuid)
                                    'replaced')),  -- на його місці прийнято інший вміст
    CHECK (path <> '' AND path NOT GLOB '/*' AND path NOT GLOB '*/'
           AND path NOT GLOB '*//*'
           AND '/' || path || '/' NOT GLOB '*/../*'
           AND '/' || path || '/' NOT GLOB '*/./*')
) STRICT;

-- шлях унікальний лише серед активних
CREATE UNIQUE INDEX register_path
    ON register(path, coalesce(volume_uuid, '')) WHERE removed IS NULL;
-- не унікальні: дублікати дозволені
CREATE INDEX register_hash ON register(hash);
CREATE INDEX register_size ON register(size);

-- Вміст зареєстрованого файлу незмінний.
CREATE TRIGGER register_immutable
    BEFORE UPDATE ON register
    WHEN NEW.uuid <> OLD.uuid OR NEW.hash <> OLD.hash OR NEW.size <> OLD.size
BEGIN
    SELECT RAISE(ABORT, 'register: uuid, size and hash are immutable');
END;

------------------------------------------------------------------ tags

CREATE TABLE tags (
                      uuid   BLOB NOT NULL REFERENCES register(uuid),
                      type   TEXT NOT NULL,
                      value  TEXT NOT NULL DEFAULT '',
                      PRIMARY KEY (uuid, type, value)
) STRICT, WITHOUT ROWID;

CREATE INDEX tags_value ON tags(type, value);

------------------------------------------------------------------ non_register

CREATE TABLE non_register (
                              id                INTEGER PRIMARY KEY AUTOINCREMENT,
                              subpath_template  TEXT NOT NULL CHECK (subpath_template <> ''),
                              scope             TEXT NOT NULL DEFAULT 'match'
                                  CHECK (scope IN ('match',       -- те, що збіглося (каталог — з усім вмістом)
                                                   'container')), -- каталог, у якому є збіг, з усім вмістом
                              kind              TEXT NOT NULL
                                  CHECK (kind IN ('description', 'derived', 'foreign',
                                                  'remains')),   -- бекапи та інші залишки роботи: чуже, підчищається на розсуд
                              priority          INTEGER NOT NULL DEFAULT 0,     -- більший перемагає; за рівних — більший id
                              UNIQUE (subpath_template, scope)
) STRICT;
-- Синтаксис шаблону (збіг перевіряє бібліотека, не SQLite):
--   *  ?  [..]   у межах одного компонента шляху
--   **           будь-яка кількість компонентів
--   без "/"      збіг на будь-якій глибині; з "/" — від кореня піддерева
--
-- Приклад для кореня верхнього рівня:
--   ('.git',  'container', 'foreign')
--   ('.idea', 'match',     'foreign')

------------------------------------------------------------------ журнали
-- Рядок = повний стан запису ПІСЛЯ правки (для delete — останній стан).
-- Попередній стан — попередній рядок журналу для того самого запису.
-- op_id IS NULL = правка в обхід бібліотеки.

CREATE TABLE register_journal (
                                  id           INTEGER PRIMARY KEY AUTOINCREMENT,
                                  op_id        INTEGER REFERENCES operations(id),
                                  at           INTEGER NOT NULL DEFAULT (unixepoch()),
                                  action       TEXT NOT NULL CHECK (action IN ('insert', 'update', 'delete')),
    uuid         BLOB NOT NULL,
    volume_uuid  TEXT,
    path         TEXT NOT NULL,
    size         INTEGER NOT NULL,
    mtime        INTEGER NOT NULL,
    hash         BLOB NOT NULL,
    removed      TEXT
) STRICT;
CREATE INDEX register_journal_uuid ON register_journal(uuid, id);

CREATE TABLE tags_journal (
                              id      INTEGER PRIMARY KEY AUTOINCREMENT,
                              op_id   INTEGER REFERENCES operations(id),
                              at      INTEGER NOT NULL DEFAULT (unixepoch()),
                              action  TEXT NOT NULL CHECK (action IN ('insert', 'delete')),
    uuid    BLOB NOT NULL,
    type    TEXT NOT NULL,
    value   TEXT NOT NULL
) STRICT;
CREATE INDEX tags_journal_uuid ON tags_journal(uuid, id);

CREATE TABLE non_register_journal (
                                      id                INTEGER PRIMARY KEY AUTOINCREMENT,
                                      op_id             INTEGER REFERENCES operations(id),
                                      at                INTEGER NOT NULL DEFAULT (unixepoch()),
                                      action            TEXT NOT NULL CHECK (action IN ('insert', 'update', 'delete')),
    rule_id           INTEGER NOT NULL,
    subpath_template  TEXT NOT NULL,
    scope             TEXT NOT NULL,
    kind              TEXT NOT NULL,
    priority          INTEGER NOT NULL
) STRICT;

------------------------------------------------------------------ тригери журналів

CREATE TRIGGER register_ai AFTER INSERT ON register BEGIN
    INSERT INTO register_journal(op_id, action, uuid, volume_uuid, path, size, mtime, hash, removed)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'insert',
            NEW.uuid, NEW.volume_uuid, NEW.path, NEW.size, NEW.mtime, NEW.hash, NEW.removed);
END;

-- hash_at навмисно не журналюється: інакше кожна повна перевірка
-- додавала б рядок на кожен файл
CREATE TRIGGER register_au AFTER UPDATE OF volume_uuid, path, mtime, removed ON register BEGIN
    INSERT INTO register_journal(op_id, action, uuid, volume_uuid, path, size, mtime, hash, removed)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'update',
            NEW.uuid, NEW.volume_uuid, NEW.path, NEW.size, NEW.mtime, NEW.hash, NEW.removed);
END;

CREATE TRIGGER register_ad AFTER DELETE ON register BEGIN
    INSERT INTO register_journal(op_id, action, uuid, volume_uuid, path, size, mtime, hash, removed)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'delete',
            OLD.uuid, OLD.volume_uuid, OLD.path, OLD.size, OLD.mtime, OLD.hash, OLD.removed);
END;

CREATE TRIGGER tags_ai AFTER INSERT ON tags BEGIN
    INSERT INTO tags_journal(op_id, action, uuid, type, value)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'insert',
            NEW.uuid, NEW.type, NEW.value);
END;

-- зміна тега = delete + insert
CREATE TRIGGER tags_au AFTER UPDATE ON tags BEGIN
    INSERT INTO tags_journal(op_id, action, uuid, type, value)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'delete',
            OLD.uuid, OLD.type, OLD.value),
           ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'insert',
            NEW.uuid, NEW.type, NEW.value);
END;

CREATE TRIGGER tags_ad AFTER DELETE ON tags BEGIN
    INSERT INTO tags_journal(op_id, action, uuid, type, value)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'delete',
            OLD.uuid, OLD.type, OLD.value);
END;

CREATE TRIGGER non_register_ai AFTER INSERT ON non_register BEGIN
    INSERT INTO non_register_journal(op_id, action, rule_id, subpath_template, scope, kind, priority)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'insert',
            NEW.id, NEW.subpath_template, NEW.scope, NEW.kind, NEW.priority);
END;

CREATE TRIGGER non_register_au AFTER UPDATE ON non_register BEGIN
    INSERT INTO non_register_journal(op_id, action, rule_id, subpath_template, scope, kind, priority)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'update',
            NEW.id, NEW.subpath_template, NEW.scope, NEW.kind, NEW.priority);
END;

CREATE TRIGGER non_register_ad AFTER DELETE ON non_register BEGIN
    INSERT INTO non_register_journal(op_id, action, rule_id, subpath_template, scope, kind, priority)
    VALUES ((SELECT CAST(value AS INTEGER) FROM meta WHERE type = 'current_op'), 'delete',
            OLD.id, OLD.subpath_template, OLD.scope, OLD.kind, OLD.priority);
END;

COMMIT;