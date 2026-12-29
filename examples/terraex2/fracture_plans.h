#pragma once
#include "ship.h"
#include <array>
#include <cstdint>
#include <vector>

namespace terraex2 {

struct FracturePlanVert {
    float lx{}, ly{};         // offset from shard centroid in unit-tile space
    float uvx{}, uvy{};       // original UV inside intact tile [0..1]^2
    float distEdge{};         // perpendicular distance from shard centroid to edge
    float isCrack{};          // 1.0 = interior Voronoi cut edge, 0.0 = outer tile border
    uint32_t shardIdx{};      // index into FracturePlanSet::shards
};
static_assert(sizeof(FracturePlanVert) == 28);

struct FractureShardMeta {
    float cx{}, cy{};         // area-weighted centroid inside intact tile [0..1]^2
    float dirX{}, dirY{};     // outward unit impulse direction from impact focus
    float radialDist{};       // distance from impact focus (tile units)
    float rotSeed{};          // deterministic angular spin factor (-1..1)
    float shade{1.0f};        // subtle directional tone shift (0.88..1.05)
    float lifeMul{1.0f};      // staggered fade multiplier (0.78..1.14)
};
static_assert(sizeof(FractureShardMeta) == 32);

struct FracturePlanRange {
    uint32_t firstVert{};
    uint32_t vertCount{};
    uint32_t firstShard{};
    uint32_t shardCount{};
    float areaSum{};          // exact sum of polygon shard areas (verified ~= 1.0)
};

struct FracturePlanSet {
    int requestedShards{};
    std::array<FracturePlanRange, Ship::FracturePlanCount> plans{};
    std::vector<FracturePlanVert> verts;
    std::vector<FractureShardMeta> shards;
    float minPlanArea{1.0f};
    float maxPlanArea{1.0f};
    double buildMs{};
};

// Generates Ship::FracturePlanCount distinct, exact area-conserving convex Voronoi polygon
// fracture plans inside the unit square [0, 1]^2 using spatial-grid neighbor acceleration.
FracturePlanSet BuildFracturePlans(int shardCount);

} // namespace terraex2
