#include "board_view.h"
#include "board.vs.h"
#include "board.ps.h"
#include "board.cs.h"

namespace snake {
namespace {
constexpr int side = 36, tile = 160, stride = tile*12;
constexpr int tail = 40, body = 48, fruit = 53, shell = 77;
constexpr int reach = 4, binSize = 1 + (2*reach+1)*(2*reach+1);

struct Shape { unsigned row, turn, field; };
Shape BodyShape(unsigned links) {
    switch (links) {
    case 3: return {5,0,body+1};
    case 6: return {10,0,body+2};
    case 9: return {11,0,body+3};
    case 12: return {12,0,body+4};
    case 5: return {4,0,body};
    case 0: case 10: return {4,1,body};
    default: return {6,unsigned(std::countr_zero(links))%4,tail};
    }
}

unsigned ShellSlot(unsigned links, unsigned broken) {
    unsigned first = links & (~links + 1u);
    return shell + 4*links + bool(broken & first) + 2*bool(broken & ~first);
}

// Match the cut in the shell material, including its deterministic notches.
bool Torn(int x, int y, unsigned broken) {
    for (unsigned d = 0; d < 4; ++d) {
        if (!(broken & (1u<<d))) continue;
        int along = d%2 ? y : x;
        unsigned h = ((d%2 ? x : y)/2)*0x9e3779b9u ^ d*0x85ebca6bu ^ 27u;
        h = (h ^ (h>>16))*0x7feb352du;
        int notch = ((h ^ (h>>15)) & 255)*4/255;
        if ((d >= Left ? along : side-1-along) < 3+notch) return true;
    }
    return false;
}

// Separable distance transform. Sample every design pixel near the contour,
// then every third pixel in the skirt. The empty border closes solid runs.
void Bake(std::vector<uint16_t>& pixels, xx::STBImage const& art, unsigned slot,
          unsigned row, unsigned frame, unsigned turn = 0, unsigned broken = 0) {
    auto axis = [](int i) {
        float x = i+.5f-tile*.5f;
        return 3*x - 2*std::clamp(x,-32.f,32.f) + (side-1)*.5f;
    };
    float horizontal[2][side+2][tile];
    for (int y = -1; y <= side; ++y) {
        bool solid[side+2]{};
        if (y >= 0 && y < side) for (int x = 0; x < side; ++x) {
            int u = turn%2 ? y : x, v = turn%2 ? x : y;
            if (turn >= Left) u = side-1-u;
            int tx = frame*64 + (2*u+1)*32/side, ty = row*64 + (2*v+1)*32/side;
            solid[x+1] = art.At(ty*art.w + tx).a && !Torn(x,y,broken);
        }
        for (int i = 0; i < tile; ++i) {
            float x = axis(i), best[]{1e6f,1e6f};
            for (int j = -1; j <= side; ++j) {
                auto& d = best[solid[j+1]];
                d = std::min(d,(x-j)*(x-j));
            }
            for (int k = 0; k < 2; ++k) horizontal[k][y+1][i] = best[k];
        }
    }
    for (int j = 0; j < tile; ++j) {
        auto dst = pixels.data() + (slot/12*tile+j)*stride + slot%12*tile;
        float y = axis(j), best[tile];
        std::fill_n(best,tile,1e6f);
        for (int k = -1; k <= side; ++k) {
            float dy = (y-k)*(y-k);
            for (int i = 0; i < tile; ++i) best[i] = std::min(best[i],horizontal[1][k+1][i]+dy);
        }
        for (int i = 0; i < tile; ++i) {
            float d = std::sqrt(best[i])-.5f;
            if (!best[i]) {
                float outside = 1e6f;
                for (int k = -1; k <= side; ++k)
                    outside = std::min(outside,horizontal[0][k+1][i]+(y-k)*(y-k));
                d = .5f-std::sqrt(outside);
            }
            dst[i] = uint16_t(std::clamp((d+20)*256,0.f,65535.f));
        }
    }
}

void BuildFields(xx::Texture& fields, xx::STBImage const& art) {
    std::vector<uint16_t> pixels(stride*stride);
    for (int i = 0; i < tail; ++i) {
        int row = std::min(i/8,3);
        Bake(pixels,art,i,row,i-row*8);
    }
    for (int i = 0; i < 8; ++i) Bake(pixels,art,tail+i,6,i);
    for (int i = 0; i < 24; ++i) Bake(pixels,art,fruit+i,7+i/12,i%12);
    for (unsigned links = 0; links < 16; ++links) {
        if (std::popcount(links) > 2) continue;
        auto [row,turn,slot] = BodyShape(links);
        if (!turn && slot >= body) Bake(pixels,art,slot,row,0);
        for (unsigned broken = 0; broken <= links; ++broken)
            if (!(broken & ~links)) Bake(pixels,art,ShellSlot(links,broken),row,0,turn,broken);
    }
    fields.texture.Init(stride,stride,DXGI_FORMAT_R16_UNORM);
    fields.texture.Upload(pixels.data(),stride*sizeof(uint16_t));
    fields.size = {stride,stride};
    fields.SetParm(xx::TextureFilter::Linear);
}
} // namespace

void BoardView::Init(uint32_t seed, VisualSettings settings, xx::STBImage const& background,
                     xx::STBImage const& art, xx::STBImage const& mask) {
    if (art.w != 1024 || art.h != 1024 || art.comp != 4 || mask.comp != 4 || mask.Size() != art.Size())
        throw std::runtime_error("Invalid Snake atlas");
    canvas = xx::LoadTexture(background.buf,background.w,background.h,xx::TextureFormat::RGB8);
    sprites = xx::LoadTexture(art.buf,art.w,art.h,xx::TextureFormat::RGBA8);
    materials = xx::LoadTexture(mask.buf,mask.w,mask.h,xx::TextureFormat::RGBA8);
    BuildFields(fields,art);
    grass.Init(seed);
    params.radiusScale = 100.f/std::max(1,settings.radius);
    params.power = settings.power*.01f;
    params.aura = settings.aura*.01f;
    params.foodReach = settings.power ? (settings.radius+49)/50 : 0;
    cells.Init(sizeof(paint));
    lights.Init(cellCount*binSize*sizeof(uint32_t),true);
    binLights.Init(board_cs);
    using B = xx::DX12Binding;
    board.Init(board_vs,board_ps,{B::CBV(0,D3D12_SHADER_VISIBILITY_ALL),
        B::SRV(0,D3D12_SHADER_VISIBILITY_PIXEL),B::SRV(1,D3D12_SHADER_VISIBILITY_PIXEL),
        B::Texture(2),B::Texture(3),B::Texture(4),B::Texture(5),B::Sampler(5),B::Texture(6),B::Texture(7)});
}

void BoardView::Layout(Game const& game, xx::XY origin) {
    xx::XY clip{2/game.windowSize.x,-2/game.windowSize.y};
    params.clipOrigin = origin*clip + xx::XY{-1,1};
    params.clipSize = xx::XY{cols*side,rows*side}*game.scale*clip;
}

void BoardView::Prepare(Simulation const& sim, int grassPercent, int brightness, BoardFrame const& frame) {
    auto const& b = sim.board;
    bool endless = b.stage == endlessStage;
    auto clock = frame.time.ms;
    params.stage = b.stage;
    params.length = b.length;
    params.exposure = brightness*.01f;
    params.phase = frame.time.Phase();
    params.pulse = .5f+.5f*std::sin(float(clock%2000)*.003141593f);
    params.redPulse = .09f*(1+std::sin(float(clock%4000)*.0015707963f));
    params.wave = (clock%1600)/1600.f;
    params.evolution = frame.shedAge/800.f;
    bool result = sim.mode == Mode::Lost || sim.mode == Mode::Cleared;
    params.sceneScale = result ? .72f : frame.dimmed ? .45f : 1.f;
    params.skinScale = result ? 1.f : .72f;
    params.sparkCell = frame.mealAge < 500 ? frame.mealCell : cellCount;
    params.sparkFrame = frame.mealAge*24/1000;
    float width = std::min(5.5f,1+.25f*b.sheds);
    params.liveReach = endless && params.aura ? std::min(reach,int(std::ceil(width))) : 0;
    params.width = width*side;
    params.glow = params.aura*(10+b.sheds)*.01f;
    grass.Prepare(grassPercent < 0 ? b.GrassPercent() : grassPercent,clock);

    auto loop = [&](int n, int fps) { return unsigned(clock*fps/1000%n); };
    bool glint = clock%3000 >= 2250;
    for (int i = 0; i < cellCount; ++i) {
        auto const& c = b.cells[i];
        auto& p = paint[i];
        p = {};
        p.kind = unsigned(c.kind);
        if (c.kind == Kind::Empty) continue;
        p.pivot = float((b.DrawRow(i)+1)*side);
        if (c.kind == Kind::Apple) {
            p.value = c.tier;
            p.row = 7+glint;
            p.frame = loop(12,glint ? 16 : 12);
            p.field = fruit+12*glint+p.frame;
        } else if (c.kind == Kind::Tree) {
            p.row = 13;
            p.frame = loop(16,8);
            for (int j = 0; j < b.stage; ++j) {
                int x = i%cols-b.trees[j]%cols, y = i/cols-b.trees[j]/cols;
                if (std::abs(x) > 1 || std::abs(y) > 1) continue;
                p.offset = xx::XY{x,y}*side;
                p.pivot = float((b.trees[j]/cols+2)*side);
                break;
            }
        } else if (c.kind == Kind::Skin) {
            auto shape = BodyShape(c.links);
            p.row = shape.row;
            p.turn = shape.turn;
            p.value = c.age;
            p.skinId = c.skinId;
            p.edible = !c.decay;
            p.broken = c.links & ~b.Links(i);
            // During decay the paint stays connected across the boundary, but
            // the luminous contour ends at the last edible segment.
            unsigned litLinks = b.Links(i);
            constexpr int offset[]{1,cols,-1,-cols};
            for (int d = 0; d < 4; ++d)
                if ((litLinks & (1<<d)) && b.cells[i+offset[d]].decay) litLinks &= ~(1<<d);
            p.field = ShellSlot(c.links,c.links & ~litLinks);
        } else {
            auto links = b.Links(i);
            auto shape = BodyShape(links);
            p.row = shape.row;
            p.turn = shape.turn;
            p.value = c.age;
            p.frame = (loop(8,12)+b.length-c.age)%8;
            p.field = shape.field + (shape.field == tail ? p.frame : 0);
            if (i == b.head) {
                p.row = sim.mode == Mode::Lost ? 3 : frame.mealAge < 400 ? 2 : sim.mode == Mode::Ready ? 0 : 1;
                p.turn = b.direction;
                p.frame = p.row == 3 ? frame.lossAge*16/1000 : p.row == 2 ? frame.mealAge/50 : loop(8,p.row ? 12 : 8);
                p.field = 8*p.row+p.frame;
            }
            constexpr int offset[]{1,cols,-1,-cols};
            for (int d = 0; d < 4; ++d)
                if (links & (1<<d)) p.delta[d] = float(b.cells[i+offset[d]].age-c.age);
        }
    }
}

void BoardView::Draw() {
    auto& game = *xx::GameBase::instance;
    game.ShaderEnd();
    cells.Upload(paint.data(),sizeof(paint));
    binLights.Dispatch(1,1,{cells},{lights},&params,sizeof(params));
    grass.Draw();
    board.Bind(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    board.SetConstants(0,&params,sizeof(params));
    board.SetBuffer(0,cells);
    board.SetBuffer(1,lights);
    xx::DXBindTexture(2,canvas);
    xx::DXBindTexture(3,sprites);
    xx::DXBindTexture(4,materials);
    xx::DXBindTexture(5,fields);
    xx::DXBindTexture(6,grass.color);
    xx::DXBindTexture(7,grass.depth);
    board.Draw(4);
    ++game.drawCall;
    game.drawVerts += 6;
}

} // namespace snake
