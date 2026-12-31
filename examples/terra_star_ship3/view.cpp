#include "view.h"
#include "ship.h"
#include "tile_fracture.h"
#include "xx_gamebase.h"
#include "xx_rnd.h"
#include "boundary.vs.h"
#include "boundary.ps.h"
#include "exhaust.vs.h"
#include "exhaust.ps.h"
#include "ship_detail.vs.h"
#include "ship_detail.ps.h"
#include "terrain.vs.h"
#include "terrain.ps.h"
#include <fstream>
#include <cstring>
#include <atomic>
#include <thread>
#include "xx_zstd.h"

namespace terra_star {
namespace {

using namespace terra;
using xx::RGBA8;
constexpr int S = Universe::side, T = Universe::tile, N = Universe::cols;

struct TerrainParams {
    xx::XY uCxy;
    xx::XY atlasSize;
    float tileSize;
    float ambientFloor;
    float exposurePeak;
    float layer;
    float stride, extrude, variants, columns;
    xx::XY jewelAtlasSize;
    float jewelSize, jewelStride;
    float jewelExtrude, jewelColumns;
    uint32_t groundColumns, groundSpan;
    struct Transform { float c, s, mipBias, unused; };
    std::array<Transform,terra::variants> jewelTransforms;
    decltype(minerals::groundSlots) groundSlots{minerals::groundSlots};
};
static_assert(sizeof(TerrainParams) == 80 + 16*terra::variants + 16*16);
const auto jewelTransforms = [] {
    std::array<TerrainParams::Transform,terra::variants> transforms{};
    for (int v=0; v<terra::variants; ++v) {
        auto [a,s] = minerals::jewel::poses[v];
        transforms[v] = {std::cos(a)/s, std::sin(a)/s, -std::log2(s), 0};
    }
    return transforms;
}();
constexpr float terrainAmbientFloor = 0.f;    // deep rock fades to full black
constexpr float terrainExposurePeak = 1.06f;

struct TerrainInstance {
    xx::XY topLeft;
    xx::XY size;
    xx::XY mapSize;
    xx::XY originCell;
    float mip;
    float cellPixels;
    float jagged;
    float jewelMip;
};

// Tileable dust clouds and pinprick stars at screen scale. The stars stay
// visible through both mined cells and the gaps between overview pages.
xx::Texture Starfield() {
    constexpr int w = 2048, h = 1024;
    xx::Rnd rnd;
    rnd.SetSeed(5403);
    std::vector<RGBA8> pixels(w*h);
    std::vector<float> values(256*256);
    for (auto& v : values) v = rnd.Next(-1.f,1.f);
    // Consume the same RNG draws in the same row-major order as the original
    // single-threaded pass, then evaluate the noise rows in parallel. The
    // resulting pixels stay identical while the startup cost drops sharply.
    std::vector<float> jitter(size_t(w)*h);
    for (auto& v : jitter) v = rnd.Next(.23f);
    auto noise = [&](float x, float y, int n) {
        x *= n*2; y *= n;
        int i = int(std::floor(x)), j = int(std::floor(y));
        auto smooth = [](float t) { return t*t*(3-2*t); };
        float u = smooth(x-i), v = smooth(y-j);
        auto at = [&](int a, int b) { return values[(b & (n-1))*256 + (a & (2*n-1))]; };
        float a = at(i,j), b = at(i,j+1);
        a += u*(at(i+1,j)-a);
        b += u*(at(i+1,j+1)-b);
        return a + (b-a)*v;
    };
    std::atomic<int> nextRow{};
    auto fillRows = [&] {
        for (int y; (y = nextRow.fetch_add(1, std::memory_order_relaxed)) < h;) {
            for (int x = 0; x < w; ++x) {
                float u = float(x)/w, v = float(y)/h;
                float a = noise(u,v,4), b = noise(u,v,8);
                float crease = 1 - std::abs(noise(u+.03f*b,v+.09f*a,2) + .25f*b + .08f*noise(u,v,32));
                float gas = std::max(0.f, .36f + .36f*a + .21f*b + .12f*noise(u,v,16) + .06f*noise(u,v,64));
                float light = std::max(0.f, crease) * gas * (.85f + jitter[size_t(y)*w+x]);
                float blue = .5f + .5f*noise(u+.3f,v+.5f,4);
                pixels[y*w+x] = {uint8_t(3+light*(39-32*blue)), uint8_t(6+light*(8+36*blue)), uint8_t(17+light*65), 255};
            }
        }
    };
    unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 12u);
    std::vector<std::thread> pool;
    pool.reserve(workers - 1);
    for (unsigned i = 1; i < workers; ++i) pool.emplace_back(fillRows);
    fillRows();
    for (auto& t : pool) t.join();
    for (int i = 0; i < 5600; ++i) {
        int x = rnd.Next(w), y = rnd.Next(h);
        float bright = rnd.Next<float>();
        int size = i < 42 ? 10 : i < 410 ? 2 : 0;
        float heat = rnd.Next<float>();
        for (int j = -size; j <= size; ++j) for (int k = -size; k <= size; ++k) {
            int d = j*j + k*k;
            float glow = (size == 10 ? 300.f : 54.f) / (1 + d);
            if (size == 10 && (!j || !k)) glow += 110.f / (1 + d*.2f);
            if (!d) glow = size ? 160 + 130*bright : 20 + 115*bright*bright;
            auto& p = pixels[((y+j)&(h-1))*w+((x+k)&(w-1))];
            p.r = uint8_t(std::min(255.f,p.r+glow*(.55f+.6f*heat)));
            p.g = uint8_t(std::min(255.f,p.g+glow*.83f));
            p.b = uint8_t(std::min(255.f,p.b+glow*(1.3f-.6f*heat)));
        }
    }
    auto sky = xx::LoadTexture(pixels.data(), w, h, xx::TextureFormat::RGBA8);
    sky.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Repeat);
    return sky;
}

} // namespace

