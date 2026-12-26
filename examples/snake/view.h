#pragma once
#include "game.h"
#include "simulation.h"
#include "menu.h"
#include "grass.h"
#include "xx_scissor.h"
#include "xx_bmtext.h"
#include "xx_stbimage.h"

namespace snake {

enum Click { MenuFirst = GLFW_KEY_LAST + 1, Cancel = MenuFirst + ItemCount, Confirm, Chinese, English };

struct View {
    struct Hud {
        Mode mode{};
        int stage{}, level{}, length{}, score{}, best{}, speed{}, history{};
        bool safety{}, mute{}, fullscreen{}, pad{};
        bool vsync{}, hdr{}, hdrAvailable{}, preview{};
        int brightness{100}, effects{100}, music{20};
        int hover{}, selected{}, confirm{-1};
        bool accept{}, chinese{}, focus{}, saveFailed{};
        int fps{};
        bool operator==(Hud const&) const = default;
    };
    void Init(uint32_t seed);
    void Layout(Game& game);
    int Hit(xx::XY mouse) const;
    int SliderX(xx::XY mouse) const { return std::lround((mouse.x-origin.x)/scale - 460); }
    void Prepare(Game& game, Simulation const& sim, Hud hud, int ms);
    void Draw();
    void Pickup(int cell, Tier tier);
    void ClearEffects();

private:
    struct Box {
        xx::XY pos, size;
        float radius, width;
        xx::RGBA8 fill, edge;
        float radians{};
    };
    struct Button { int key; xx::XY center, half; };
    struct Popup {
        int cell{}, age{720};
        Tier tier{};
        xx::BMText text;
    };
    std::array<Popup,24> pickups;
    int cursor{}, lossAge{};
    uint64_t clock{};
    xx::XY origin;
    float scale{};
    xx::Texture canvas, atlas, font, shells, flags;
    xx::Shared<xx::BMFont> numbers;
    Grass grass;
    xx::Scissor scissor;
    xx::XY clipOrigin, clipSize;
    std::array<xx::Shader_QuadData,2> flagQuads;
    xx::Shader_QuadExtra exposure;
    struct Shell {
        int cell;
        uint8_t links, broken, id;
        bool edible, skull;
        bool operator==(Shell const&) const = default;
    };
    xx::STBImage art, materials;
    std::vector<Shell> skin, pending;
    using Quads = std::vector<xx::Shader_QuadData>;
    std::array<Quads,rows> shellQuads, occupants;
    xx::Shader_QuadData board;
    Quads sprites, icons, logo;
    std::vector<Box> boxes;
    size_t panelBox{}, panelLabel{};
    std::vector<Button> buttons;
    std::vector<xx::BMText> labels;
    std::optional<Hud> displayed;

    xx::XY Screen(xx::XY p) const { return origin + p * scale; }
    void BuildHud(Game& game, Board const& b, Hud const& hud);
    void PrepareBoard(Simulation const& sim);
    void PrepareShells();
};

} // namespace snake
