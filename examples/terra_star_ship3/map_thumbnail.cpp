#include "map_thumbnail.h"
#include "universe.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <lmdb.h>
#include <stdexcept>
#include <zstd.h>

namespace terra_star {
namespace {

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(mdb_strerror(result));
}

struct LmdbEnv {
    MDB_env* ptr{};
    ~LmdbEnv() { if (ptr) mdb_env_close(ptr); }
};

struct LmdbTxn {
    MDB_txn* ptr{};
    ~LmdbTxn() { if (ptr) mdb_txn_abort(ptr); }
};

struct LmdbCursor {
    MDB_cursor* ptr{};
    ~LmdbCursor() { if (ptr) mdb_cursor_close(ptr); }
};

std::array<uint8_t, 4> ThumbnailColor(Cell cell) {
    auto& m = terra::materials[cell];
    float mix = HasTreasure(cell) ? .85f : .28f;
    auto channel = [&](int shift) {
        float v = std::lerp(float((m.base >> shift) & 255), float((m.accent >> shift) & 255), mix);
        return uint8_t(std::clamp(v, 0.f, 255.f));
    };
    return {channel(16), channel(8), channel(0), 255};
}

} // namespace

MapThumbnail LoadMapThumbnail(std::filesystem::path const& directory, std::atomic<bool> const* cancel) {
    MapThumbnail result;
    result.size = mapThumbnailSize;
    auto const path = directory / "data.mdb";
    if (!std::filesystem::exists(path)) return result;

    LmdbEnv env;
    Check(mdb_env_create(&env.ptr));
    Check(mdb_env_set_mapsize(env.ptr, size_t(3) << 30));
    auto path8 = directory.u8string();
    Check(mdb_env_open(env.ptr, reinterpret_cast<char const*>(path8.c_str()),
                       MDB_RDONLY | MDB_NOLOCK, 0));
    LmdbTxn txn;
    Check(mdb_txn_begin(env.ptr, nullptr, MDB_RDONLY, &txn.ptr));
    MDB_dbi dbi{};
    Check(mdb_dbi_open(txn.ptr, nullptr, 0, &dbi));

    char headerName[11] = "terra_star";
    MDB_val headerKey{sizeof(headerName) - 1, headerName};
    MDB_val headerValue{};
    if (mdb_get(txn.ptr, dbi, &headerKey, &headerValue) != MDB_SUCCESS || headerValue.mv_size < 48)
        return result;
    uint64_t version{};
    std::memcpy(&version, headerValue.mv_data, sizeof(version));
    if (version != 4) return result;

    std::vector<uint8_t> pixels(size_t(mapThumbnailSize) * mapThumbnailSize * 4);
    for (size_t i = 0; i < pixels.size(); i += 4) {
        pixels[i] = 5;
        pixels[i + 1] = 14;
        pixels[i + 2] = 29;
        pixels[i + 3] = 255;
    }
    std::vector<uint8_t> buffer(sizeof(Universe::ChunkData));
    LmdbCursor cursor;
    Check(mdb_cursor_open(txn.ptr, dbi, &cursor.ptr));
    bool hasContent{};
    MDB_val key{}, value{};
    int count{};
    for (int rc = mdb_cursor_get(cursor.ptr, &key, &value, MDB_FIRST); rc == MDB_SUCCESS;
         rc = mdb_cursor_get(cursor.ptr, &key, &value, MDB_NEXT)) {
        if (cancel && (++count & 63) == 0 && cancel->load()) break;
        if (key.mv_size != sizeof(uint32_t)) continue;
        uint32_t id{};
        std::memcpy(&id, key.mv_data, sizeof(id));
        if (id >= uint32_t(mapThumbnailSize * mapThumbnailSize)) continue;
        auto contentSize = ZSTD_getFrameContentSize(value.mv_data, value.mv_size);
        if (contentSize != sizeof(Universe::Cells) && contentSize != sizeof(Universe::ChunkData))
            continue;
        auto n = ZSTD_decompress(buffer.data(), buffer.size(), value.mv_data, value.mv_size);
        if (ZSTD_isError(n)) continue;
        if (n != sizeof(Universe::Cells) && n != sizeof(Universe::ChunkData)) continue;
        Cell cell = Cell(buffer[Universe::Index(Universe::side / 2, Universe::side / 2)]);
        if (cell == vacuum || cell >= terra::materialCount) continue;
        auto color = ThumbnailColor(cell);
        std::memcpy(pixels.data() + size_t(id) * 4, color.data(), 4);
        hasContent = true;
    }
    if (!hasContent) return result;
    result.pixels = std::move(pixels);
    result.hasContent = true;
    return result;
}

} // namespace terra_star