void View::LoadAssets() {
    std::wstring exe(32768, L'\0');
    auto n = GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size()));
    if (!n || n >= exe.size()) throw std::runtime_error("Cannot locate Terra Star executable");
    exe.resize(n);
    auto base = std::filesystem::path(exe).parent_path() / "terra_star_ship3.bc7";
    auto compressedPath = base;
    compressedPath += ".zst";
    std::vector<uint8_t> compressed;
    xx::Data decompressed;
    std::vector<uint8_t> raw;
    // Local builds keep the uncompressed atlas beside the compressed one:
    // read it directly to skip ~30 ms of single-threaded Zstandard decode.
    // Release bundles that only ship the compressed file still work.
    if (std::filesystem::exists(base)) {
        std::ifstream file(base, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("Cannot open terra_star_ship3.bc7");
        auto length = static_cast<size_t>(file.tellg());
        raw.resize(length);
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size()))
            throw std::runtime_error("Cannot read terra_star_ship3.bc7");
    } else if (std::filesystem::exists(compressedPath)) {
        std::ifstream file(compressedPath, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("Cannot open terra_star_ship3.bc7.zst");
        auto length = static_cast<size_t>(file.tellg());
        compressed.resize(length);
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(compressed.data()), compressed.size()))
            throw std::runtime_error("Cannot read terra_star_ship3.bc7.zst");
        xx::ZstdDecompress(xx::Span(compressed.data(), compressed.size()), decompressed);
    } else {
        throw std::runtime_error("Cannot open terra_star_ship3.bc7 or terra_star_ship3.bc7.zst");
    }
    xx::Span data = decompressed.len ? xx::Span(decompressed) : xx::Span(raw.data(), raw.size());
    size_t offset = 0;
    auto read = [&](void* dst, size_t length) {
        if (length > data.len - offset) throw std::runtime_error("Truncated terra_star_ship3 BC7 resource");
        std::memcpy(dst, data.buf + offset, length);
        offset += length;
    };
    auto header = minerals::header;
    read(header.data(), sizeof(header));
    if (header != minerals::header)
        throw std::runtime_error("Missing or incompatible terra_star_ship3 BC7 resource");
    std::vector<char> blocks;
    auto readLayer = [&](xx::Texture& texture, DXGI_FORMAT format, int bytesPerPixel, int width, int height, int levels) {
        texture.texture.Init(width, height, format, false, 1, {}, levels);
        texture.size = {float(width),float(height)};
        // Keep enlarged texels crisp; still filter mip levels when zoomed out.
        texture.SetParm(xx::TextureFilter::Linear, xx::TextureFilter::Nearest,
                        xx::TextureWrap::Clamp, xx::TextureWrap::Clamp);
        for (int l = 0; l < levels; ++l) {
            int w = width >> l, h = height >> l;
            blocks.resize(size_t(w)*h);
            read(blocks.data(), blocks.size());
            texture.texture.Upload(blocks.data(), w*4, l);
        }
    };
    readLayer(atlas, DXGI_FORMAT_BC7_UNORM, 1, minerals::width, minerals::height, minerals::levels);
    readLayer(treasureAtlas, DXGI_FORMAT_BC7_UNORM, 1,
              minerals::jewel::width, minerals::jewel::height, minerals::jewel::levels);
    read(overviewColors.data(), sizeof(overviewColors));
    if (offset != data.len) throw std::runtime_error("Unexpected data after terra_star_ship3 BC7 resource");
    stars = Starfield();
    xx::Rnd rnd;
    rnd.SetSeed(7462);
    std::vector<RGBA8> samples(256*256);
    rnd.NextBytes(samples.data(), samples.size()*sizeof(RGBA8));
    noise = xx::LoadTexture(samples.data(), 256, 256, xx::TextureFormat::RGBA8);
    noise.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Repeat);
    boundary.Init(boundary_vs, boundary_ps, {
        xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL),
        xx::DX12Binding::Texture(0), xx::DX12Binding::Texture(1), xx::DX12Binding::Sampler(0)
    });
    exhaust.Init(exhaust_vs, exhaust_ps, {
        xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL),
        xx::DX12Binding::Texture(0), xx::DX12Binding::Sampler(0)
    });
    shipDetail.Init(ship_detail_vs, ship_detail_ps, {
        xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL),
        xx::DX12Binding::Texture(0), xx::DX12Binding::Sampler(0),
        xx::DX12Binding::Texture(1), xx::DX12Binding::Sampler(1)
    });
    terrain.Init(terrain_vs, terrain_ps, {
        xx::DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_ALL),
        xx::DX12Binding::Texture(0), xx::DX12Binding::Sampler(0),
        xx::DX12Binding::Texture(1), xx::DX12Binding::Sampler(1),
        xx::DX12Binding::Texture(2), xx::DX12Binding::Sampler(2),
        xx::DX12Binding::Texture(3), xx::DX12Binding::Sampler(3),
        xx::DX12Binding::Texture(4)
    }, {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 1, offsetof(TerrainInstance, topLeft), true},
        {"SIZE", 0, DXGI_FORMAT_R32G32_FLOAT, 1, offsetof(TerrainInstance, size), true},
        {"MAPSIZE", 0, DXGI_FORMAT_R32G32_FLOAT, 1, offsetof(TerrainInstance, mapSize), true},
        {"ORIGIN", 0, DXGI_FORMAT_R32G32_FLOAT, 1, offsetof(TerrainInstance, originCell), true},
        {"PARAMS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(TerrainInstance, mip), true}
    }, sizeof(xx::XY), sizeof(TerrainInstance));
    static constexpr xx::XY terrainCorners[4] = {{0,0},{0,1},{1,0},{1,1}};
    terrain.UpdateVertices(terrainCorners, 4);
    tiles.resize(S*S);
}

