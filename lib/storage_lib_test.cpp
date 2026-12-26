#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include <gtest/gtest.h>

#include "defines_base.h"
#include "lib/hashlib.h"
#include "lib/pathlib.h"
#include "lib/sqlitelib.h"
#include "lib/strlib.h"
#include "lib/uuidlib.h"
#include "lib/volumelib.h"

namespace fs = std::filesystem;

// data on the disk (not in a tmpfs /tmp): the volume checks need a real volume
static fs::path testDirectory(const std::string& name) {
    const fs::path directory = fs::current_path() / TMP_DIRECTORY / "storage_lib_test" / name;
    fs::remove_all(directory);
    fs::create_directories(directory);
    return directory;
}

static void writeText(const fs::path& path, const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    output << text;
}

TEST(StorageLibTest, HexRoundTrip) {
    printf("[hex] encode, decode, reject\n");
    const std::uint8_t bytes[] = {0x00, 0x7f, 0xa5, 0xff};
    ASSERT_EQ(hexOfBytes(bytes, sizeof(bytes)), "007fa5ff");
    std::uint8_t back[4] = {};
    ASSERT_TRUE(bytesOfHex("007FA5ff", back, sizeof(back)));
    ASSERT_EQ(0, memcmp(bytes, back, sizeof(bytes)));
    ASSERT_FALSE(bytesOfHex("007fa5f", back, sizeof(back)));
    ASSERT_FALSE(bytesOfHex("007fa5fg", back, sizeof(back)));
}

TEST(StorageLibTest, CleanRelativePath) {
    printf("[path] clean relative paths\n");
    ASSERT_TRUE(isCleanRelativePath("a"));
    ASSERT_TRUE(isCleanRelativePath("a/b.c/..d/й"));
    ASSERT_FALSE(isCleanRelativePath(""));
    ASSERT_FALSE(isCleanRelativePath("/a"));
    ASSERT_FALSE(isCleanRelativePath("a/"));
    ASSERT_FALSE(isCleanRelativePath("a//b"));
    ASSERT_FALSE(isCleanRelativePath("a/./b"));
    ASSERT_FALSE(isCleanRelativePath("../a"));
    ASSERT_FALSE(isCleanRelativePath("a/.."));
    ASSERT_FALSE(isCleanRelativePath(std::string_view("a\0b", 3)));
}

TEST(StorageLibTest, UuidV7) {
    printf("[uuid] version, variant, order, text\n");
    UuidBytes previous{};
    std::set<std::string> texts;
    for (int i = 0; i < 1000; i++) {
        UuidBytes uuid{};
        ASSERT_TRUE(makeUuidV7(uuid));
        ASSERT_EQ(uuid[6] >> 4, 7) << "i=" << i;
        ASSERT_EQ(uuid[8] >> 6, 2) << "i=" << i;
        ASSERT_TRUE(i == 0 || memcmp(previous.data(), uuid.data(), 8) < 0) << "i=" << i;
        previous = uuid;
        const std::string text = uuidText(uuid);
        ASSERT_EQ(text.size(), 36u);
        UuidBytes parsed{};
        ASSERT_TRUE(parseUuidText(text, parsed));
        ASSERT_EQ(parsed, uuid);
        texts.insert(text);
    }
    ASSERT_EQ(texts.size(), 1000u);
}

TEST(StorageLibTest, Blake3) {
    printf("[blake3] known vector, file, interruption\n");
    Blake3Hash hash{};
    blake3Bytes("", 0, hash);
    ASSERT_EQ(blake3Text(hash), "af1349b9f5f9a1a6a0404dea36dcc9499bcb25c9adc112b7cc9a93cae41f3262");

    const fs::path directory = testDirectory("blake3");
    const fs::path file = directory / "data.bin";
    std::string content(3 << 20, 'x');
    for (std::size_t i = 0; i < content.size(); i += 4096) { content[i] = char(i / 4096); }
    writeText(file, content);
    Blake3Hash fileHash{};
    bool interrupted = true;
    ASSERT_TRUE(blake3File(file, {}, fileHash, interrupted));
    ASSERT_FALSE(interrupted);
    blake3Bytes(content.data(), content.size(), hash);
    ASSERT_EQ(fileHash, hash);
    Blake3Hash parsed{};
    ASSERT_TRUE(parseBlake3Text(blake3Text(hash), parsed));
    ASSERT_EQ(parsed, hash);

    int calls = 0;
    ASSERT_FALSE(blake3File(file, [&calls](std::uint64_t) { return ++calls < 2; }, fileHash, interrupted));
    ASSERT_TRUE(interrupted);
    ASSERT_EQ(calls, 2);

    printf("[blake3] a missing file fails\n");
    ASSERT_FALSE(blake3File(directory / "missing.bin", {}, fileHash, interrupted));
    ASSERT_FALSE(interrupted);
}

