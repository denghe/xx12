#include "view.h"

namespace snake {
namespace {
using namespace xx::literals;
using xx::XY;
using xx::RGBA8;
constexpr RGBA8 mint = 0x349971_rgb, gold = 0xa09369_rgb, cream = 0x8f968a_rgb;
constexpr RGBA8 muted = 0x4f626c_rgb, coral = 0x992d35_rgb, ink = 0x040d13_rgb;
constexpr RGBA8 palette[]{0xffffff_rgb,0x69ff3b_rgb,0x429cff_rgb,0xc455ff_rgb,0xff911c_rgb,0xff3647_rgb};
constexpr float quarter = std::numbers::pi_v<float> * .5f;
constexpr int tile = 64, sheetWidth = 16 * tile;
constexpr int appleRow = 14, cellSize = 36;

XY Center(int cell) { return {64 + 36 * (cell % cols), 128 + 36 * (cell / cols)}; }
xx::UVRect Frame(int row, int frame) { return {uint16_t(frame*tile),uint16_t(row*tile),tile,tile}; }

struct Shape { int row; int turn; };
Shape BodyShape(unsigned links) {
    switch (links) {
    case 3: return {5,0};
    case 6: return {10,0};
    case 9: return {11,0};
    case 12: return {12,0};
    case 5: return {4,0};
    case 10: return {4,1};
    default: return {6,int(std::countr_zero(links) % 4)};
    }
}

// Match the original SDR scene transfer before applying user exposure.
uint8_t SceneChannel(float value) {
    static auto const lut = [] {
        std::array<uint8_t,18433> result{};
        for (int i = 0; i < int(result.size()); ++i) {
            float v = i / 16384.f;
            v = v <= .04045f ? v/12.92f : std::pow((v+.055f)/1.055f,2.4f);
            v = .32f * std::pow(v,1.08f);
            v = v <= .0031308f ? v*12.92f : 1.055f*std::pow(v,1/2.4f)-.055f;
            result[i] = uint8_t(std::lround(v*255));
        }
        return result;
    }();
    return lut[std::clamp(int(value*16384+.5f),0,int(lut.size())-1)];
}

// Small canvas-space flags, with a separate palette for hover and selection.
xx::Texture MakeFlags() {
    constexpr int w = 54, h = 36;
    std::vector<RGBA8> pixels(w*2*h*3);
    auto star = [](float x, float y, float angle, float radius) {
        float a = std::abs(std::remainder(std::atan2(x,-y)-angle,1.256637f));
        return std::clamp(.5f+radius*(.309017f-std::hypot(x,y)*std::cos(1.256637f-a)),0.f,1.f);
    };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float u = (x+.5f)/w, v = (y+.5f)/h;
        float stars = star((u*30-5)/3,(v*20-5)/3,0,8);
        for (XY s : {XY{10,2},XY{12,4},XY{12,7},XY{10,9}})
            stars = std::max(stars,star(u*30-s.x,v*20-s.y,std::atan2(5-s.x,s.y-5),3));
        float gx = u*6/.42f, gy = v*9*13/7;
        if (int(gy)%2) gx += .5f;
        float dots = gx < 6 ? std::clamp(1.4f-4*std::hypot(gx-std::floor(gx)-.5f,gy-std::floor(gy)-.5f),0.f,1.f) : 0.f;
        for (int state = 0; state < 3; ++state) {
            float gain = state == 0 ? .82f : state == 1 ? 1.f : 1.18f;
            auto rgb = [gain](float r, float g, float b) {
                return RGBA8{SceneChannel(gain*r),SceneChannel(gain*g),SceneChannel(gain*b),255};
            };
            int index = (state*h+y)*2*w+x;
            pixels[index] = rgb(1,.12f+.82f*stars,.10f);
            pixels[index+w] = u < .42f && gy < 9 ? rgb(.12f+.88f*dots,.23f+.77f*dots,.55f+.45f*dots) :
                              int(v*13)%2 ? rgb(1,1,1) : rgb(.86f,.14f,.23f);
        }
    }
    return xx::LoadTexture(pixels.data(),w*2,h*3,xx::TextureFormat::RGBA8);
}

float ShellNoise(uint32_t x, uint32_t y, uint32_t seed) {
    auto h = x * 0x9e3779b9u ^ y * 0x85ebca6bu ^ seed;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    return ((h ^ (h >> 15)) & 255) / 255.f;
}

int TornEdge(int x, int y, unsigned broken) {
    int depth = cellSize;
    for (int dir = 0; dir < 4; ++dir) {
        if (!(broken & (1 << dir))) continue;
        int across = dir%2 ? x : y, along = dir%2 ? y : x;
        int notch = int(ShellNoise(across/2,dir,27)*4);
        depth = std::min(depth,(dir >= Left ? along : cellSize-1-along) - 3 - notch);
    }
    return depth;
}

xx::Texture MakeAtlas(xx::STBImage const& src, xx::STBImage const& mask) {
    if (src.w != sheetWidth || src.h != sheetWidth || src.comp != 4 || mask.comp != 4 || mask.Size() != src.Size())
        throw std::runtime_error("Invalid Snake atlas");
    constexpr int height = (appleRow+12)*tile;
    std::vector<RGBA8> pixels(sheetWidth*height);
    for (int i = 0; i < sheetWidth*appleRow*tile; ++i) {
        int row = i / (sheetWidth*tile);
        auto p = src.At(i);
        if (!p.a) continue;
        if (row == 7 || row == 8) {
            for (int level = White; level <= Red; ++level) {
                auto c = p;
                if (level != Red && p.r > p.g && p.b > p.g * .75f) {
                    float shade = (.76f * p.r + .24f * p.g) / 255;
                    float shine = std::max(0.f,p.g / 255.f - .32f);
                    auto tint = [&](int v) { return uint8_t(v * shade * (1-shine) + 255 * shine); };
                    auto tone = palette[level];
                    c = {tint(tone.r),tint(tone.g),tint(tone.b),p.a};
                }
                auto food = [](uint8_t v) { return uint8_t(std::max(0.f,(v+14)*.7735f-14)); };
                pixels[i + (appleRow-7 + 2*level)*tile*sheetWidth] = xx::Premultiply({food(c.r),food(c.g),food(c.b),c.a},1.f);
            }
        } else if (row != 13 && row != 9 && (mask.At(i).a || mask.At(i).r)) {
            if (mask.At(i).r) p.r = p.g = p.b = 255;
            else p.r = p.b = p.g;
        }
        auto shade = [row](uint8_t channel) {
            float v = channel/255.f;
            return SceneChannel(row == 13 ? v+.4f*v*(1-v) : v);
        };
        if (row != 13 && row != 9 && mask.At(i).r) p = {218,231,231,p.a};
        else p = {shade(p.r),shade(p.g),shade(p.b),p.a};
        pixels[i] = xx::Premultiply(p,1.f);
    }
    return xx::LoadTexture(pixels.data(),sheetWidth,height,xx::TextureFormat::RGBA8);
}
} // namespace

