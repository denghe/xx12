#include "view.h"
#include "xx_stbimage.h"

namespace snake {
namespace {
using namespace xx::literals;
using xx::XY;
using xx::RGBA8;
constexpr RGBA8 mint = 0x63ffc2_rgb, gold = 0xffc751_rgb, cream = 0xf0fae8_rgb;
constexpr RGBA8 muted = 0x9bb4c7_rgb, coral = 0xff6879_rgb, ink = 0x0c1522_rgb;
constexpr RGBA8 palette[]{0xffffff_rgb,0x69ff3b_rgb,0x429cff_rgb,0xc455ff_rgb,0xff911c_rgb,0xff3647_rgb};
constexpr float quarter = std::numbers::pi_v<float> * .5f;
constexpr int tile = 64, sheetWidth = 16 * tile;
constexpr int appleRow = 14, shellRow = appleRow + 12;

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

// Bake the six apple palettes and two kinds of shell once. No per-pixel
// game shader or material lookup is needed during play.
xx::Texture MakeAtlas() {
    xx::STBImage src, mask;
    src.Fill(Resource(L"SPRITES"));
    mask.Fill(Resource(L"MATERIALS"));
    if (src.w != sheetWidth || src.h != sheetWidth || src.comp != 4 || mask.comp != 4 || mask.Size() != src.Size())
        throw std::runtime_error("Invalid Snake atlas");
    constexpr int height = (shellRow+2)*tile;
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
                pixels[i + (appleRow-7 + 2*level)*tile*sheetWidth] = xx::Premultiply(c,1.f);
            }
        } else if (row != 13 && row != 9 && (mask.At(i).a || mask.At(i).r)) {
            p.r = p.b = p.g;
        }
        pixels[i] = xx::Premultiply(p,1.f);
    }
    for (unsigned links = 1; links < 16; ++links) {
        auto [row,turn] = BodyShape(links);
        for (int y = 0; y < tile; ++y) for (int x = 0; x < tile; ++x) {
            auto p = src.At((row*tile+y)*sheetWidth+x);
            if (!p.a) continue;
            int dst = (shellRow*tile+y)*sheetWidth+links*tile+x;
            int pattern = ((x/6)*29 + (y/6)*11 + (x/6)*(y/6)*7) % 13;
            auto c = pattern < 3 ? 0xf3db37_rgb : p.g > 220 ? 0x60594a_rgb : 0x292630_rgb;
            pixels[dst] = xx::Premultiply(c,p.a / 255.f);
            auto gray = uint8_t(52 + p.g * 3 / 4);
            pixels[dst+tile*sheetWidth] = xx::Premultiply({gray,gray,gray,p.a},1.f);
        }
    }
    constexpr unsigned skull[]{0x07c,0x0fe,0x1ff,0x199,0x199,0x1ef,0x0fe,0x054,0x054};
    for (int y = 0; y < 9; ++y) for (int x = 0; x < 9; ++x)
        pixels[(shellRow*tile+y)*sheetWidth+x] = (skull[y] & (1<<x)) ? 0xffef2e_rgb : 0x201e22_rgb;
    return xx::LoadTexture(pixels.data(),sheetWidth,height,xx::TextureFormat::RGBA8);
}
} // namespace

void View::Init() {
    canvas = xx::LoadTexture(Resource(L"CANVAS"));
    atlas = MakeAtlas();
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
    board.Fill({40,104,1200,624},Screen({640,416}),scale);
    icons.clear();
    icons.emplace_back().Fill({46,14,48,44},Screen({70,52}),scale);
    icons.emplace_back().Fill({1098,18,41,36},Screen({1005,52}),scale);
    icons.emplace_back().Fill({328,17,2,38},Screen({330,52}),{scale,1.3f*scale});
    logo.clear();
    int index{};
    for (char c : std::string_view("CPU SNAKE")) {
        if (c != ' ') logo.emplace_back().Fill({uint16_t(c%16*6),uint16_t(c/16*8),5,7},
            Screen({115 + index*24,52}),scale*4,0,index < 3 ? mint : cream);
        ++index;
    }
    displayed.reset();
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
    p.text.SetEx(xx::GameBase::instance->uiDefaults.font, std::format("+{}",1<<tier),{},26,palette[tier]);
}

