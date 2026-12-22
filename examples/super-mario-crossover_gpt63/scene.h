#pragma once
#include "game.h"
#include <unordered_map>

namespace smc {
struct Frame {
    int u{}, v{}, w{}, h{}, x{}, y{};
};
struct Sprite {
    int u,v,w,h,x,y;
    float sx,sy;
    unsigned rgb;
    unsigned char alpha = 255;
};

struct Scene {
    std::unordered_map<std::string,std::vector<Frame>> clips;
    std::unordered_map<std::string,Frame> tiles;
    std::vector<Sprite> drawList;
    size_t heroBegin{}, heroEnd{};
    std::unordered_map<std::string,std::unordered_map<std::string,int>> labels;

    void read(std::istream& in);
    void compose(Game const& game, bool gamepad=false);
private:
    void put(Frame const& f, float x, float y, bool flip=false, unsigned color=0xffffff, float zoom=1);
    void pic(std::string const& name, int frame, float x, float y, bool flip=false, unsigned color=0xffffff);
    void box(int x, int y, int w, int h, unsigned color);
    void text(std::string const& s, int x, int y, unsigned color=0xffffff, float scale=1);
    void center(std::string const& s, int y, unsigned color=0xffffff, float scale=1);
    void stageHero(Hero hero, int power, float x, float y, bool left, int walk, int wind, Selection const* choice = nullptr, int elapsed = 0, float ox = 0);
    void title(Game const& g, bool gamepad);
    void select(Game const& g);
    void hud(Game const& g);
    void character(Hero hero, Player const& p, float x, float y, int t, bool dead=false, bool swim=false, bool onPole=false, bool black=false, bool pipe=false);
    void world(Game const& g);
    void actor(Actor const& a, Game const& g);
    void projectile(Shot const& s, Game const& g);
};
}
