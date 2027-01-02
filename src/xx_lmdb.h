#pragma once
#include "xx_includes.h"
#include <lmdb.h>

namespace xx {

    struct LMDBOptions {
        unsigned flags{};               // mdb_env_open flags: MDB_NOSUBDIR / MDB_RDONLY / MDB_NOLOCK ...
        size_t mapSize{ 1024 * 1024 * 8 };
        unsigned maxReaders{ 1 };
        unsigned maxDbs{ 1 };
        unsigned mode{ 0664 };
    };

    inline char const* LMDBError(int code) {
        return mdb_strerror(code);
    }

    template<class T>
    inline std::string_view LMDBView(T const& v) {
        return { reinterpret_cast<char const*>(&v), sizeof(T) };
    }

    struct LMDBCursor;

    struct LMDB {
        MDB_env* env{};
        int r{ MDB_SUCCESS };
        operator int() const{ return r; }

        LMDB() = default;
        LMDB(LMDB const&) = delete;
        LMDB& operator=(LMDB const&) = delete;

        ~LMDB();

        void Close();
        bool Ready() const { return env != nullptr; }

        // Return 0 on success.
        int32_t Init(std::filesystem::path const& dir_);
        // path_ is a directory by default, or the database file itself with MDB_NOSUBDIR.
        int32_t Init(std::filesystem::path const& path_, LMDBOptions const& opt_);

        XX_INLINE bool NotFound() const {
            return r == MDB_NOTFOUND;
        }

        // Return an empty view on error; check r == MDB_NOTFOUND to distinguish a missing key.
        std::string_view Load(std::string_view k_);

        // Return 0 on success.
        int32_t Save(std::string_view k_, std::string_view v_);
    };

    struct LMDBTxn {
        MDB_txn* txn{};
        int r{ MDB_SUCCESS };
        operator int() const{ return r; }

        LMDBTxn() = default;
        LMDBTxn(LMDBTxn const&) = delete;
        LMDBTxn& operator=(LMDBTxn const&) = delete;
        LMDBTxn(LMDBTxn&& o) noexcept : txn(std::exchange(o.txn, nullptr)), r(o.r) {}
        LMDBTxn& operator=(LMDBTxn&& o) noexcept {
            if (this != &o) {
                Abort();
                txn = std::exchange(o.txn, nullptr);
                r = o.r;
            }
            return *this;
        }
        ~LMDBTxn();

        int32_t Begin(LMDB const& db, unsigned flags = 0);
        int32_t Commit();
        void Abort();
        uint64_t Id() const;

        int32_t OpenDbi(MDB_dbi& dbi, char const* name = nullptr, unsigned flags = 0);
        int32_t Get(MDB_dbi dbi, std::string_view key, std::string_view& out);
        int32_t Put(MDB_dbi dbi, std::string_view key, std::string_view value, unsigned flags = 0);
        int32_t Del(MDB_dbi dbi, std::string_view key);
        int32_t Stat(MDB_dbi dbi, MDB_stat& stat);
        int32_t Drop(MDB_dbi dbi, bool deleteDb = false);
        int32_t OpenCursor(MDB_dbi dbi, LMDBCursor& cursor);
    };

    struct LMDBCursor {
        MDB_cursor* cursor{};
        int r{ MDB_SUCCESS };
        operator int() const{ return r; }

        LMDBCursor() = default;
        LMDBCursor(LMDBCursor const&) = delete;
        LMDBCursor& operator=(LMDBCursor const&) = delete;
        LMDBCursor(LMDBCursor&& o) noexcept : cursor(std::exchange(o.cursor, nullptr)), r(o.r) {}
        LMDBCursor& operator=(LMDBCursor&& o) noexcept {
            if (this != &o) {
                Close();
                cursor = std::exchange(o.cursor, nullptr);
                r = o.r;
            }
            return *this;
        }
        ~LMDBCursor();

        void Close();
        int32_t First(std::string_view& key, std::string_view& value);
        int32_t Next(std::string_view& key, std::string_view& value);
        int32_t Last(std::string_view& key, std::string_view& value);
        int32_t Get(MDB_cursor_op op, std::string_view& key, std::string_view& value);
    };

}