TEST(StorageLibTest, StatAndVolume) {
    printf("[stat] regular, directory, symlink, missing\n");
    const fs::path directory = testDirectory("stat");
    const fs::path file = directory / "a.txt";
    writeText(file, "12345");
    fs::create_symlink("a.txt", directory / "link");
    PathStat stat;
    ASSERT_TRUE(statPath(file, stat));
    ASSERT_EQ(stat.type, PathType::regular);
    ASSERT_EQ(stat.size, 5u);
    ASSERT_GT(stat.mtimeNs, 0);
    ASSERT_TRUE(statPath(directory, stat));
    ASSERT_EQ(stat.type, PathType::directory);
    ASSERT_TRUE(statPath(directory / "link", stat));
    ASSERT_EQ(stat.type, PathType::symlink);
    ASSERT_TRUE(statPath(directory / "missing", stat));
    ASSERT_EQ(stat.type, PathType::none);

    printf("[volume] %s\n", directory.c_str());
    VolumeInfo volume;
    ASSERT_TRUE(volumeOfPath(file, volume));
    printf("[volume] uuid %s mounted at %s\n", volume.uuid.c_str(), volume.mountRoot.c_str());
    ASSERT_FALSE(volume.uuid.empty());
    ASSERT_TRUE(isPathInside(file, volume.mountRoot) || volume.mountRoot == "/");
    fs::path mountRoot;
    bool found = false;
    ASSERT_TRUE(mountRootOfVolume(volume.uuid, mountRoot, found));
    ASSERT_TRUE(found);
    ASSERT_EQ(mountRoot, volume.mountRoot);
    ASSERT_TRUE(mountRootOfVolume("00000000-no-such-volume", mountRoot, found));
    ASSERT_FALSE(found);
}

TEST(StorageLibTest, Sqlite) {
    printf("[sqlite] create, insert, select, rollback, errors\n");
    const fs::path directory = testDirectory("sqlite");
    SqliteDb db;
    ASSERT_FALSE(db.open(directory / "missing.sqlite", false));
    ASSERT_TRUE(db.open(directory / "test.sqlite", true));
    ASSERT_TRUE(db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT NOT NULL, data BLOB) STRICT"));

    SqliteStatement insert;
    ASSERT_TRUE(db.prepare("INSERT INTO t(name, data) VALUES (?, ?)", insert));
    const std::uint8_t blob[3] = {1, 2, 3};
    ASSERT_TRUE(insert.bindText(1, std::string_view("a\0b", 3)));
    ASSERT_TRUE(insert.bindBlob(2, blob, sizeof(blob)));
    ASSERT_TRUE(insert.run());
    ASSERT_EQ(db.lastInsertRowid(), 1);
    ASSERT_TRUE(insert.reset());
    ASSERT_TRUE(insert.bindText(1, "second"));
    ASSERT_TRUE(insert.bindNull(2));
    ASSERT_TRUE(insert.run());

    printf("[sqlite] transaction rollback\n");
    ASSERT_TRUE(db.begin());
    ASSERT_TRUE(db.inTransaction());
    ASSERT_TRUE(insert.reset());
    ASSERT_TRUE(insert.bindText(1, "rolled back"));
    ASSERT_TRUE(insert.run());
    ASSERT_TRUE(db.rollback());
    ASSERT_FALSE(db.inTransaction());

    SqliteStatement select;
    ASSERT_TRUE(db.prepare("SELECT id, name, data FROM t ORDER BY id", select));
    bool row = false;
    ASSERT_TRUE(select.step(row));
    ASSERT_TRUE(row);
    ASSERT_EQ(select.columnInt64(0), 1);
    ASSERT_EQ(select.columnText(1), std::string("a\0b", 3));
    std::uint8_t back[3] = {};
    ASSERT_TRUE(select.columnBlob(2, back, sizeof(back)));
    ASSERT_EQ(0, memcmp(blob, back, sizeof(blob)));
    ASSERT_TRUE(select.step(row));
    ASSERT_TRUE(row);
    ASSERT_TRUE(select.columnIsNull(2));
    ASSERT_FALSE(select.columnBlob(2, back, sizeof(back)));
    ASSERT_TRUE(select.step(row));
    ASSERT_FALSE(row);

    printf("[sqlite] constraint and syntax errors are reported\n");
    ASSERT_TRUE(insert.reset());
    ASSERT_TRUE(insert.bindNull(1));
    ASSERT_FALSE(insert.run());
    ASSERT_FALSE(db.exec("SELEKT 1"));
    SqliteStatement bad;
    ASSERT_FALSE(db.prepare("SELECT nothing FROM t", bad));
}