void View::Reset() {
    maps.clear();
    fractures.clear();
    visible.clear();
    cracks.clear();
    for (auto& page : overview) page = {};
}

void View::RefreshPage(Universe& world, int px, int py) {
    auto& page = overview[py*pages + px];
    // Coarse occupancy grid aligned with the 4-cell overview texels, padded
    // by a 16-cell halo. It mirrors the terrain shader's 10-cell rock light:
    // cells near open space are bright, deep rock fades to black. Baking it
    // into the page keeps the zoomed-out look close to the detailed pass.
    constexpr int block = step, blocks = S / block, halo = 4, grid = blocks + 2 * halo;
    constexpr uint16_t farDist = 20;
    std::array<uint16_t, grid * grid> dist{};
    std::array<float, grid * grid> ambient{};
    for (int cy = 0; cy < pageChunks; ++cy) for (int cx = 0; cx < pageChunks; ++cx) {
        auto& c = world.chunks[(py*pageChunks+cy)*N + px*pageChunks+cx];
        if (!c.overviewDirty) continue;
        c.overviewDirty = false;
        if (!c.cells && !c.revision) continue;
        if (page.pixels.empty()) page.pixels.resize(pageSize*pageSize, RGBA8{0,0,0,0});
        int ox = (px*pageChunks+cx)*S, oy = (py*pageChunks+cy)*S;
        auto emptyAt = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= S || y >= S) {
                int gx = ox + x, gy = oy + y;
                if (gx < 0 || gy < 0 || gx >= world.size.x || gy >= world.size.y) return true;
                return terra::Empty(world.Get(gx, gy));
            }
            return !c.cells || terra::Empty((*c.cells)[y*S + x]);
        };
        for (int gy = 0; gy < grid; ++gy) for (int gx = 0; gx < grid; ++gx) {
            int bx = (gx - halo) * block, by = (gy - halo) * block;
            bool solid = false;
            for (int j = 0; j < block && !solid; ++j)
                for (int i = 0; i < block; ++i)
                    if (!emptyAt(bx + i, by + j)) { solid = true; break; }
            dist[gy*grid + gx] = solid ? farDist : 0;
        }
        auto relax = [&](int gx, int gy, int nx, int ny, int cost) {
            if (nx < 0 || ny < 0 || nx >= grid || ny >= grid) return;
            auto& d = dist[gy*grid + gx];
            int v = int(dist[ny*grid + nx]) + cost;
            if (v < int(d)) d = uint16_t(std::min(v, int(farDist)));
        };
        for (int gy = 0; gy < grid; ++gy) for (int gx = 0; gx < grid; ++gx) {
            if (!dist[gy*grid + gx]) continue;
            relax(gx, gy, gx-1, gy, 2);
            relax(gx, gy, gx-1, gy-1, 3);
            relax(gx, gy, gx, gy-1, 2);
            relax(gx, gy, gx+1, gy-1, 3);
        }
        for (int gy = grid-1; gy >= 0; --gy) for (int gx = grid-1; gx >= 0; --gx) {
            if (!dist[gy*grid + gx]) continue;
            relax(gx, gy, gx+1, gy, 2);
            relax(gx, gy, gx+1, gy+1, 3);
            relax(gx, gy, gx, gy+1, 2);
            relax(gx, gy, gx-1, gy+1, 3);
        }
        for (int i = 0; i < grid * grid; ++i) {
            // One distance step is 2 units = 4 cells; subtract two cells to
            // approximate the block-centre distance to the open boundary.
            float cells = std::max(0.f, float(dist[i]) * 2.f - 2.f);
            float d01 = std::clamp(cells / float(Universe::lightRadius), 0.f, 1.f);
            float fade = 1.f - d01;
            float exposure = fade*fade*fade*fade * (1.f + 4.f*d01);
            ambient[i] = terrainExposurePeak * exposure;
        }
        for (int y = 0; y < S; y += step) for (int x = 0; x < S; x += step) {
            unsigned r{}, g{}, b{}, a{};
            if (c.cells) {
                for (int j = 0; j < step; ++j) for (int i = 0; i < step; ++i) {
                    auto id = (*c.cells)[(y+j)*S+x+i];
                    if (id == vacuum) continue;
                    auto color = overviewColors[id];
                    int bi = ((y+j)/block + halo)*grid + (x+i)/block + halo;
                    float light = ambient[bi];
                    r += unsigned(color.r * light + .5f);
                    g += unsigned(color.g * light + .5f);
                    b += unsigned(color.b * light + .5f);
                    a += 255;
                }
            }
            // Divide by the whole footprint, including vacuum (premultiplied alpha).
            constexpr int n = step*step;
            page.pixels[(cy*S+y)/step * pageSize + (cx*S+x)/step] = {
                uint8_t(std::min(r/n, 255u)), uint8_t(std::min(g/n, 255u)),
                uint8_t(std::min(b/n, 255u)), uint8_t(a/n)};
        }
        page.upload = true;
    }
}