void View::PrepareBoard(Simulation const& sim) {
    auto& b = sim.board;
    sprites.clear();
    auto loop = [&](int n, int fps) { return int(clock*fps/1000%n); };
    auto add = [&](int row, int frame, XY pos, float size = 36, int turn = 0, RGBA8 color = xx::RGBA8_White) {
        sprites.emplace_back().Fill(Frame(row,frame),Screen(pos),size*scale/tile,turn*quarter,color);
    };
    add(7,loop(12,12),{811,52},40);
    for (int j = 0; j < b.stage; ++j) add(13,loop(16,8),Center(b.trees[j]),108);
    auto& meal = pickups[(cursor + pickups.size()-1)%pickups.size()];
    bool glint = clock % 3000 >= 2250;
    for (int i = 0; i < cellCount; ++i) {
        auto& c = b.cells[i];
        if (c.kind == Kind::Apple) {
            add(appleRow+2*c.tier+int(glint),loop(12,glint ? 16 : 12),Center(i));
        } else if (c.kind == Kind::Skin) {
            add(shellRow+int(!c.decay),c.links,Center(i),36,BodyShape(c.links).turn);
            if (c.decay && c.age%3 == 2)
                sprites.emplace_back().Fill({0,shellRow*tile,9,9},Screen(Center(i)),2*scale);
        } else if (c.kind == Kind::Body) {
            RGBA8 color = b.stage == endlessStage ? palette[(c.age+loop(6,5))%6] : palette[b.stage-1];
            if (b.stage == 1) color = {uint8_t(151 + 104*c.age/b.length),244,255,255};
            if (i == b.head) {
                int row = sim.mode == Mode::Lost ? 3 : meal.age < 400 ? 2 : sim.mode == Mode::Ready ? 0 : 1;
                int frame = row == 3 ? lossAge*16/1000 : row == 2 ? meal.age/50 : loop(8,row ? 12 : 8);
                add(row,frame,Center(i),36,b.direction,color);
            } else {
                auto [row,turn] = BodyShape(b.Links(i));
                add(row,(loop(8,12)+b.length-c.age)%8,Center(i),36,turn,color);
            }
        }
    }
    for (auto& p : pickups) {
        if (p.age >= 720) continue;
        float t = p.age/720.f;
        if (p.age < 500) add(9,p.age*24/1000,Center(p.cell));
        auto pos = Center(p.cell);
        pos.x = std::clamp(pos.x,74.f,1206.f);
        pos.y += (pos.y < 200 ? 1 : -1) * (26 + 48*t*(2-t));
        p.text.pos = Screen(pos);
        p.text.scale = scale;
        p.text.color = xx::Premultiply(palette[p.tier],1-t*t);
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
    hud.fullscreen = game.isFullScreen;
    if (sim.mode != Mode::Frozen) {
        clock += ms;
        for (auto& p : pickups) if (p.age < 720) p.age += ms;
    }
    lossAge = sim.mode == Mode::Lost ? std::min(999,lossAge+ms) : 0;
    if (!displayed || *displayed != hud) {
        BuildHud(game,b,hud);
        displayed = hud;
    }
    PrepareBoard(sim);
}

void View::BuildHud(Game& game, Board const& b, Hud const& h) {
    boxes.clear();
    labels.clear();
    buttons.clear();
    auto label = [&](XY at, std::string_view text, float size, RGBA8 color = cream, float anchor = .5f) {
        labels.emplace_back().SetEx(game.uiDefaults.font,text,Screen(at),size*scale,color,{anchor,.5f});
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

    label({362,31},h.stage == endlessStage ? "无尽" : "关卡",20,muted,0);
    label({432,31},std::format("{} / 7",h.stage),21,gold,0);
    for (int i = 0; i < endlessStage; ++i) box({369+i*17,70},11,2,i<h.stage ? gold : 0x344652_rgb);
    auto stat = [&](float x, std::string_view name, std::string_view value, RGBA8 tint) {
        label({x,30},name,19,muted,0);
        label({x,67},value,30,tint,0);
    };
    stat(520,"等级",std::format("{}",h.level),cream);
    stat(628,"长度",std::format("{} / {}",h.length,b.Goal()),mint);
    stat(846,"得分",std::to_string(h.score),cream);
    stat(1040,"最高分",std::to_string(h.best),gold);
    stat(1173,"速度",std::format("{:.1f}x",h.speed/100.f),mint);

    bool menu = h.mode == Mode::Paused;
    bool ready = h.mode == Mode::Ready, lost = h.mode == Mode::Lost, cleared = h.mode == Mode::Cleared;
    bool playing = h.mode == Mode::Playing;
    auto action = ready ? "开始" : lost ? "重试" : cleared ? "下一关" : playing ? "暂停" : "继续";
    auto shortcut = [&](int key, float x, float width, std::string_view name, std::string_view text, RGBA8 color = cream) {
        if (!menu) hit(key,{x+width*.5f,764},{width,46});
        bool hover = !menu && h.hover == key;
        float w = std::max(32.f,float(name.size())*12+16);
        box({x+w*.5f,764},{w,34},5,hover ? 0x1f5048_rgb : 0x203243_rgb,hover ? mint : 0x465c6e_rgb,1.5f);
        label({x+w*.5f,763},name,17,hover ? mint : cream);
        label({x+w+12,764},text,19,hover ? mint : color,0);
    };
    constexpr int dirs[]{GLFW_KEY_A,GLFW_KEY_W,GLFW_KEY_S,GLFW_KEY_D};
    constexpr XY positions[]{{61,777},{90,748},{90,777},{119,777}};
    for (int i = 0; i < 4; ++i) button(dirs[i],positions[i],26,std::string_view("AWSD").substr(i,1),false,15);
    label({148,764},h.safety ? "按住移动" : "转向",19,cream,0);
    shortcut(GLFW_KEY_SPACE,255,175,h.pad ? (playing || h.mode == Mode::Frozen ? "X" : "B") : "Space",action,mint);
    if (!ready && !lost && !cleared) shortcut(GLFW_KEY_ESCAPE,443,132,h.pad ? "B" : "Esc","菜单");
    shortcut(GLFW_KEY_TAB,595,220,"Tab",h.safety ? "安全模式 开" : "安全模式 关",h.safety ? mint : cream);
    shortcut(GLFW_KEY_F,831,110,"F","全屏");
    shortcut(GLFW_KEY_Q,967,270,h.pad ? "A" : "Q / E",std::format("回退   {} 步",h.history),h.history ? gold : muted);

    if (ready) {
        auto tree = Center(b.trees[0]);
        float y = std::abs(tree.x-640) < 215 && std::abs(tree.y-571) < 92 ? 261.f : 571.f;
        XY p{640,y};
        hit(GLFW_KEY_SPACE,p,{264,64});
        box(p,{264,64},10,h.hover == GLFW_KEY_SPACE ? 0x124438_rgb : 0x0c2028_rgb,0x47cb9c_rgb,2);
        label(p,h.pad ? "B    开始游戏" : "空格    开始游戏",27,mint);
    } else if (lost || cleared) {
        XY p{640,b.head/cols < rows/2 ? 569 : 263};
        box(p,{452,174},14,0x0c1928_rgb,cleared ? mint : coral,2);
        label(p.AddY(-36),cleared ? "关卡通过" : "游戏结束",40,cleared ? mint : coral);
        button(GLFW_KEY_SPACE,p.Add(-96,37),{180,48},std::format("{}   {}",h.pad ? "B" : "空格",action),true);
        button(GLFW_KEY_Q,p.Add(96,37),{164,48},h.pad ? "A   回退" : "Q   回退");
    } else if (menu) {
        buttons.clear();
        box({640,416},{1188,612},0,0x0411209b_rgba);
        if (h.confirm >= 0) {
            box({640,416},{500,214},14,0x0c1928_rgb,mint,2);
            label({640,373},h.confirm == Restart ? "确定从第一关重新开始？" : "确定退出游戏？",30);
            button(Cancel,{536,461},{176,52},"取消",!h.accept);
            button(Confirm,{744,461},{176,52},"确定",h.accept);
        } else {
            box({640,416},{452,524},14,0x0c1928_rgb,0x419380_rgb,2);
            label({640,201},"已暂停",34,mint);
            std::string_view captions[]{"返回游戏", h.safety ? "安全模式    开" : "安全模式    关", "",
                h.mute ? "声音    关" : "声音    开",h.fullscreen ? "全屏    开" : "全屏    关", "重新开始", "退出游戏"};
            for (int i = 0; i < ItemCount; ++i) {
                XY p{640,262+i*56};
                if (i == Speed) {
                    button(Slower,p.AddX(-147),{52,46},"-");
                    button(Faster,p.AddX(147),{52,46},"+");
                    button(MenuFirst+i,p,{224,46},std::format("速度    {:.1f}x",h.speed/100.f),h.selected==i);
                } else button(MenuFirst+i,p,{346,46},captions[i],h.selected==i);
            }
            label({640,646},h.pad ? "A   确认       B   返回" : "Enter   确认       Esc   返回",17,muted);
        }
    }
}

void View::Draw() {
    auto& q = xx::GameBase::instance->Quad();
    auto submit = [&](xx::Texture& tex, auto const& quads) {
        if (!quads.empty()) std::copy(quads.begin(),quads.end(),q.Alloc(&tex,int(quads.size())));
    };
    *q.Alloc(&canvas,1) = board;
    submit(canvas,icons);
    submit(font,logo);
    submit(atlas,sprites);
    for (auto& p : pickups) if (p.age < 720) p.text.DrawCached();
    for (auto& box : boxes) q.DrawRoundRect(box.pos,box.size,box.radius,box.fill,box.width,box.edge);
    for (auto& label : labels) label.DrawCached();
}

} // namespace snake