void View::PrepareShells() {
    // Ignore the countdown until a segment actually changes appearance.
    if (pending == skin) return;
    skin.swap(pending);
    for (auto& row : shellQuads) row.clear();
    if (skin.empty()) return;
    constexpr int stride = 16*cellSize;
    int height = (int(skin.size())+15)/16*cellSize;
    std::vector<RGBA8> pixels(stride*height);
    for (int slot = 0; slot < int(skin.size()); ++slot) {
        auto& s = skin[slot];
        uint16_t u = slot%16*cellSize, v = slot/16*cellSize;
        shellQuads[s.cell/cols].emplace_back().Fill({u,v,cellSize,cellSize},Screen(Center(s.cell)),scale);
        auto [row,turn] = BodyShape(s.links);
        for (int y = 0; y < cellSize; ++y) for (int x = 0; x < cellSize; ++x) {
            int depth = TornEdge(x,y,s.broken);
            if (depth < 0) continue;
            int tx = (turn%2 ? y : x), ty = (turn%2 ? x : y);
            if (turn >= 2) tx = cellSize-1-tx;
            tx = (2*tx+1)*tile/(2*cellSize);
            ty = (2*ty+1)*tile/(2*cellSize) + row*tile;
            int index = ty*sheetWidth+tx;
            auto p = art.At(index);
            if (!p.a) continue;
            float shade = (.25f*p.r+.55f*p.g+.20f*p.b)/255;
            auto& dest = pixels[(v+y)*stride+u+x];
            if (s.edible) {
                float grain = ShellNoise(tx/4,ty/4,s.cell);
                float pearl = std::clamp(.22f+.76f*shade+.12f*(grain-.5f),0.f,1.f);
                if (grain < .09f) pearl *= .66f;
                if (depth < 2) pearl = 1;
                else if (depth < 4) pearl *= .38f;
                auto gray = SceneChannel(pearl*.72f);
                dest = {gray,gray,gray,255};
                continue;
            }
            // Mottling follows board pixels through bends. Skulls stay upright.
            unsigned px = s.cell%cols*cellSize+x, py = s.cell/cols*cellSize+y;
            auto seed = uint32_t(s.id)<<24;
            float speck = ShellNoise(px/2,py/2,seed);
            float patch = ShellNoise(px/7,py/7,seed)*.6f + speck*.4f;
            struct RGB { float r,g,b; };
            constexpr RGB sulfur{1,.94f,.055f}, tar{.072f,.066f,.085f};
            RGB color = patch > .70f ? sulfur : patch > .55f ? RGB{.59f,.55f,.12f} :
                        patch > .32f ? RGB{.33f,.32f,.29f} : tar;
            float gain = .46f + .6f*shade;
            if (shade < .2f) { color = {.54f,.50f,.18f}; gain = 1; }
            if (materials.At(index).r) { color = sulfur; gain = .38f+.48f*speck; }
            if (s.skull && row != 6 && x >= 7 && x < 29 && y >= 7 && y < 29) {
                constexpr unsigned skull[]{0x07c,0x0fe,0x1ff,0x199,0x199,0x1ef,0x0fe,0x054,0x054};
                bool inside = x >= 9 && x < 27 && y >= 9 && y < 27;
                color = inside && (skull[(y-9)/2] & (1u<<((x-9)/2))) ? sulfur : tar;
                gain = 1;
            }
            if (depth < 4) { color = depth < 2 ? sulfur : tar; gain = 1; }
            dest = xx::Premultiply({SceneChannel(color.r*gain),SceneChannel(color.g*gain),SceneChannel(color.b*gain),p.a},1.f);
        }
    }
    if (shells.size.y == height) shells.texture.Upload(pixels.data(),stride*sizeof(RGBA8));
    else shells = xx::LoadTexture(pixels.data(),stride,height,xx::TextureFormat::RGBA8);
}