void View::Update(Universe& world, xx::Camera const& camera) {
    // The two scenes share the atlas, but chunk zero represents different
    // terrain. Leave the saved world's background overview build alone.
    if (showRoom != world.IsRoom()) {
        showRoom = world.IsRoom();
        maps.clear();
    }
    cracks.clear();
    auto from = camera.original + camera.offset, to = camera.original - camera.offset;
    auto& game = *xx::GameBase::instance;
    constexpr float width = Universe::width, depth = 4096;
    skyScale = game.windowSize / stars.size;
    sky.offset = (camera.original / T - width*.5f) * .00012f + .15f;
    showBoundary = !showRoom && (from.x < depth*T || from.y < depth*T || to.x > (width-depth)*T || to.y > (width-depth)*T);
    if (showBoundary) {
        sky.start = camera.ToScreenPos({});
        sky.end = camera.ToScreenPos(width*T);
        sky.invTextureSize = xx::XY{1,1} / stars.size;
        sky.cellsPerPixel = camera._1_scale / T;
        sky.width = width;
        sky.depth = depth;
        sky.time = game.time;
    }
    int x0 = std::max(0, int(from.x/(T*S))), y0 = std::max(0, int(from.y/(T*S)));
    int x1 = std::min((world.size.x+S-1)/S, int(std::ceil(to.x/(T*S))));
    int y1 = std::min((world.size.y+S-1)/S, int(std::ceil(to.y/(T*S))));
    visible.clear();
    // Keep the detailed terrain shader for as long as practical; overview
    // pages are 4-cell samples, so only hand off once individual cells are
    // very small or the visible chunk count gets expensive.
    showOverview = !showRoom && (camera.scale*T < .25f || (x1-x0)*(y1-y0) > 384);
    if (showOverview) {
        overviewScale = step * T * camera.scale;
        for (int py = y0/pageChunks; py*pageChunks < y1; ++py) {
            for (int px = x0/pageChunks; px*pageChunks < x1; ++px) {
                RefreshPage(world, px, py);
                int id = py*pages + px;
                auto& p = overview[id];
                if (p.pixels.empty()) continue;
                if (p.upload) {
                    if (!p.texture.texture) {
                        p.texture = xx::LoadTexture(p.pixels.data(), pageSize, pageSize, xx::TextureFormat::RGBA8);
                        p.texture.SetParm(xx::TextureFilter::Linear);
                    } else p.texture.texture.Upload(p.pixels.data(), pageSize*4);
                    p.upload = false;
                }
                xx::XY origin{float(px*pageChunks*S*T), float(py*pageChunks*S*T)};
                visible.push_back({id, camera.ToScreenPos(origin), {}, {}, {}, {}});
            }
        }
        return;
    }
    cellPixels = float(T) * camera.scale;
    mipLevel = std::clamp(std::log2(minerals::size / cellPixels), 0.f, float(minerals::levels-1));
    jewelMip = std::log2(minerals::jewel::size / cellPixels);
    jaggedFade = std::clamp((cellPixels - 8.f) / 12.f, 0.f, 1.f);
    std::erase_if(maps, [&](auto& entry) {
        int x = entry.first % N, y = entry.first / N;
        return x < x0-1 || x > x1 || y < y0-1 || y > y1 || !world.chunks[entry.first].cells;
    });
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        int id = y*N+x;
        auto& c = world.chunks[id];
        if (!c.cells) continue;
        auto& cm = maps[id];
        auto& map = cm.map;
        int w = std::min(S,world.size.x-x*S), h = std::min(S,world.size.y-y*S);
        bool resize = !map.texture || map.mapSize != xx::XYi{w,h};
        if (resize || c.renderDirty || !cm.edgeMap.texture) {
            for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i)
                tiles[j*w+i] = world.TileIndex(x*S+i, y*S+j);
            if (resize) map = xx::LoadTiledTextureEx(tiles.data(), w, h);
            else map.texture.Upload(tiles.data(), w*sizeof(uint16_t));

            // Keep one row and column of neighboring tile IDs so the pixel
            // shader can resolve exposed-edge turns across chunk boundaries.
            int ew = w + 2, eh = h + 2;
            std::vector<uint16_t> edgeTiles(size_t(ew) * eh, UINT16_MAX);
            for (int j = -1; j <= h; ++j) for (int i = -1; i <= w; ++i) {
                int gx = x*S + i, gy = y*S + j;
                if (gx >= 0 && gy >= 0 && gx < world.size.x && gy < world.size.y)
                    edgeTiles[size_t(j + 1) * ew + i + 1] = world.TileIndex(gx, gy);
            }
            if (resize || !cm.edgeMap.texture)
                cm.edgeMap = xx::LoadTiledTextureEx(edgeTiles.data(), ew, eh);
            else
                cm.edgeMap.texture.Upload(edgeTiles.data(), ew*sizeof(uint16_t));
            UpdateLightMap(cm.light, world, x*S, y*S, w, h);
            c.renderDirty = false;
        }
        xx::XY origin{float(x*S), float(y*S)};
        xx::XY mapSize{float(w), float(h)};
        visible.push_back({id, {}, (origin*T-from)*camera.scale, mapSize*cellPixels, mapSize, origin});
    }
    // Cracks replace tile health bars: damaged tiles reveal deterministic
    // fracture spokes that grow as health drops, matching the shard lines
    // used by TileDebris when the tile reaches zero health.
    float crackPixels = float(T) * camera.scale;
    if (crackPixels < 8.f) return;
    int viewX0 = std::max(0, int(std::floor(from.x / T)));
    int viewY0 = std::max(0, int(std::floor(from.y / T)));
    int viewX1 = std::min(world.size.x-1, int(std::ceil(to.x / T)));
    int viewY1 = std::min(world.size.y-1, int(std::ceil(to.y / T)));
    int drawnTiles = 0;
    auto addCrack = [&](xx::XY a, xx::XY b, float thickness, RGBA8 color, float offset) {
        auto d = b - a;
        float length = std::hypot(d.x, d.y);
        if (length < .05f) return;
        auto normal = xx::XY{-d.y/length, d.x/length} * offset;
        cracks.push_back({(a+b)*.5f + normal, length, thickness, std::atan2(d.y, d.x), color});
    };
    for (auto const& v : visible) {
        if (drawnTiles >= 512) break;
        auto& chunk = world.chunks[v.id];
        if (!chunk.health || !chunk.cells) continue;
        int cx0 = (v.id % N) * S, cy0 = (v.id / N) * S;
        int w = std::min(S, world.size.x - cx0), h = std::min(S, world.size.y - cy0);
        int lx0 = std::max(0, viewX0 - cx0), lx1 = std::min(w-1, viewX1 - cx0);
        int ly0 = std::max(0, viewY0 - cy0), ly1 = std::min(h-1, viewY1 - cy0);
        for (int ly = ly0; ly <= ly1 && drawnTiles < 512; ++ly) for (int lx = lx0; lx <= lx1 && drawnTiles < 512; ++lx) {
            int idx = ly*S + lx;
            auto cell = (*chunk.cells)[idx];
            if (terra::Empty(cell)) continue;
            uint16_t full = Universe::MaxHealth(cell);
            uint16_t hp = (*chunk.health)[idx];
            if (!hp || hp >= full) continue;
            int gx = cx0 + lx, gy = cy0 + ly;
            uint64_t key = (uint64_t(uint32_t(gy)) << 32) | uint32_t(gx);
            auto fit = fractures.find(key);
            if (fit == fractures.end()) {
                if (fractures.size() > 8192) fractures.clear();
                fit = fractures.emplace(key, MakeTileFracture(gx, gy, fractureSettings)).first;
            }
            auto const& fracture = fit->second;
            float damage = 1.f - float(hp)/float(full);
            float baseThickness = std::max(1.f, crackPixels*.030f) * (.72f + .36f*damage)
                                * fractureSettings.crackWidth;
            for (auto const& line : fracture.cracks) {
                if (damage < line.stage) continue;
                float thickness = std::max(.8f, baseThickness * line.width);
                float highlightThickness = std::max(.65f, thickness*.42f);
                float highlightAlpha = (55 + 45*damage) * std::min(1.f,line.width)
                                     * fractureSettings.crackHighlight;
                auto highlight = RGBA8{255,248,232, uint8_t(std::clamp(highlightAlpha, 0.f, 255.f))};
                auto dark = RGBA8{10,8,15, uint8_t(180 + 50*damage)};
                for (size_t k = 0; k+1 < line.points.size(); ++k) {
                    auto a = line.points[k], b = line.points[k+1];
                    auto sa = camera.ToScreenPos(xx::XYd{gx+a.x, gy+a.y} * T);
                    auto sb = camera.ToScreenPos(xx::XYd{gx+b.x, gy+b.y} * T);
                    addCrack(sa, sb, highlightThickness, highlight, thickness*.65f + .65f);
                    addCrack(sa, sb, thickness, dark, 0.f);
                }
            }
            ++drawnTiles;
        }
    }
}

