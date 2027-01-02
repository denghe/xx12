#include "database.h"

#include <windows.h>
#include "xx_lmdb.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using viewer::Direction;
using viewer::Page;
using viewer::ReadPage;

namespace {

void Require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void Check(int result) {
    if (result) throw std::runtime_error("Fixture LMDB error: " + std::to_string(result));
}

void Populate(const fs::path& file) {
    xx::LMDB env;
    xx::LMDBOptions options;
    options.flags = MDB_NOSUBDIR | MDB_NOLOCK;
    options.maxDbs = 2;
    Check(env.Init(file, options));
    xx::LMDBTxn txn;
    Check(txn.Begin(env));
    MDB_dbi main{}, dup{}, empty{};
    Check(txn.OpenDbi(main));
    Check(txn.OpenDbi(dup, "duplicates", MDB_CREATE | MDB_DUPSORT));
    Check(txn.OpenDbi(empty, "empty", MDB_CREATE));
    Check(txn.Put(main, std::string_view("\0key", 4), std::string_view("\0\xff", 2)));
    Check(txn.Put(main, "a", "</script>中文"));
    Check(txn.Put(main, "b", ""));
    Check(txn.Put(main, "c", std::string(100000, 'x')));
    for (int i = 0; i < 105; ++i) Check(txn.Put(dup, "key", std::to_string(1000 + i)));
    Check(txn.Commit());
}

void Reject(const fs::path& path) {
    try { ReadPage(path, {}, Direction::First); }
    catch (const std::wstring&) { return; }
    throw std::runtime_error("Expected a read error");
}

void TestReadLocks(const fs::path& file) {
    xx::LMDB db;
    Check(db.InitReadOnlyFile(file, xx::LMDBReadLock::DenyWriters));
    xx::LMDB moved(std::move(db));
    db = std::move(moved);
    moved.Close();
    xx::LMDBTxn tx;
    Require(tx.Begin(db) == EACCES, "read-only environment accepted a write transaction");
    Check(tx.BeginReadOnly(db));
    tx.Abort();
    HANDLE writer = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Require(writer == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION,
            "moved read guard did not block writes");
    db.Close();
    Require(!fs::exists(file.wstring() + L"-lock"), "unexpected lock file");
    Check(db.InitReadOnlyFile(file));
    Require(fs::exists(file.wstring() + L"-lock"), "default reader did not use LMDB locking");
}

void TestDirectory(const fs::path& dir) {
    fs::create_directory(dir);
    xx::LMDB db;
    Check(db.Init(dir));
    Check(db.Save("key", "original"));
    db.Close();
    const auto data = dir / "data.mdb";
    Require(SetFileAttributesW(data.c_str(), FILE_ATTRIBUTE_READONLY), "set directory data read-only");
    xx::LMDBOptions options;
    options.flags = MDB_RDONLY;
    Check(db.Init(dir, options));
    Require(db.Save("key", "changed") == EACCES, "read-only directory accepted a write");
    xx::LMDBTxn tx;
    Check(tx.BeginReadOnly(db));
    MDB_dbi main{};
    Check(tx.OpenDbi(main));
    std::string_view value;
    Check(tx.Get(main, "key", value));
    Require(value == "original", "directory read mismatch");
    tx.Abort();
    db.Close();
    Require(SetFileAttributesW(data.c_str(), FILE_ATTRIBUTE_NORMAL), "restore directory data");
    Check(db.Init(dir));
    Check(db.Save("key", "updated"));
}

void Test(const fs::path& root) {
    TestDirectory(root / "directory");
    const auto file = root / L"测试 db.MDB";
    Populate(file);
    const auto time = fs::last_write_time(file);
    Require(SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_READONLY), "set read-only");
    Page page = ReadPage(file, {}, Direction::First);
    Require(page.total == 6 && page.rows.size() == 6, "main record count");
    Require(page.rows[0].preview == std::string("\0\xff", 2), "binary value");
    Require(page.rows[1].preview == "</script>中文" && page.rows[2].size == 0, "text/empty value");
    Require(page.rows[3].size == 100000 && page.rows[3].preview.size() == Page::previewBytes, "large value");
    Require(page.rows[4].subdatabase && page.rows[5].subdatabase, "named databases");
    const auto json = viewer::PageJson(page);
    Require(!json.contains(L"</script>") && json.contains(L"006B6579") && json.contains(L"00FF"), "binary transport");
    page.database = "empty";
    Require(ReadPage(file, page, Direction::First).rows.empty(), "empty database");
    page.database = "duplicates";
    for (auto direction : {Direction::First, Direction::Next, Direction::Next, Direction::Previous, Direction::Previous}) {
        const auto expected = direction == Direction::First ? 0 : direction == Direction::Next ? page.offset + 50 : page.offset - 50;
        page = ReadPage(file, page, direction);
        Require(page.total == 105 && page.offset == expected && page.rows.size() == (expected == 100 ? 5 : 50), "page bounds");
        for (size_t i = 0; i < page.rows.size(); ++i)
            Require(page.rows[i].preview == std::to_string(1000 + expected + i), "duplicate ordering");
    }
    Require(fs::last_write_time(file) == time && !fs::exists(file.wstring() + L"-lock"), "file changed");
    SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
    TestReadLocks(file);
    {
        std::fstream writer(file, std::ios::in | std::ios::out | std::ios::binary);
        Require(writer.good(), "file still open");
        Reject(file);
    }
    fs::resize_file(file, 8192);
    Reject(file);
    Reject(root / "lock.mdb");
    Reject(root / "missing.mdb");
    Require(!fs::exists(root / "missing.mdb"), "missing file created");
    std::ofstream(root / "invalid.mdb", std::ios::binary) << std::string(16384, 'x');
    Reject(root / "invalid.mdb");
}

} // namespace

int main() {
    const auto root = fs::temp_directory_path() / ("mdbviewer-test-" + std::to_string(GetCurrentProcessId()));
    if (!fs::create_directory(root)) return 1;
    try { Test(root); }
    catch (const std::wstring& message) { std::wcerr << message << '\n'; return 1; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    fs::remove_all(root);
    std::cout << "mdbviewer database tests passed\n";
}
