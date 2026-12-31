#include "minimap.h"
#include "xx_gamebase.h"
#include <algorithm>
#include <cmath>

namespace terra_star {

void Minimap::Reset() {
    independentZoom = false;
    reduction = defaultReduction;
    independentReduction = defaultReduction;
    hasCenter = false;
    hasUnexplored = false;
    exploredRevision = ~uint64_t{};
    lastBuild = -1e9;
}

bool Minimap::OnMouseWheel(xx::XY mouse, xx::XY window, float uiScale, double steps) {
    if (!Contains(mouse, window, uiScale)) return false;
    if (!independentZoom) return true; // linked mode consumes the wheel without changing scale
    float next = std::clamp(independentReduction * std::pow(1.25f, -float(steps)), minReduction, maxReduction);
    if (next != independentReduction) {
        independentReduction = next;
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
    // Unexplored fog drifts over time; once every visible texel is explored
    // the cached map is static, so stop the 20 Hz rebuild while stationary.
    bool animateFog = hasCenter && hasUnexplored && time - lastBuild >= .05;
    if (!force && !moved && !fogChanged && !animateFog) return;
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
    float quarter = cpt * .25f;
    pixels.resize(size_t(N) * N);
    const xx::RGBA8 fogColor{3, 5, 10, 255};
    const xx::RGBA8 vacuumColor{6, 9, 20, 255};
    auto const& c = viewCenter;
    auto const& explored = world.explored;
    constexpr int fogW = Universe::fogPackedWidth;
    bool anyUnexplored = false;
    auto sample = [&](float wx, float wy, unsigned& r, unsigned& g, unsigned& b) {
        int cx = int(std::floor(wx)), cy = int(std::floor(wy));
        xx::RGBA8 color = fogColor;
        if (cx >= 0 && cy >= 0 && cx < world.size.x && cy < world.size.y
            && ((explored[size_t(cy >> 2) * fogW + ((cx >> 2) >> 3)] >> ((cx >> 2) & 7)) & 1)) {
            Cell cell = vacuum;
            auto& chunk = world.chunks[(cy >> 8) * Universe::cols + (cx >> 8)];
            if (chunk.cells) cell = (*chunk.cells)[((cy & 255) << 8) | (cx & 255)];
            if (cell == vacuum) color = vacuumColor;
            else if (unsigned(cell) < terra::materialCount) color = palette[cell];
        } else {
            anyUnexplored = true;
            // Unexplored space stays near black on the minimap. A
            // faint world-anchored drift keeps it alive without
            // competing with the explored terrain colors.
            float n = std::sin(wx * .021f + wy * .013f + float(time) * .11f);
            n += .55f * std::sin(wx * .047f - wy * .031f - float(time) * .07f);
            n = std::clamp(.5f + .28f * n, 0.f, 1.f);
            float violet = std::max(0.f, std::sin(wx * .009f + wy * .017f - float(time) * .035f));
            color = {
                uint8_t(1.f + 2.f * n + 1.f * violet),
                uint8_t(2.f + 3.f * n + 1.f * violet),
                uint8_t(4.f + 6.f * n + 2.f * violet),
                255};
        }
        r += color.r; g += color.g; b += color.b;
    };
    for (int py = 0; py < N; ++py) {
        float oy = (py + .5f - N * .5f) * cpt;
        float wy0 = float(c.y + oy - quarter);
        float wy1 = float(c.y + oy + quarter);
        for (int px = 0; px < N; ++px) {
            float ox = (px + .5f - N * .5f) * cpt;
            float wx0 = float(c.x + ox - quarter);
            float wx1 = float(c.x + ox + quarter);
            unsigned r{}, g{}, b{};
            sample(wx0, wy0, r, g, b);
            sample(wx1, wy0, r, g, b);
            sample(wx0, wy1, r, g, b);
            sample(wx1, wy1, r, g, b);
            pixels[py * N + px] = {uint8_t(r / 4), uint8_t(g / 4), uint8_t(b / 4), 255};
        }
    }
    hasUnexplored = anyUnexplored;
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
    float s = uiScale;
    float mapPx = N * s;
    float panel = PanelSize(s);
    xx::XY panelPos = PanelOrigin(window, s);
    xx::XY imagePos = panelPos + xx::XY{panelPad * s, panelPad * s};

    // The minimap is a quiet instrument panel: the outer shadow separates it
    // from the HUD while the inset frame keeps the terrain readable at every
    // zoom level.
    q.DrawRoundRect(panelPos + xx::XY{0, 2.f * s}, {panel, panel}, 9.f * s,
                    {0, 3, 12, 105}, 0.f, {}, {0, 0});
    q.DrawRoundRect(panelPos, {panel, panel}, 9.f * s,
                    {6, 16, 32, 245}, 1.5f * s, {58, 110, 139, 225}, {0, 0});
    q.DrawRoundRect(imagePos - xx::XY{s, s}, {mapPx + 2.f * s, mapPx + 2.f * s}, 5.f * s,
                    {2, 7, 18, 245}, 1.f * s, {28, 65, 86, 230}, {0, 0});
    q.Draw(&texture, texture.Rect(), imagePos, {0, 0}, s, 0.f, 1.f, xx::RGBA8_White);

    // A restrained coordinate grid gives the map a navigational structure
    // without covering the terrain colors or fog boundary.
    auto grid = [&](float x, float y, float width, float height, xx::RGBA8 color) {
        q.DrawRoundRect({x, y}, {width, height}, 0.f, color, 0.f, {}, {0, 0});
    };
    float quarter = mapPx * .25f;
    for (int i = 1; i < 4; ++i) {
        float d = quarter * i;
        grid(imagePos.x + d, imagePos.y, std::max(1.f, .6f * s), mapPx, {125, 215, 235, 18});
        grid(imagePos.x, imagePos.y + d, mapPx, std::max(1.f, .6f * s), {125, 215, 235, 18});
    }
    grid(imagePos.x + mapPx * .5f, imagePos.y, std::max(1.f, .9f * s), mapPx, {149, 231, 245, 28});
    grid(imagePos.x, imagePos.y + mapPx * .5f, mapPx, std::max(1.f, .9f * s), {149, 231, 245, 28});

    q.DrawRoundRect(imagePos, {mapPx, mapPx}, 4.f * s, {0, 0, 0, 0},
                    1.f * s, {88, 169, 190, 185}, {0, 0});

    // Four small brackets and midpoint ticks make the map boundary read as a
    // deliberate instrument surface instead of a square image in a panel.
    auto bracket = [&](float x, float y, float horizontal, float vertical) {
        xx::RGBA8 color{142, 231, 244, 210};
        q.DrawRoundRect({x + horizontal * 6.f * s, y}, {12.f * s, 1.5f * s}, .75f * s,
                        color, 0.f, {}, {.5f, .5f});
        q.DrawRoundRect({x, y + vertical * 6.f * s}, {1.5f * s, 12.f * s}, .75f * s,
                        color, 0.f, {}, {.5f, .5f});
    };
    float inset = 3.f * s;
    bracket(imagePos.x + inset, imagePos.y + inset, 1.f, 1.f);
    bracket(imagePos.x + mapPx - inset, imagePos.y + inset, -1.f, 1.f);
    bracket(imagePos.x + inset, imagePos.y + mapPx - inset, 1.f, -1.f);
    bracket(imagePos.x + mapPx - inset, imagePos.y + mapPx - inset, -1.f, -1.f);
    grid(imagePos.x + mapPx * .5f, imagePos.y + 1.5f * s, 1.5f * s, 5.f * s, {191, 242, 250, 175});
    grid(imagePos.x + mapPx * .5f, imagePos.y + mapPx - 6.5f * s, 1.5f * s, 5.f * s, {191, 242, 250, 175});
    grid(imagePos.x + 1.5f * s, imagePos.y + mapPx * .5f, 5.f * s, 1.5f * s, {191, 242, 250, 175});
    grid(imagePos.x + mapPx - 6.5f * s, imagePos.y + mapPx * .5f, 5.f * s, 1.5f * s, {191, 242, 250, 175});

    if (navigationMode) {
        // Right-drag navigation: the ship no longer matters. A box at the
        // exact mini-map centre shows the viewport currently on the main screen.
        xx::XY mapCenter{imagePos.x + mapPx * .5f, imagePos.y + mapPx * .5f};
        q.DrawRoundRect(imagePos, {mapPx, mapPx}, 4.f * s, {4, 19, 38, 42}, 0.f, {}, {0, 0});
        q.DrawGlow(mapCenter, 18.f * s, {91, 222, 250, 115}, 2.5f, .15f, .55f);
        auto frame = ViewportFrameSize(viewWidthCells, viewHeightCells, uiScale, reduction);
        frame.x = std::min(frame.x, mapPx - 10.f * s);
        frame.y = std::min(frame.y, mapPx - 10.f * s);
        q.DrawRoundRect(mapCenter, frame, 2.f * s, {91, 222, 250, 38},
                        3.f * s, {4, 13, 25, 225}, {.5f, .5f});
        q.DrawRoundRect(mapCenter, frame, 2.f * s, {0, 0, 0, 0},
                        1.5f * s, {224, 249, 255, 245}, {.5f, .5f});
        q.DrawRing(mapCenter, 7.f * s, .78f, {157, 239, 249, 180}, .1f);
        return;
    }

    // Position the live marker relative to the cached map centre. When the
    // camera pans away it clamps to the edge until the next refresh.
    float pxPerCell = s / CellsPerTexel();
    xx::XY marker{
        imagePos.x + mapPx * .5f + float((ship.position.x - center.x) * pxPerCell),
        imagePos.y + mapPx * .5f + float((ship.position.y - center.y) * pxPerCell)};
    float markerInset = 9.f * s;
    marker.x = std::clamp(marker.x, imagePos.x + markerInset, imagePos.x + mapPx - markerInset);
    marker.y = std::clamp(marker.y, imagePos.y + markerInset, imagePos.y + mapPx - markerInset);
    q.DrawGlow(marker, 16.f * s, {91, 222, 250, 210}, 2.2f, .08f, .8f);
    float heading = float(ship.heading);
    xx::XY forward{std::cos(heading), std::sin(heading)};
    xx::XY side{-forward.y, forward.x};
    auto outline = xx::RGBA8{8, 18, 31, 250};
    auto gold = xx::RGBA8{255, 216, 126, 255};

    // A bold heading arrow: rounded shaft plus two swept chevron arms meeting
    // at the nose. The dark silhouette pass grows every bar by the outline
    // width and runs before the gold fill pass, so the overlapping pieces merge
    // into one continuous arrow without inner outline seams.
    float outlineW = .95f * s;
    constexpr float spread = .62f;
    float armLength = 7.2f * s, armWidth = 2.5f * s, armRadius = 1.25f * s;
    xx::XY tip = marker + forward * (6.1f * s);
    xx::XY armDir[2]{
        forward * (-std::cos(spread)) + side * std::sin(spread),
        forward * (-std::cos(spread)) - side * std::sin(spread)};
    xx::XY armCenter[2]{
        tip + armDir[0] * (armLength * .5f - .25f * s),
        tip + armDir[1] * (armLength * .5f - .25f * s)};
    float armAngle[2]{std::atan2(armDir[0].y, armDir[0].x), std::atan2(armDir[1].y, armDir[1].x)};
    xx::XY shaftCenter = marker - forward * (2.6f * s);
    float shaftLength = 9.4f * s, shaftWidth = 2.4f * s, shaftRadius = 1.2f * s;
    auto bar = [&](xx::XY center, float length, float width, float radius, float angle,
                   float grow, xx::RGBA8 color) {
        q.DrawRoundRect(center, {length + grow * 2.f, width + grow * 2.f}, radius + grow,
                        color, 0.f, {}, {.5f, .5f}, angle);
    };
    bar(shaftCenter, shaftLength, shaftWidth, shaftRadius, heading, outlineW, outline);
    for (int i = 0; i < 2; ++i) bar(armCenter[i], armLength, armWidth, armRadius, armAngle[i], outlineW, outline);
    bar(shaftCenter, shaftLength, shaftWidth, shaftRadius, heading, 0.f, gold);
    for (int i = 0; i < 2; ++i) bar(armCenter[i], armLength, armWidth, armRadius, armAngle[i], 0.f, gold);
}

} // namespace terra_star
