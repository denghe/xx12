#include "xx_lmdb.h"
#include <cerrno>
#ifdef _WIN32
#include <windows.h>
#endif

namespace xx {
namespace {

    inline std::string_view ValueView(MDB_val const& v) {
        return v.mv_size ? std::string_view(static_cast<char const*>(v.mv_data), v.mv_size) : std::string_view{};
    }

}

    char const* LMDBError(int code) {
        return mdb_strerror(code);
    }

    LMDB::~LMDB() {
        Close();
    }

    void LMDB::Close() {
        if (env) {
            mdb_env_close(env);
            env = nullptr;
        }
#ifdef _WIN32
        if (readGuard) CloseHandle(std::exchange(readGuard, nullptr));
#endif
    }

    // Return 0 on success.
    int32_t LMDB::Init(std::filesystem::path const& dir_) {
        return Init(dir_, LMDBOptions{});
    }

    int32_t LMDB::Init(std::filesystem::path const& path_, LMDBOptions const& opt_) {
        Close();
        auto u8s = path_.u8string();
        auto path = (const char*)u8s.c_str();
        if (r = mdb_env_create(&env); r != MDB_SUCCESS) return r;
        if (r = mdb_env_set_mapsize(env, opt_.mapSize); r != MDB_SUCCESS) { Close(); return r; }
        if (r = mdb_env_set_maxreaders(env, opt_.maxReaders); r != MDB_SUCCESS) { Close(); return r; }
        if (r = mdb_env_set_maxdbs(env, opt_.maxDbs); r != MDB_SUCCESS) { Close(); return r; }
        if (r = mdb_env_open(env, path, opt_.flags, opt_.mode); r != MDB_SUCCESS) { Close(); return r; }
        return r = MDB_SUCCESS;
    }

    int32_t LMDB::InitReadOnlyFile(std::filesystem::path const& file, LMDBReadLock lock, LMDBOptions options) {
        options.flags |= MDB_NOSUBDIR | MDB_RDONLY;
        options.flags &= ~MDB_NOLOCK;
        if (lock == LMDBReadLock::LockFile) return Init(file, options);
        options.flags |= MDB_NOLOCK;
        if (lock == LMDBReadLock::CallerManaged) return Init(file, options);

        Close();
#ifdef _WIN32
        // Acquire the share restriction before LMDB reads either metadata page.
        HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return r = GetLastError();
        auto release = MakeScopeGuard([&] { CloseHandle(handle); });
        LARGE_INTEGER length{};
        if (!GetFileSizeEx(handle, &length)) return r = GetLastError();
        if (length.QuadPart < 1024) return r = ERROR_HANDLE_EOF;
        if (Init(file, options)) return r;
        // Reject a truncated snapshot before any cursor can follow a missing page.
        MDB_envinfo info{};
        MDB_stat stat{};
        if (Info(info) || Stat(stat)) { Close(); return r; }
        if (!stat.ms_psize || info.me_last_pgno >= uint64_t(length.QuadPart) / stat.ms_psize) {
            Close();
            return r = ERROR_HANDLE_EOF;
        }
        readGuard = handle;
        release.Cancel();
        return r = MDB_SUCCESS;
#else
        return r = ENOTSUP;
#endif
    }

    int32_t LMDB::Info(MDB_envinfo& info) {
        return r = env ? mdb_env_info(env, &info) : EINVAL;
    }

    int32_t LMDB::Stat(MDB_stat& stat) {
        return r = env ? mdb_env_stat(env, &stat) : EINVAL;
    }

    // Return an empty view on error; check r == MDB_NOTFOUND to distinguish a missing key.
    std::string_view LMDB::Load(std::string_view k_) {
        LMDBTxn tx;
        if (tx.BeginReadOnly(*this) != MDB_SUCCESS) { r = tx.r; return {}; }
        MDB_dbi dbi{};
        if (tx.OpenDbi(dbi) != MDB_SUCCESS) { r = tx.r; return {}; }
        std::string_view value;
        if (tx.Get(dbi, k_, value) != MDB_SUCCESS) { r = tx.r; return {}; }
        r = MDB_SUCCESS;
        return value;
    }

    // Return 0 on success.
    int32_t LMDB::Save(std::string_view k_, std::string_view v_) {
        LMDBTxn tx;
        if (tx.Begin(*this) != MDB_SUCCESS) return r = tx.r;
        MDB_dbi dbi{};
        if (tx.OpenDbi(dbi) != MDB_SUCCESS) return r = tx.r;
        if (tx.Put(dbi, k_, v_) != MDB_SUCCESS) return r = tx.r;
        return r = tx.Commit();
    }

