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
};

struct Scene {
    std::unordered_map<std::string,std::vector<Frame>> clips;
    std::unordered_map<std::string,Frame> tiles;
    std::vector<Sprite> drawList;

    void read(std::istream& in);
    void compose(Game const& game);
private:
    void put(Frame const& f, float x, float y, bool flip=false, unsigned color=0xffffff, float zoom=1);
    void pic(std::string const& name, int frame, float x, float y, bool flip=false, unsigned color=0xffffff);
    void box(int x, int y, int w, int h, unsigned color);
    void text(std::string const& s, int x, int y, unsigned color=0xffffff, float scale=1);
    void center(std::string const& s, int y, unsigned color=0xffffff, float scale=1);
    void hud(Game const& g);
    void character(Hero hero, Player const& p, float x, float y, int t, bool dead=false, bool swim=false);
    void world(Game const& g);
    void actor(Actor const& a, Game const& g);
    void projectile(Shot const& s, Game const& g);
};
}