void View::Init(uint32_t seed) {
    grass.Init(seed);
    numbers.Emplace()->FillSystemFont(128,std::u32string_view{U"0123456789./%x+"},L"Consolas");
    if (!numbers->Get(U'0')) numbers = xx::GameBase::instance->uiDefaults.font;
    flags = MakeFlags();
    xx::STBImage background;
    background.Fill(Resource(L"CANVAS"));
    if (background.comp != 3) throw std::runtime_error("Invalid Snake canvas");
    for (int i = 0; i < background.len; ++i) background[i] = SceneChannel(background[i]/255.f);
    canvas = xx::LoadTexture(background.buf,background.w,background.h,xx::TextureFormat::RGB8);
    art.Fill(Resource(L"SPRITES"));
    materials.Fill(Resource(L"MATERIALS"));
    atlas = MakeAtlas(art,materials);
    xx::STBImage image;
    image.Fill(Resource(L"PIXELS"));
    if (image.comp != 1 || image.w != 96 || image.h != 48) throw std::runtime_error("Invalid Snake font");
    std::vector<RGBA8> pixels(image.len);
    for (int i = 0; i < image.len; ++i) if (image[i]) pixels[i] = xx::RGBA8_White;
    font = xx::LoadTexture(pixels.data(),image.w,image.h,xx::TextureFormat::RGBA8);
}

void View::Layout(Game& game) {
    scale = game.scale;
    origin = (game.windowSize - game.designSize*scale)*.5f;
    clipOrigin = Screen({46,110});
    clipSize = XY{cols*36,rows*36}*scale;
    board.Fill({40,104,1200,624},Screen({640,416}),scale);
    icons.clear();
    icons.emplace_back().Fill({46,14,48,44},Screen({70,52}),scale);
    icons.emplace_back().Fill({1098,18,41,36},Screen({951,52}),scale);
    icons.emplace_back().Fill({328,17,2,38},Screen({330,52}),{scale,1.3f*scale});
    logo.clear();
    int index{};
    for (char c : std::string_view("CPU SNAKE")) {
        if (c != ' ') logo.emplace_back().Fill({uint16_t(c%16*6),uint16_t(c/16*8),5,7},
            Screen({118 + index*24 - (index >= 4 ? 14 : 0),52}),scale*4,0,index < 3 ? mint : cream);
        ++index;
    }
    displayed.reset();
    skin.clear();
    for (auto& row : shellQuads) row.clear();
    buttons.clear();
}

void View::ClearEffects() {
    for (auto& pop : pickups) pop.age = 720;
    cursor = 0;
}

void View::Pickup(int cell, Tier tier) {
    auto& p = pickups[cursor++ % pickups.size()];
    p.age = 0;
    p.cell = cell;
    p.tier = tier;
    p.text.SetEx(numbers,std::format("+{}",1<<tier),{},26,palette[tier]);
}

