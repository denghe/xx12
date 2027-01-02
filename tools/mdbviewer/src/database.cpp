#include "database.h"

#include <windows.h>
#include "xx_lmdb.h"
#include <algorithm>
#include <string_view>

namespace viewer {
namespace {

void Check(int code) {
    if (code == MDB_SUCCESS) return;
    if (code == ERROR_SHARING_VIOLATION)
        throw std::wstring(L"文件正被其他程序写入，请关闭该程序后刷新。");
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND || code == ERROR_ACCESS_DENIED)
        throw std::wstring(L"无法打开文件，请检查路径和读取权限。");
    if (code == ERROR_HANDLE_EOF)
        throw std::wstring(L"文件为空或已被截断，缺少 LMDB 数据页。");
    if (code == MDB_INVALID || code == MDB_VERSION_MISMATCH)
        throw std::wstring(L"无法识别此 LMDB 文件。请检查文件格式和版本。");
    throw std::wstring(L"读取 LMDB 失败，错误码：") + std::to_wstring(code);
}

void AppendHex(std::wstring& out, std::string_view value) {
    constexpr wchar_t digits[] = L"0123456789ABCDEF";
    for (unsigned char c : value) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
}

} // namespace

Page ReadPage(const std::filesystem::path& file, const Page& current, Direction direction) {
    if (_wcsicmp(file.extension().c_str(), L".mdb") != 0)
        throw std::wstring(L"请选择扩展名为 .mdb 的 LMDB 数据文件。");
    if (_wcsicmp(file.filename().c_str(), L"lock.mdb") == 0)
        throw std::wstring(L"lock.mdb 是锁文件，请打开同一目录中的 data.mdb。");
    xx::LMDBOptions options;
    options.mapSize = 0; // Use the saved map size.
    options.maxDbs = Page::capacity;
    xx::LMDB env;
    Check(env.InitReadOnlyFile(file, xx::LMDBReadLock::DenyWriters, options));
    xx::LMDBTxn txn;
    Check(txn.BeginReadOnly(env));
    Page page;
    page.database = current.database;
    page.transaction = txn.Id();
    MDB_dbi db{};
    Check(txn.OpenDbi(db, page.database.empty() ? nullptr : page.database.c_str()));
    MDB_stat stat{};
    Check(txn.Stat(db, stat));
    page.total = stat.ms_entries;
    unsigned flags{};
    Check(txn.DbiFlags(db, flags));
    xx::LMDBCursor cursor;
    Check(txn.OpenCursor(db, cursor));
    const bool backwards = direction == Direction::Previous;
    const auto step = backwards ? MDB_PREV : MDB_NEXT;
    std::string_view key, value;
    int rc;
    if (direction == Direction::First) {
        rc = cursor.First(key, value);
    } else {
        if (current.transaction != page.transaction || current.total != page.total || current.rows.empty()
            || (backwards ? current.offset < Page::capacity : current.offset + current.rows.size() >= page.total))
            throw std::wstring(L"数据库内容已变化，请刷新后重新查看。");
        // Seek directly to the previous boundary, including the duplicate value
        // for DUPSORT (LMDB limits duplicate values to the maximum key size).
        const Row& edge = backwards ? current.rows.front() : current.rows.back();
        key = edge.key;
        value = edge.preview;
        Check(cursor.Get(flags & MDB_DUPSORT ? MDB_GET_BOTH : MDB_SET, key, value));
        page.offset = backwards ? current.offset - Page::capacity : current.offset + current.rows.size();
        rc = cursor.Get(step, key, value);
    }
    while (rc == MDB_SUCCESS && page.rows.size() < Page::capacity) {
        auto& row = page.rows.emplace_back();
        row.key = key;
        row.size = value.size();
        if (page.database.empty() && row.key.find('\0') == std::string::npos) {
            MDB_dbi child{};
            const int result = txn.OpenDbi(child, row.key.c_str());
            if (result != MDB_INCOMPATIBLE && result != MDB_NOTFOUND) Check(result);
            row.subdatabase = result == MDB_SUCCESS;
        }
        if (!row.subdatabase) row.preview = value.substr(0, Page::previewBytes);
        rc = cursor.Get(step, key, value);
    }
    if (rc != MDB_NOTFOUND) Check(rc);
    if (backwards) std::reverse(page.rows.begin(), page.rows.end());
    return page;
}

// Keep arbitrary binary data out of HTML and JavaScript source. Every string
// in this message is hex; the embedded page chooses text or hex for display.
std::wstring PageJson(const Page& page) {
    std::wstring out = L"{\"db\":\"";
    AppendHex(out, page.database);
    out += L"\",\"total\":" + std::to_wstring(page.total) + L",\"offset\":" + std::to_wstring(page.offset)
        + L",\"txn\":" + std::to_wstring(page.transaction) + L",\"rows\":[";
    for (const auto& row : page.rows) {
        if (&row != &page.rows.front()) out += L',';
        out += L"{\"key\":\"";
        AppendHex(out, row.key);
        out += L"\",\"value\":\"";
        AppendHex(out, row.preview);
        out += L"\",\"size\":" + std::to_wstring(row.size);
        if (row.subdatabase) out += L",\"sub\":true";
        out += L'}';
    }
    out += L"]}";
    return out;
}

} // namespace viewer
