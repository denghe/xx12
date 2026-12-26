#pragma once
#include "game.h"
#include "simulation.h"
#include "xx_bmtext.h"

namespace snake {

enum MenuItem { Continue, Safety, Speed, Sound, Fullscreen, Restart, Exit, ItemCount };
enum Click { MenuFirst = GLFW_KEY_LAST + 1, Slower = MenuFirst + ItemCount, Faster, Cancel, Confirm };

struct View {
    struct Hud {
        Mode mode{};
        int stage{}, level{}, length{}, score{}, best{}, speed{}, history{};
        bool safety{}, mute{}, fullscreen{}, pad{};
        int hover{}, selected{}, confirm{-1};
        bool accept{};
        bool operator==(Hud const&) const = default;
    };
    void Init();
    void Layout(Game& game);
    int Hit(xx::XY mouse) const;
    void Prepare(Game& game, Simulation const& sim, Hud hud, int ms);
    void Draw();
    void Pickup(int cell, Tier tier);
    void ClearEffects();

private:
    struct Box {
        xx::XY pos, size;
        float radius, width;
        xx::RGBA8 fill, edge;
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
    xx::Texture canvas, atlas, font;
    xx::Shader_QuadData board;
    std::vector<xx::Shader_QuadData> sprites, icons, logo;
    std::vector<Box> boxes;
    std::vector<Button> buttons;
    std::vector<xx::BMText> labels;
    std::optional<Hud> displayed;

    xx::XY Screen(xx::XY p) const { return origin + p * scale; }
    void BuildHud(Game& game, Board const& b, Hud const& hud);
    void PrepareBoard(Simulation const& sim);
};

} // namespace snake