void View::PrepareBoard(Simulation const& sim) {
    auto& b = sim.board;
    sprites.clear();
    for (auto& row : occupants) row.clear();
    pending.clear();
    auto loop = [&](int n, int fps) { return int(clock*fps/1000%n); };
    auto add = [&](Quads& list, int row, int frame, XY pos, float size = 36, int turn = 0, RGBA8 color = xx::RGBA8_White) {
        // Match the bends and shed skin: highlights stay on top or on the left.
        XY zoom{size*scale/tile};
        if (turn == Down || turn == Left) zoom.y = -zoom.y;
        list.emplace_back().Fill(Frame(row,frame),Screen(pos),zoom,turn*quarter,color);
    };
    add(sprites,7,loop(12,12),{794,51},36);
    for (int j = 0; j < b.stage; ++j) add(occupants[b.trees[j]/cols+1],13,loop(16,8),Center(b.trees[j]),108);
    auto& meal = pickups[(cursor + pickups.size()-1)%pickups.size()];
    bool glint = clock % 3000 >= 2250;
    for (int i = 0; i < cellCount; ++i) {
        auto& c = b.cells[i];
        if (c.kind == Kind::Apple) {
            add(occupants[i/cols],appleRow+2*c.tier+int(glint),loop(12,glint ? 16 : 12),Center(i));
        } else if (c.kind == Kind::Skin) {
            pending.push_back({i,c.links,uint8_t(c.links & ~b.Links(i)),c.skinId,!c.decay,c.age%3 == 2});
        } else if (c.kind == Kind::Body) {
            RGBA8 color = b.stage == endlessStage ? palette[(c.age+loop(6,5))%6] : palette[b.stage-1];
            if (b.stage == 1) color = {uint8_t(135 + 120*c.age/b.length),uint8_t(222 + 33*c.age/b.length),uint8_t(242 + 13*c.age/b.length),255};
            if (i == b.head) {
                int row = sim.mode == Mode::Lost ? 3 : meal.age < 400 ? 2 : sim.mode == Mode::Ready ? 0 : 1;
                int frame = row == 3 ? lossAge*16/1000 : row == 2 ? meal.age/50 : loop(8,row ? 12 : 8);
                add(occupants[b.DrawRow(i)],row,frame,Center(i),36,b.direction,color);
            } else {
                auto [row,turn] = BodyShape(b.Links(i));
                add(occupants[b.DrawRow(i)],row,(loop(8,12)+b.length-c.age)%8,Center(i),36,turn,color);
            }
        }
    }
    PrepareShells();
    for (auto& p : pickups) {
        if (p.age >= 720) continue;
        float t = p.age/720.f;
        if (p.age < 500) add(sprites,9,p.age*24/1000,Center(p.cell));
        auto pos = Center(p.cell);
        pos.x = std::clamp(pos.x,74.f,1206.f);
        pos.y += (pos.y < 200 ? 1 : -1) * (26 + 48*t*(2-t));
        p.text.pos = Screen(pos);
        p.text.scale = scale;
        p.text.color = xx::Premultiply(palette[p.tier],1-t*t);
        p.text.colorMult = exposure.colorMult;
        p.text.SyncDraw();
    }
}

int View::Hit(XY mouse) const {
    for (auto& b : buttons) {
        auto d = mouse-b.center;
        if (std::abs(d.x) < b.half.x && std::abs(d.y) < b.half.y) return b.key;
    }
    return 0;
}

void View::Prepare(Game& game, Simulation const& sim, Hud hud, int ms) {
    auto& b = sim.board;
    hud.mode = sim.mode;
    hud.stage = b.stage;
    hud.level = b.sheds + 1;
    hud.length = b.length;
    hud.score = b.score;
    hud.best = sim.best;
    hud.speed = sim.speed;
    hud.history = sim.StepsLeft();
    hud.safety = sim.safety;
    hud.mute = game.mute;
    hud.chinese = game.chinese;
    hud.fps = game.fps;
    hud.fullscreen = game.isFullScreen;
    if (sim.mode == Mode::Paused) {
        auto output = xx::DXGetOutputInfo();
        hud.vsync = output.vsync;
        hud.hdrAvailable = output.hdrAvailable;
        hud.hdr = output.hdrActive;
    }
    if (sim.mode != Mode::Frozen) {
        clock += ms;
        for (auto& p : pickups) if (p.age < 720) p.age += ms;
    }
    lossAge = sim.mode == Mode::Lost ? std::min(999,lossAge+ms) : 0;
    if (!displayed || *displayed != hud) {
        exposure.colorMult = std::pow(hud.brightness*.01f,1.f/2.4f);
        BuildHud(game,b,hud);
        displayed = hud;
    }
    grass.Prepare(game.grassPercent < 0 ? b.GrassPercent() : game.grassPercent,clock,clipOrigin,scale);
    PrepareBoard(sim);
}

