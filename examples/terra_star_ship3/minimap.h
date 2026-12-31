#pragma once
#include "ship.h"
#include <algorithm>
#include <vector>

namespace terra_star {

// Top-right local minimap. By default it is linked to the main view and
// covers 20x the visible world rectangle (the larger viewport axis defines
// the square span, clamped to reduction 100..10000). The HUD "independent
// zoom" switch enables its own wheel-controlled reduction relative to the
// default near view (48 screen pixels per cell -> 48/reduction pixels per
// cell; default reduction 1000, wheel range 100..10000). The view centre
// follows the main camera in normal play (and the ship under the whole-map
// star chart): explored terrain, fog of war and a live ship marker. One texel
// averages a 2x2 cell footprint.
struct Minimap {
    static constexpr int resolution = 224;
    static constexpr float defaultReduction = 1000.f, minReduction = 100.f, maxReduction = 10000.f;
    static constexpr float linkedViewScale = 20.f; // linked mode covers 20x the main viewport
    static constexpr float panelPad = 6.f, panelMargin = 24.f;
    float reduction = defaultReduction; // effective scale used for drawing and dragging
    float independentReduction = defaultReduction; // saved user zoom used when independentZoom is on
    bool independentZoom{}; // false: scale follows the main camera viewport
    xx::Texture texture;
    std::vector<xx::RGBA8> pixels;
    xx::XYd center{};
    uint64_t exploredRevision = ~uint64_t{};
    double lastBuild = -1e9;
    float cachedRadius{};
    bool hasCenter{};
    bool hasUnexplored{}; // some visible texels still use animated fog noise

    float CellsPerTexel() const { return reduction / 48.f; }

    // Linked mode: the square minimap covers at least 20x the main screen's
    // visible world rectangle, so the larger viewport axis defines its span.
    static float LinkedReduction(float viewWidthCells, float viewHeightCells) {
        float coverage = linkedViewScale * std::max(viewWidthCells, viewHeightCells);
        return std::clamp(48.f * coverage / float(resolution), minReduction, maxReduction);
    }
    void SetIndependentZoom(bool value) {
        independentZoom = value;
        if (value) reduction = independentReduction;
        hasCenter = false;
    }

    // Screen-space panel geometry shared by drawing, wheel and drag hit tests.
    static float PanelSize(float uiScale) { return resolution * uiScale + 2.f * panelPad * uiScale; }
    static xx::XY PanelOrigin(xx::XY window, float uiScale) {
        float size = PanelSize(uiScale);
        return {window.x - panelMargin * uiScale - size, panelMargin * uiScale};
    }
    static bool Contains(xx::XY mouse, xx::XY window, float uiScale) {
        auto origin = PanelOrigin(window, uiScale);
        float size = PanelSize(uiScale);
        return mouse.x >= origin.x && mouse.y >= origin.y
            && mouse.x < origin.x + size && mouse.y < origin.y + size;
    }
    // Dragging the mini-map content pulls the same world region in both views:
    // the returned world-cell delta already has the map-drag sign applied.
    xx::XYd DragWorldDelta(xx::XY pixelDelta, float uiScale) const {
        double cpt = double(reduction) / 48.0;
        return {-double(pixelDelta.x) * cpt / double(uiScale),
                -double(pixelDelta.y) * cpt / double(uiScale)};
    }
    // Size of the box drawn at the mini-map centre while navigating: the
    // main screen's visible world rectangle at the current mini-map reduction.
    // A small minimum keeps the box visible at very far reductions.
    static xx::XY ViewportFrameSize(float viewWidthCells, float viewHeightCells,
                                    float uiScale, float reduction) {
        float pxPerCell = uiScale * 48.f / reduction;
        float w = viewWidthCells * pxPerCell;
        float h = viewHeightCells * pxPerCell;
        return {w > 6.f * uiScale ? w : 6.f * uiScale,
                h > 4.f * uiScale ? h : 4.f * uiScale};
    }

    void Reset();
    bool OnMouseWheel(xx::XY mouse, xx::XY window, float uiScale, double steps);
    void Update(Universe const& world, Ship const& ship,
                std::array<xx::RGBA8, terra::materialCount> const& palette,
                double time, xx::XYd viewCenter, bool navigationMode = false, bool force = false);
    void Draw(xx::Shader_Quad& q, xx::XY window, float uiScale, Ship const& ship,
              bool navigationMode = false, float viewWidthCells = 0.f, float viewHeightCells = 0.f);
};

} // namespace terra_star