    LMDBTxn::~LMDBTxn() {
        Abort();
    }

    int32_t LMDBTxn::Begin(LMDB const& db, unsigned flags) {
        Abort();
        if (!db.env) return r = EINVAL;
        if (r = mdb_txn_begin(db.env, nullptr, flags, &txn); r != MDB_SUCCESS) txn = nullptr;
        return r;
    }

    int32_t LMDBTxn::Commit() {
        if (!txn) return r = EINVAL;
        auto t = txn;
        txn = nullptr;
        return r = mdb_txn_commit(t);
    }

    void LMDBTxn::Abort() {
        if (txn) {
            mdb_txn_abort(txn);
            txn = nullptr;
        }
    }

    uint64_t LMDBTxn::Id() const {
        return txn ? mdb_txn_id(txn) : 0;
    }

    int32_t LMDBTxn::OpenDbi(MDB_dbi& dbi, char const* name, unsigned flags) {
        if (!txn) return r = EINVAL;
        return r = mdb_dbi_open(txn, name, flags, &dbi);
    }

    int32_t LMDBTxn::DbiFlags(MDB_dbi dbi, unsigned& flags) {
        return r = txn ? mdb_dbi_flags(txn, dbi, &flags) : EINVAL;
    }

    int32_t LMDBTxn::Get(MDB_dbi dbi, std::string_view key, std::string_view& out) {
        if (!txn) {
            out = {};
            return r = EINVAL;
        }
        MDB_val k{ key.size(), const_cast<char*>(key.data()) }, v{};
        r = mdb_get(txn, dbi, &k, &v);
        out = r == MDB_SUCCESS ? ValueView(v) : std::string_view{};
        return r;
    }

    int32_t LMDBTxn::Put(MDB_dbi dbi, std::string_view key, std::string_view value, unsigned flags) {
        if (!txn) return r = EINVAL;
        MDB_val k{ key.size(), const_cast<char*>(key.data()) };
        MDB_val v{ value.size(), const_cast<char*>(value.data()) };
        return r = mdb_put(txn, dbi, &k, &v, flags);
    }

    int32_t LMDBTxn::Del(MDB_dbi dbi, std::string_view key) {
        if (!txn) return r = EINVAL;
        MDB_val k{ key.size(), const_cast<char*>(key.data()) };
        return r = mdb_del(txn, dbi, &k, nullptr);
    }

    int32_t LMDBTxn::Stat(MDB_dbi dbi, MDB_stat& stat) {
        if (!txn) return r = EINVAL;
        return r = mdb_stat(txn, dbi, &stat);
    }

    int32_t LMDBTxn::Drop(MDB_dbi dbi, bool deleteDb) {
        if (!txn) return r = EINVAL;
        return r = mdb_drop(txn, dbi, deleteDb ? 1 : 0);
    }

    int32_t LMDBTxn::OpenCursor(MDB_dbi dbi, LMDBCursor& cursor) {
        if (!txn) {
            cursor.Close();
            cursor.r = r = EINVAL;
            return r;
        }
        cursor.Close();
        r = mdb_cursor_open(txn, dbi, &cursor.cursor);
        cursor.r = r;
        return r;
    }

    LMDBCursor::~LMDBCursor() {
        Close();
    }

    void LMDBCursor::Close() {
        if (cursor) {
            mdb_cursor_close(cursor);
            cursor = nullptr;
        }
    }

    int32_t LMDBCursor::First(std::string_view& key, std::string_view& value) {
        key = {};
        value = {};
        return Get(MDB_FIRST, key, value);
    }

    int32_t LMDBCursor::Next(std::string_view& key, std::string_view& value) {
        return Get(MDB_NEXT, key, value);
    }

    int32_t LMDBCursor::Last(std::string_view& key, std::string_view& value) {
        key = {};
        value = {};
        return Get(MDB_LAST, key, value);
    }

    int32_t LMDBCursor::Get(MDB_cursor_op op, std::string_view& key, std::string_view& value) {
        if (!cursor) {
            key = {};
            value = {};
            return r = EINVAL;
        }
        MDB_val k{ key.size(), const_cast<char*>(key.data()) };
        MDB_val v{ value.size(), const_cast<char*>(value.data()) };
        r = mdb_cursor_get(cursor, &k, &v, op);
        if (r == MDB_SUCCESS) {
            key = ValueView(k);
            value = ValueView(v);
        } else {
            key = {};
            value = {};
        }
        return r;
    }

}