void View::BuildHud(Game& game, Board const& b, Hud const& h) {
    boxes.clear();
    labels.clear();
    buttons.clear();
    panelBox = panelLabel = 0;
    auto label = [&](XY at, std::string_view text, float size, RGBA8 color = cream, float anchor = .5f) {
        auto& t = labels.emplace_back();
        t.colorMult = exposure.colorMult;
        t.SetEx(game.uiDefaults.font,text,Screen(at),size*scale,color,{anchor,.5f});
    };
    auto number = [&](XY at, std::string_view text, float em, RGBA8 color, float anchor = 0) {
        auto& t = labels.emplace_back();
        t.colorMult = exposure.colorMult;
        t.SetEx(numbers,text,Screen(at),em*scale,color,{anchor,.5f});
    };
    auto box = [&](XY pos, XY size, float radius, RGBA8 color, RGBA8 border = {}, float width = 0) {
        boxes.push_back({Screen(pos),size*scale,radius*scale,width*scale,color,border});
    };
    auto hit = [&](int key, XY pos, XY size) { buttons.push_back({key,Screen(pos),size*(scale*.5f)}); };
    auto button = [&](int key, XY pos, XY size, std::string_view text, bool focus = false, float em = 21) {
        hit(key,pos,size);
        bool active = focus || h.hover == key;
        box(pos,size,7,active ? 0x17483e_rgb : 0x192c3e_rgb,active ? mint : 0x3b5366_rgb,1.5f);
        label(pos,text,em,active ? mint : cream);
    };

    bool zh = h.chinese;
    auto tr = [zh](char const* cn, char const* en) { return zh ? cn : en; };
    number({12,18},std::to_string(h.fps),18,0x6d9e85_rgb);
    label({354,32},tr("关卡","Stage"),21,cream,0);
    number({422,32},std::format("{}/7",h.stage),22,gold);
    for (int i = 0; i < endlessStage; ++i) {
        box({361+i*16,68},8,0,i<h.stage ? 0x997429_rgb : 0x202a2d_rgb);
        boxes.back().radians = quarter*.5f;
    }
    auto score = [&](float x, std::string_view name, int value, RGBA8 tint) {
        label({x,32},name,22,cream,0);
        auto text = std::format("{:03}",value);
        number({x,68},text,std::min(36.f,80*32.f/(18*text.size())),tint);
    };
    label({492,32},tr("等级","Level"),22,cream,0);
    label({492,68},"Lv.",29,cream,0);
    number({534,68},std::to_string(h.level),32,cream);
    label({606,32},tr("蛇身长度","Length"),22,cream,0);
    number({606,68},std::format("{:02}/{:02}",h.length,b.Goal()),32,0x6d9e85_rgb);
    score(826,tr("得分","Score"),h.score,cream);
    score(984,tr("最高分","Best"),h.best,gold);
    for (int i = 0; i < 2; ++i) {
        XY pos{1138+72*i,52};
        int key = i ? English : Chinese;
        bool active = zh == (i == 0), hover = h.hover == key;
        flagQuads[i].Fill({uint16_t(i*54),uint16_t(hover ? 72 : active ? 36 : 0),54,36},Screen(pos),scale);
        if (active || hover) box(pos,{62,44},0,xx::RGBA8_Zero,hover ? cream : mint,2);
        hit(key,pos,{64,46});
    }

    bool menu = h.mode == Mode::Paused;
    bool ready = h.mode == Mode::Ready, lost = h.mode == Mode::Lost, cleared = h.mode == Mode::Cleared;
    bool playing = h.mode == Mode::Playing;
    auto action = ready ? tr("开始","Start") : lost ? tr("重试","Retry") : cleared ? tr("下一关","Next stage") :
                  playing ? tr("暂停","Freeze") : tr("继续","Resume");
    auto shortcut = [&](int key, float x, float width, std::string_view name, std::string_view text, RGBA8 color = cream) {
        if (!menu) hit(key,{x+width*.5f,764},{width,46});
        bool hover = !menu && h.hover == key;
        bool rewind = key == GLFW_KEY_Q;
        float w = rewind && !h.pad ? 62.f : name.size() == 1 ? 28.f : name == "Esc" ? 48.f : 68.f;
        float content = w+12+(zh ? text.size()/3*20.f : text.size()*10.f)+(rewind ? (zh ? 150.f : 176.f) : 0.f);
        x += (width-content)*.5f;
        auto cap = [&](float left, float span, std::string_view keyName) {
            box({left+span*.5f,764},{span,30},h.pad ? 14.f : 0.f,hover ? 0x082820_rgb : ink,hover ? mint : muted,1);
            label({left+span*.5f,763},keyName,19,hover ? mint : cream);
        };
        if (rewind && !h.pad) { cap(x,28,"E"); cap(x+34,28,"Q"); }
        else cap(x,w,name);
        label({x+w+12,764},text,20,hover ? mint : color,0);
        if (rewind) {
            label({x+content-(zh ? 136 : 144),764},tr("剩余步数","Steps left"),19,muted,0);
            number({x+content-44,764},std::to_string(h.history),21,h.history ? 0x6d9e85_rgb : cream);
        }
    };
    constexpr int dirs[]{GLFW_KEY_A,GLFW_KEY_W,GLFW_KEY_S,GLFW_KEY_D};
    constexpr XY positions[]{{67,777},{93,751},{93,777},{119,777}};
    if (menu && h.confirm >= 0) {
        shortcut(GLFW_KEY_ENTER,435,220,h.pad ? "A" : "Enter",tr("确认","Confirm"));
        shortcut(GLFW_KEY_ESCAPE,655,180,h.pad ? "B" : "Esc",tr("取消","Cancel"));
    } else {
        for (int i = 0; i < 4; ++i) {
            hit(dirs[i],positions[i],26);
            box(positions[i],26,0,ink,h.hover == dirs[i] ? mint : muted,1);
            label(positions[i],std::string_view("AWSD").substr(i,1),16,cream);
        }
        bool freeze = playing || h.mode == Mode::Frozen;
        auto space = tr("空格","Space");
        if (freeze || menu) shortcut(GLFW_KEY_ESCAPE,170,freeze ? 170.f : 250.f,h.pad ? "B" : "Esc",menu ? tr("关闭","Back") : tr("菜单","Menu"));
        if (!menu) shortcut(GLFW_KEY_SPACE,freeze ? 340.f : 170.f,freeze ? 200.f : 250.f,
            h.pad ? (freeze ? "X" : "B") : space,action,freeze ? mint : cream);
        shortcut(GLFW_KEY_F,freeze ? 540.f : 420.f,freeze ? 190.f : 250.f,h.pad ? "Y" : "F",h.fullscreen ? tr("窗口","Windowed") : tr("全屏","Fullscreen"));
        shortcut(GLFW_KEY_P,freeze ? 730.f : 670.f,freeze ? 190.f : 250.f,h.pad ? "Select" : "P",tr("截图","Screenshot"));
        shortcut(GLFW_KEY_Q,920,340,h.pad ? "A" : "E Q",tr("时光倒流","Rewind"));
    }

    if (h.saveFailed) label({640,95},tr("保存失败","Save failed"),18,coral);
    if (ready) {
        float width = h.pad ? 208.f : zh ? 246.f : 354.f;
        float y = 571;
        for (int i = 0; i < b.stage; ++i) {
            auto tree = Center(b.trees[i]);
            if (std::abs(tree.x-640) < width*.5f+62 && std::abs(tree.y-571) < 92) y = 261;
        }
        XY p{640,y};
        hit(GLFW_KEY_SPACE,p,{width,60});
        box(p,{width,60},8,0x030a10_rgb,h.hover == GLFW_KEY_SPACE ? mint : 0x193d36_rgb,2);
        for (int i = 0; i < 18; ++i) box(p.Add(19-width*.5f+i,0),{1,24-i*1.3f},0,0x669548_rgb);
        label(p.AddX(15),h.pad ? tr("B    开始","B    Start") : tr("按 空格 开始","Press Space to start"),zh ? 32.f : 29.f,cream);
    } else if (lost || cleared) {
        XY p{640,b.head/cols < rows/2 ? 569 : 263};
        box(p,{452,174},14,0x0c1928_rgb,cleared ? mint : coral,2);
        label(p.AddY(-36),cleared ? tr("关卡通过","Stage cleared") : tr("游戏结束","Game over"),40,cleared ? mint : coral);
        button(GLFW_KEY_SPACE,p.Add(-96,37),{194,48},std::format("{}   {}",h.pad ? "B" : tr("空格","Space"),action),true,19);
        button(GLFW_KEY_Q,p.Add(96,37),{164,48},std::format("{}   {}",h.pad ? "A" : "Q",tr("回退","Rewind")));
    } else if (menu) {
        buttons.clear();
        panelBox = boxes.size();
        panelLabel = labels.size();
        if (!h.preview) box({640,400},{1280,800},0,0x000000a8_rgba);
        constexpr auto paper = 0x8f968a_rgb, green = 0x349971_rgb, line = 0x132a31_rgb;
        constexpr auto panel = 0x040912_rgb, dim = 0x4f626c_rgb, dark = 0x020308_rgb;
        constexpr auto red = 0x992d35_rgb, amber = 0x997429_rgb;
        constexpr auto on = 0x6d9e85_rgb, off = 0xa09369_rgb;
        box({640,400},{760,456},16,h.confirm >= 0 ? 0x010302_rgb : panel,0x1e5e45_rgb,2);
        if (h.confirm >= 0) {
            bool restart = h.confirm == Restart, defaults = h.confirm == Defaults;
            box({640,416},{680,264},14,panel,dim,2);
            label({640,340},restart ? tr("确定重新开始游戏？","Restart the game?") : defaults ?
                tr("确定恢复默认值？","Restore defaults?") : tr("确定退出游戏？","Exit the game?"),34,paper);
            label({640,404},restart ? tr("本局进度和时光倒流记录将被清空。","This clears your progress and rewind history.") : defaults ?
                tr("将全部四个滑块恢复为默认值。","Reset all four sliders to their defaults.") :
                h.saveFailed ? tr("保存失败","Save failed") : tr("游戏进度将自动保存。","Your progress will be saved."),zh ? 28.f : 25.f,amber);
            auto choice = [&](int key, XY pos, std::string_view caption, bool selected) {
                hit(key,pos,{232,58});
                box(pos,{232,58},0,selected ? green : dark,h.hover == key || selected ? green : dim,2);
                label(pos,caption,26,selected ? dark : paper);
            };
            choice(Cancel,{505,484},tr("取消","Cancel"),!h.accept);
            choice(Confirm,{775,484},restart ? tr("重新开始游戏","Restart game") : defaults ? tr("恢复","Restore") : tr("退出","Exit"),h.accept);
            return;
        }

        box({839,436},{358,380},14,0x071219_rgb);
        box({839,423},{358,354},0,0x071219_rgb);
        box({640,245},{756,2},0,line);
        box({660,428},{2,368},0,line);
        for (float x : {304.5f,321.5f}) box({x,208},{9,30},0,green);
        label({344,208},tr("已暂停","Paused"),34,green,0);
        auto keycap = [&](float x, float w, std::string_view text, RGBA8 color) {
            box({x,208},{w,30},h.pad ? 15.f : 0.f,h.pad ? color : dark,h.pad ? color : dim,1.5f);
            label({x,208},text,18,h.pad ? dark : paper);
        };
        if (h.pad) {
            keycap(748,30,"A",green);
            keycap(892,30,"B",red);
        } else {
            keycap(645,62,"Enter",dim);
            keycap(720,72,"Space",dim);
            keycap(899,46,"Esc",dim);
        }
        hit(GLFW_KEY_ENTER,{h.pad ? 785 : 716,208},{h.pad ? 118 : 216,42});
        hit(GLFW_KEY_ESCAPE,{930,208},{120,42});
        label({h.pad ? 772 : 768,208},tr("确认","Confirm"),21,h.hover == GLFW_KEY_ENTER ? green : paper,0);
        label({h.pad ? 916 : 930,208},tr("关闭","Back"),21,h.hover == GLFW_KEY_ESCAPE ? green : paper,0);

        constexpr std::string_view captionsZh[]{"重新开始游戏","安全模式","画面亮度","移动速度","音效音量","音乐音量",
                                                "全屏","声音","垂直同步","HDR","退出游戏","恢复默认值"};
        constexpr std::string_view captionsEn[]{"Restart game","Safety mode","Brightness","Speed","Effects volume","Music volume",
                                                "Fullscreen","Sound","VSync","HDR","Exit game","Restore defaults"};
        auto captions = zh ? captionsZh : captionsEn;
        for (int i = 0; i < ItemCount; ++i) {
            bool left = i < Fullscreen, slider = IsSlider(i);
            XY p{left ? 460 : 840,279+i%Fullscreen*60};
            float w = left ? 320.f : 280.f;
            bool selected = h.focus && h.selected == i, hover = h.hover == MenuFirst+i;
            if (selected) {
                XY size = slider ? XY{368,54} : XY{w+24,50};
                box(p,size,5,0x031c20_rgb,green,2);
                box(p.AddX(3-size.x*.5f),{6,size.y-4},2,green);
            }
            if (slider) {
                int value = i == Brightness ? h.brightness : i == Speed ? h.speed : i == Effects ? h.effects : h.music;
                auto tint = i == Speed ? amber : i == Music ? red : green;
                auto tone = i == Speed ? off : i == Music ? 0xc6857b_rgb : on;
                label(p.Add(-160,-11),captions[i],22,paper,0);
                number(p.Add(160,-11),i == Speed ? std::format("{:.2f}x",value/100.f) : std::format("{}%",value),22,tone,1);
                if (selected) {
                    label(p.AddX(-174),"<",19,paper);
                    label(p.AddX(174),">",19,paper);
                }
                auto track = Track(i);
                int thumb = track.Thumb(value);
                int mark = track.Thumb(i == Speed ? value*b.Pace()/100 : track.initial);
                p.y += 10;
                hit(MenuFirst+i,p,{340,28});
                box(p,{320,6},3,0x21292e_rgb);
                if (thumb > -160) box(p.AddX((thumb-160)*.5f),{160+thumb,6},3,tint);
                for (int j = 0; j < 3; ++j) box(p.Add(mark,7+j),{3+2*j,1},0,tint);
                box(p.AddX(thumb),{16,20},4,hover ? tone : paper);
                box(p.AddX(thumb),{4,10},0,dark);
            } else if (i == Restart || i == Exit || i == Defaults) {
                XY size{w,i == Restart ? 34 : 42};
                hit(MenuFirst+i,p,size);
                bool active = selected || hover;
                auto tint = i == Exit ? red : i == Restart && !active ? amber : green;
                auto border = active ? tint : i == Exit ? 0x631c21_rgb : i == Restart ? 0x634b19_rgb : 0x206348_rgb;
                box(p,size,8,active ? (i == Exit ? 0x27090d_rgb : 0x071e15_rgb) : 0x030d13_rgb,border,1.5f);
                label(p,captions[i],21,active || i == Restart ? paper : tint);
            } else {
                bool enabled = i == Safety ? h.safety : i == Fullscreen ? h.fullscreen : i == Sound ? !h.mute : i == VSync ? h.vsync : h.hdr;
                bool unavailable = i == Hdr && !h.hdrAvailable;
                if (!unavailable) hit(MenuFirst+i,p,{w,34});
                label(p.AddX(-w/2),captions[i],22,hover ? green : paper,0);
                auto badge = p.AddX(w/2-37);
                box(badge,{74,32},16,unavailable ? 0x132129_rgb : enabled ? 0x071e15_rgb : 0x1e1505_rgb);
                label(badge,unavailable ? tr("不可用","N/A") : enabled ? tr("开","On") : tr("关","Off"),20,unavailable ? paper : enabled ? on : off);
            }
        }
    }
}

