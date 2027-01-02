#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace viewer {

struct Row {
    std::string key, preview;
    size_t size{};
    bool subdatabase{};
};

struct Page {
    static constexpr size_t capacity = 50;
    static constexpr size_t previewBytes = 4096;
    std::string database;
    size_t transaction{}, total{}, offset{};
    std::vector<Row> rows;
};

enum class Direction { First, Next, Previous };

// Page owns the bytes it displays. No mapped pointers survive a read.
Page ReadPage(const std::filesystem::path& file, const Page& current, Direction direction);
std::wstring PageJson(const Page& page);

} // namespace viewer