void View::UpdateLightMap(xx::Texture& light, Universe const& world, int originX, int originY, int w, int h) {
    constexpr int border = Universe::lightBorder;
    // Distances are in tenths of a cell. Saturate beyond the last lit texel.
    constexpr uint16_t inf = Universe::lightRadius * 10 + 5;
    int lw = w + 2*border, lh = h + 2*border;
    terrainDist.assign(size_t(lw)*lh, inf);     // rock: distance to open space
    terrainCaveDist.assign(size_t(lw)*lh, inf); // cave floor: distance to rock
    for (int ly = 0; ly < lh; ++ly) for (int lx = 0; lx < lw; ++lx) {
        int gx = originX + lx - border, gy = originY + ly - border;
        Cell cell = vacuum;
        if (gx >= 0 && gy >= 0 && gx < world.size.x && gy < world.size.y) cell = world.Get(gx,gy);
        bool solid = !terra::Empty(cell);
        size_t idx = size_t(ly)*lw + lx;
        terrainDist[idx] = solid ? inf : 0;
        terrainCaveDist[idx] = solid ? 0 : inf;
    }
    auto chamfer = [&](std::vector<uint16_t>& f) {
        for (int y = 0; y < lh; ++y) for (int x = 0; x < lw; ++x) {
            auto idx = size_t(y)*lw + x;
            if (!f[idx]) continue;
            int v = f[idx];
            if (x) v = std::min(v, int(f[idx-1]) + 10);
            if (y) {
                v = std::min(v, int(f[idx-lw]) + 10);
                if (x) v = std::min(v, int(f[idx-lw-1]) + 14);
                if (x+1 < lw) v = std::min(v, int(f[idx-lw+1]) + 14);
            }
            f[idx] = uint16_t(std::min(v, int(inf)));
        }
        for (int y = lh-1; y >= 0; --y) for (int x = lw-1; x >= 0; --x) {
            auto idx = size_t(y)*lw + x;
            if (!f[idx]) continue;
            int v = f[idx];
            if (x+1 < lw) v = std::min(v, int(f[idx+1]) + 10);
            if (y+1 < lh) {
                v = std::min(v, int(f[idx+lw]) + 10);
                if (x) v = std::min(v, int(f[idx+lw-1]) + 14);
                if (x+1 < lw) v = std::min(v, int(f[idx+lw+1]) + 14);
            }
            f[idx] = uint16_t(std::min(v, int(inf)));
        }
    };
    chamfer(terrainDist);
    chamfer(terrainCaveDist);
    // One distance is zero at every cell. Smooth the distance to the wall
    // on both sides with a separable binomial kernel, reusing the scratch
    // buffers. This rounds off ridges where two openings meet.
    for (size_t i = 0; i < terrainDist.size(); ++i) terrainDist[i] += terrainCaveDist[i];
    auto blur = [](uint16_t const* p, int stride) {
        return p[-2*stride] + 4*p[-stride] + 6*p[0] + 4*p[stride] + p[2*stride];
    };
    // Retain a matching neighbor texel on every side for bilinear sampling.
    w += 2;
    h += 2;
    constexpr int offset = border - 1;
    for (int y = offset-2; y < offset+h+2; ++y) for (int x = offset; x < offset+w; ++x) {
        int i = y*lw+x;
        terrainCaveDist[i] = uint16_t(blur(&terrainDist[i], 1));
    }
    terrainLight.resize(size_t(w)*h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        int i = (y+offset)*lw + x+offset;
        float depth = blur(&terrainCaveDist[i], lw) / (16.f * 16.f * 10.f) - .5f;
        terrainLight[size_t(y)*w+x] = uint8_t(depth * (255.f / Universe::lightRadius) + .5f);
    }
    if (!light.texture || int(light.size.x) != w || int(light.size.y) != h) {
        light = xx::LoadTexture(terrainLight.data(), w, h, xx::TextureFormat::R8);
        light.SetParm(xx::TextureFilter::Linear, xx::TextureWrap::Clamp);
    } else {
        light.texture.Upload(terrainLight.data(), w);
    }
}

