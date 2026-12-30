#include "minimap.h"
#include "xx_gamebase.h"
#include <algorithm>
#include <cmath>

namespace terra_star {

void Minimap::Reset() {
    reduction = defaultReduction;
    hasCenter = false;
    exploredRevision = ~uint64_t{};
    lastBuild = -1e9;
}

bool Minimap::OnMouseWheel(xx::XY mouse, xx::XY window, float uiScale, double steps) {
    if (!Contains(mouse, window, uiScale)) return false;
    float next = std::clamp(reduction * std::pow(1.25f, -float(steps)), minReduction, maxReduction);
    if (next != reduction) {
        reduction = next;
        hasCenter = false; // rebuild next frame even if stationary or within the 20 Hz throttle
    }
    return true; // consume the wheel at both limits too
}

void Minimap::Update(Universe const& world, Ship const& ship,
                     std::array<xx::RGBA8, terra::materialCount> const& palette,
                     double time, xx::XYd viewCenter, bool navigationMode, bool force) {
    if (world.IsRoom()) return;
    auto viewDelta = viewCenter - center;
    auto shipDelta = ship.position - center;
    bool moved = !hasCenter || std::abs(viewDelta.x) > .5 || std::abs(viewDelta.y) > .5;
    bool fogChanged = exploredRevision != world.exploredRevision;
    if (!force && !moved && !fogChanged) return;
    // Navigating the mini-map ignores the ship entirely and only throttles to
    // 20 Hz. In normal play refresh early if ghost speed would outrun the
    // cached area/marker, otherwise also cap rebuilds to 20 Hz.
    if (!force && hasCenter && texture.texture && time - lastBuild < .05) {
        if (navigationMode) return;
        if (shipDelta.x*shipDelta.x + shipDelta.y*shipDelta.y < cachedRadius*cachedRadius &&
            viewDelta.x*viewDelta.x + viewDelta.y*viewDelta.y < cachedRadius*cachedRadius &&
            ship.VisionRadius() <= cachedRadius) return;
    }

    constexpr int N = resolution;
    float cpt = CellsPerTexel();
    pixels.resize(size_t(N) * N);
    const xx::RGBA8 fogColor{15, 22, 48, 255};
    const xx::RGBA8 vacuumColor{6, 9, 20, 255};
    auto const& c = viewCenter;
    for (int py = 0; py < N; ++py) {
        for (int px = 0; px < N; ++px) {
            float ox = (px + .5f - N * .5f) * cpt;
            float oy = (py + .5f - N * .5f) * cpt;
            unsigned r{}, g{}, b{};
            for (int j = -1; j <= 1; j += 2) for (int i = -1; i <= 1; i += 2) {
                float wx = float(c.x + ox + i * cpt * .25);
                float wy = float(c.y + oy + j * cpt * .25);
                int cx = int(std::floor(wx)), cy = int(std::floor(wy));
                xx::RGBA8 color = fogColor;
                if (cx >= 0 && cy >= 0 && cx < world.size.x && cy < world.size.y
                    && world.IsExplored(cx, cy)) {
                    Cell cell = world.Get(cx, cy);
                    if (cell == vacuum) color = vacuumColor;
                    else if (unsigned(cell) < terra::materialCount) color = palette[cell];
                }
                r += color.r; g += color.g; b += color.b;
            }
            pixels[py * N + px] = {uint8_t(r / 4), uint8_t(g / 4), uint8_t(b / 4), 255};
        }
    }
    if (!texture.texture) {
        texture = xx::LoadTexture(pixels.data(), N, N, xx::TextureFormat::RGBA8);
        texture.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    } else {
        texture.texture.Upload(pixels.data(), N * 4);
    }
    center = viewCenter;
    cachedRadius = float(ship.VisionRadius());
    exploredRevision = world.exploredRevision;
    lastBuild = time;
    hasCenter = true;
}

void Minimap::Draw(xx::Shader_Quad& q, xx::XY window, float uiScale, Ship const& ship,
                   bool navigationMode, float viewWidthCells, float viewHeightCells) {
    if (!texture.texture) return;
    constexpr float N = float(resolution);
    float mapPx = N * uiScale;
    float panel = PanelSize(uiScale);
    xx::XY panelPos = PanelOrigin(window, uiScale);
    q.DrawRoundRect(panelPos, {panel, panel}, 8.f * uiScale,
                    {5, 14, 29, 235}, 1.5f * uiScale, {53, 95, 119, 210}, {0, 0});
    xx::XY imagePos = panelPos + xx::XY{panelPad * uiScale, panelPad * uiScale};
    q.Draw(&texture, texture.Rect(), imagePos, {0, 0}, uiScale, 0.f, 1.f, xx::RGBA8_White);
    q.DrawRoundRect(imagePos, {mapPx, mapPx}, 0.f, {5, 12, 24, 0},
                    1.f * uiScale, {53, 95, 119, 170}, {0, 0});

    if (navigationMode) {
        // Right-drag navigation: the ship no longer matters. A box at the
        // exact mini-map centre shows the viewport currently on the main screen.
        xx::XY mapCenter{imagePos.x + mapPx * .5f, imagePos.y + mapPx * .5f};
        auto frame = ViewportFrameSize(viewWidthCells, viewHeightCells, uiScale, reduction);
        frame.x = std::min(frame.x, mapPx - 10.f * uiScale);
        frame.y = std::min(frame.y, mapPx - 10.f * uiScale);
        q.DrawRoundRect(mapCenter, frame, 1.f * uiScale, {91, 222, 250, 34},
                        3.f * uiScale, {5, 11, 22, 220}, {0.5f, 0.5f});
        q.DrawRoundRect(mapCenter, frame, 1.f * uiScale, {0, 0, 0, 0},
                        1.5f * uiScale, {232, 250, 255, 245}, {0.5f, 0.5f});
        return;
    }

    // Position the live marker relative to the cached map centre. When the
    // camera pans away it clamps to the edge until the next refresh.
    float pxPerCell = uiScale / CellsPerTexel();
    xx::XY marker{
        imagePos.x + mapPx * .5f + float((ship.position.x - center.x) * pxPerCell),
        imagePos.y + mapPx * .5f + float((ship.position.y - center.y) * pxPerCell)};
    float inset = 4.f * uiScale;
    marker.x = std::clamp(marker.x, imagePos.x + inset, imagePos.x + mapPx - inset);
    marker.y = std::clamp(marker.y, imagePos.y + inset, imagePos.y + mapPx - inset);
    q.DrawGlow(marker, 12.f * uiScale, {91, 222, 250, 255}, 2.2f, 0.f, .85f);
    q.DrawRoundRect(marker, {12.f * uiScale, 4.f * uiScale}, 2.f * uiScale,
                    {255, 214, 120, 255}, 1.f * uiScale, {9, 17, 30, 235},
                    {0.5f, 0.5f}, float(ship.heading));
}

} // namespace terra_star