void View::Draw() {
    auto extra = exposure.colorMult == 1 ? nullptr : &exposure;
    auto alloc = [&](xx::Texture& tex, int count) {
        return xx::GameBase::instance->Quad().Alloc(&tex,count,xx::QuadMode::Normal,xx::QuadAnchorMode::Center,extra);
    };
    auto submit = [&](xx::Texture& tex, auto const& quads) {
        if (!quads.empty()) std::copy(quads.begin(),quads.end(),alloc(tex,int(quads.size())));
    };
    *alloc(canvas,1) = board;
    submit(canvas,icons);
    submit(font,logo);
    submit(flags,flagQuads);
    scissor.DirectDrawTo(clipOrigin,clipSize,[&] {
        for (int row = 0; row < rows; ++row) {
            grass.Draw(row,extra);
            submit(shells,shellQuads[row]);
            submit(atlas,occupants[row]);
        }
        grass.Draw(rows,extra);
    });
    submit(atlas,sprites);
    for (auto& p : pickups) if (p.age < 720) p.text.DrawCached();
    auto& q = xx::GameBase::instance->Quad();
    auto layer = [&](size_t firstBox, size_t endBox, size_t firstLabel, size_t endLabel) {
        for (size_t i = firstBox; i < endBox; ++i) {
            auto& box = boxes[i];
            q.DrawRoundRect(box.pos,box.size,box.radius,box.fill,box.width,box.edge,.5f,box.radians,exposure.colorMult);
        }
        for (size_t i = firstLabel; i < endLabel; ++i) labels[i].DrawCached();
    };
    layer(0,panelBox,0,panelLabel);
    layer(panelBox,boxes.size(),panelLabel,labels.size());
}

} // namespace snake