void View::PrepareBackdrop(xx::XY window) {
    showBoundary = false;
    sky.offset = {};
    if (stars.texture) skyScale = window / stars.size;
}

void View::DrawBackdrop() {
    auto& game = *xx::GameBase::instance;
    if (showBoundary) {
        game.ShaderEnd();
        boundary.Bind();
        boundary.SetConstants(0, &sky, sizeof(sky), false, true);
        xx::DXBindTexture(0, stars);
        xx::DXBindTexture(1, noise);
        boundary.Draw(3);
        ++game.drawCall;
        game.drawVerts += 3;
    } else {
        game.Quad().DrawTilingOffset(&stars, stars.Rect(), {}, 0, skyScale, skyScale, sky.offset);
    }
}

void View::DrawExhaust(ExhaustParams const& params) {
    if (params.power <= 0) return;
    auto& game = *xx::GameBase::instance;
    game.ShaderEnd();
    exhaust.Bind();
    exhaust.SetConstants(0, &params, sizeof(params));
    xx::DXBindTexture(0, noise);
    exhaust.Draw(6);
    ++game.drawCall;
    game.drawVerts += 6;
}

void View::DrawTerrain(int layer) {
    auto& game = *xx::GameBase::instance;
    game.ShaderEnd();
    terrain.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    TerrainParams params{};
    params.uCxy = {2.f / game.windowSize.x, -2.f / game.windowSize.y};
    params.atlasSize = atlas.size;
    params.tileSize = float(minerals::size);
    params.ambientFloor = terrainAmbientFloor;
    params.exposurePeak = terrainExposurePeak;
    params.layer = float(layer);
    params.stride = minerals::stride;
    params.extrude = minerals::extrude;
    params.variants = terra::variants;
    params.columns = terra::atlasCols;
    params.jewelAtlasSize = treasureAtlas.size;
    params.jewelSize = minerals::jewel::size;
    params.jewelStride = minerals::jewel::stride;
    params.jewelExtrude = minerals::jewel::extrude;
    params.jewelColumns = minerals::jewel::columns;
    params.groundColumns = minerals::columns;
    params.groundSpan = minerals::span;
    params.jewelTransforms = jewelTransforms;
    terrain.SetConstants(0, &params, sizeof(params), true, true);
    for (auto const& v : visible) {
        auto& cm = maps.at(v.id);
        if (!cm.map.texture || !cm.edgeMap.texture || !cm.light.texture) continue;
        TerrainInstance inst{v.topLeft,v.size,v.mapSize,v.originCell,mipLevel,cellPixels,jaggedFade,jewelMip};
        terrain.UpdateInstances(&inst, 1);
        xx::DXBindTexture(0, atlas);
        xx::DXBindTexture(1, cm.map);
        xx::DXBindTexture(2, cm.light);
        xx::DXBindTexture(3, treasureAtlas);
        xx::DXBindTexture(4, cm.edgeMap);
        terrain.Draw(4, 1);
        ++game.drawCall;
        game.drawVerts += 6;
    }
}

void View::Draw(Ship const& ship) {
    auto& game = *xx::GameBase::instance;
    DrawBackdrop();
    if (showOverview) {
        auto& q = game.Quad();
        for (auto& v : visible) {
            auto& tex = overview[v.id].texture;
            q.Draw(&tex, tex.Rect(), v.pos, 0, overviewScale);
        }
    } else if (!visible.empty()) {
        // Combine both layers unless fracture lines need to go between them.
        DrawTerrain(cracks.empty() ? 0 : 1);
    }
    if (!cracks.empty()) {
        auto& q = game.Quad();
        for (auto const& crack : cracks)
            q.DrawRoundRect(crack.center, {crack.length, crack.thickness}, crack.thickness*.5f,
                            crack.color, 0, {}, {.5f,.5f}, crack.angle);
        DrawTerrain(2);
    }
    DrawExhaust(ship.exhaust);
}

} // namespace terra_star
