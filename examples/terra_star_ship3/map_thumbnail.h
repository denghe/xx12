#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace terra_star {

struct Universe;

inline constexpr int mapThumbnailSize = 256;

struct MapThumbnail {
    int size{};
    std::vector<uint8_t> pixels; // RGBA8, row-major; empty when the map has no visible content
    bool hasContent{};
};

// Reads a map_??.mdb file read-only and samples one cell per 256x256 chunk.
// Missing or blank saves return an empty thumbnail.
MapThumbnail LoadMapThumbnail(std::filesystem::path const& mapFile,
                              std::atomic<bool> const* cancel = nullptr);
MapThumbnail MakeMapThumbnail(Universe const& world);

} // namespace terra_star
