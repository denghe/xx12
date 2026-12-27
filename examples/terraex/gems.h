#pragma once
#include "xx_prims.h"
#include <string_view>

namespace terraex {

// Static ore in the landing spur. One sprite pixel spans two rock pixels.
// Offsets and silhouettes drive both the texture atlas and the carved sites.
struct GemVein {
    static constexpr int width = 16, height = 14, pixelsPerCell = 12;
    struct Cluster {
        xx::XYi offset; // upper left, in sprite pixels relative to Terrain::landing
        std::string_view rows[height];
        xx::XY Center() const {
            return (xx::XY{offset} + xx::XY{width * .5f, height * .5f}) / float(pixelsPerCell);
        }
    };
    static constexpr Cluster clusters[]{
        {{148, 111}, {
            "........a.......",
            "......aabr......",
            "....aabrRpa.....",
            "....afebrRba....",
            "....afeddbba....",
            "....aeddbddd....",
            "....adbddddd....",
            "....cccccbca....",
            "....cccbccda....",
            "....aa.bcde.....",
            "....aarrade.....",
            ".....aqrra......",
            "......rca.......",
            ".......a........",
        }},
        {{160, 126}, {
            "...aaaaaaaaaa...",
            "...acddcebbRpaa.",
            "..acceddedbrRba.",
            "..cdbeedeededaaa",
            ".rrabdddaeedbarp",
            ".qraccddbdefadrR",
            "..aaacccddeadedr",
            ".....aaaeddefeea",
            "........adeeeeda",
            "........adedeeda",
            "........aeeebrRa",
            "........affbrRpa",
            "........aaffbaa.",
            "..........aaa...",
        }},
        {{176, 139}, {
            "................",
            "................",
            "................",
            "....abeebbbb....",
            "...bcdeeefggba..",
            ".axWXdeedeffba..",
            ".afXxedeeeeexb..",
            "..axdeeeedexXd..",
            "..adffedeedXWx..",
            "...bggfeeeddc...",
            "....bbbbeebb....",
            "................",
            "................",
            "................",
        }},
    };
};

static_assert([] {
    for (auto& cluster : GemVein::clusters)
        for (auto row : cluster.rows)
            if (row.size() != GemVein::width) return false;
    return true;
}());

} // namespace terraex
