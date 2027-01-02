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

} // namespace

MapThumbnail LoadMapThumbnail(std::filesystem::path const& directory, std::atomic<bool> const* cancel) {
    MapThumbnail result;
    result.size = mapThumbnailSize;
    auto const path = directory / "data.mdb";
    if (!std::filesystem::exists(path)) return result;

    xx::LMDB db;
    xx::LMDBOptions options;
    options.flags = MDB_RDONLY | MDB_NOLOCK;
    options.mapSize = size_t(3) << 30;
    options.maxReaders = 126;
    options.mode = 0;
    Check(db.Init(directory, options));
    xx::LMDBTxn tx;
    Check(tx.Begin(db, MDB_RDONLY));
    MDB_dbi dbi{};
    Check(tx.OpenDbi(dbi));

    std::string_view headerValue;
    if (tx.Get(dbi, "terra_star", headerValue) != MDB_SUCCESS || headerValue.size() < 48)
        return result;
    uint64_t version{};
    std::memcpy(&version, headerValue.data(), sizeof(version));
    if (version != 4) return result;

    std::vector<uint8_t> pixels(size_t(mapThumbnailSize) * mapThumbnailSize * 4);
    for (size_t i = 0; i < pixels.size(); i += 4) {
        pixels[i] = 5;
        pixels[i + 1] = 14;
        pixels[i + 2] = 29;
        pixels[i + 3] = 255;
    }
    std::vector<uint8_t> buffer(sizeof(Universe::ChunkData));
    xx::LMDBCursor cursor;
    Check(tx.OpenCursor(dbi, cursor));
    bool hasContent{};
    std::string_view key, value;
    int count{};
    for (int rc = cursor.First(key, value); rc == MDB_SUCCESS; rc = cursor.Next(key, value)) {
        if (cancel && (++count & 63) == 0 && cancel->load()) break;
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
