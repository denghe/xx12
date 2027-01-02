#include "map_thumbnail.h"
#include "universe.h"
#include "xx_lmdb.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <zstd.h>

namespace terra_star {
namespace {

void Check(int result) {
    if (result != MDB_SUCCESS) throw std::runtime_error(xx::LMDBError(result));
}

std::array<uint8_t, 4> ThumbnailColor(Cell cell) {
    auto& m = terra::materials[cell];
    float mix = HasTreasure(cell) ? .85f : .28f;
    auto channel = [&](int shift) {
        float v = std::lerp(float((m.base >> shift) & 255), float((m.accent >> shift) & 255), mix);
        return uint8_t(std::clamp(v, 0.f, 255.f));
    };
    return {channel(16), channel(8), channel(0), 255};
}

void AddSample(MapThumbnail& result, uint32_t id, Cell cell) {
    if (cell == vacuum || cell >= terra::materialCount) return;
    if (!result.hasContent) {
        result.pixels.resize(size_t(mapThumbnailSize) * mapThumbnailSize * 4);
        constexpr uint8_t background[]{5, 14, 29, 255};
        for (size_t i = 0; i < result.pixels.size(); i += 4)
            std::memcpy(result.pixels.data() + i, background, 4);
        result.hasContent = true;
    }
    auto color = ThumbnailColor(cell);
    std::memcpy(result.pixels.data() + size_t(id) * 4, color.data(), 4);
}

constexpr int center = Universe::Index(Universe::side / 2, Universe::side / 2);
static_assert(Universe::cols == mapThumbnailSize);

} // namespace

MapThumbnail MakeMapThumbnail(Universe const& world) {
    MapThumbnail result{mapThumbnailSize};
    for (uint32_t id = 0; id < world.chunks.size(); ++id)
        if (auto cells = world.chunks[id].cells.get()) AddSample(result, id, (*cells)[center]);
    return result;
}

MapThumbnail LoadMapThumbnail(std::filesystem::path const& mapFile, std::atomic<bool> const* cancel) {
    MapThumbnail result;
    result.size = mapThumbnailSize;
    if (!std::filesystem::exists(mapFile)) return result;

    xx::LMDB db;
    xx::LMDBOptions options;
    options.mapSize = size_t(3) << 30;
    options.maxReaders = 126;
    Check(db.InitReadOnlyFile(mapFile, xx::LMDBReadLock::DenyWriters, options));
    xx::LMDBTxn tx;
    Check(tx.BeginReadOnly(db));
    MDB_dbi dbi{};
    Check(tx.OpenDbi(dbi));

    std::string_view headerValue;
    if (tx.Get(dbi, "terra_star", headerValue) != MDB_SUCCESS || headerValue.size() < 48)
        return result;
    uint64_t version{};
    std::memcpy(&version, headerValue.data(), sizeof(version));
    if (version != 4) return result;

    std::vector<uint8_t> buffer(sizeof(Universe::ChunkData));
    xx::LMDBCursor cursor;
    Check(tx.OpenCursor(dbi, cursor));
    std::string_view key, value;
    int count{};
    int rc = cursor.First(key, value);
    for (; rc == MDB_SUCCESS; rc = cursor.Next(key, value)) {
        if (cancel && (++count & 63) == 0 && cancel->load()) return MapThumbnail{mapThumbnailSize};
        if (key.size() != sizeof(uint32_t)) continue;
        uint32_t id{};
        std::memcpy(&id, key.data(), sizeof(id));
        if (id >= uint32_t(mapThumbnailSize * mapThumbnailSize)) continue;
        auto contentSize = ZSTD_getFrameContentSize(value.data(), value.size());
        if (contentSize != sizeof(Universe::Cells) && contentSize != sizeof(Universe::ChunkData))
            continue;
        auto n = ZSTD_decompress(buffer.data(), buffer.size(), value.data(), value.size());
        if (ZSTD_isError(n)) continue;
        if (n != sizeof(Universe::Cells) && n != sizeof(Universe::ChunkData)) continue;
        AddSample(result, id, Cell(buffer[center]));
    }
    if (rc != MDB_NOTFOUND) Check(rc);
    return result;
}

} // namespace terra_star
