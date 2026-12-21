#include "xx_gamebase.h"
#include "scene.h"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace smc;
void check(bool ok, char const* name) {
    if (!ok) throw std::runtime_error(name);
}
int main(int argc,char** argv) try {
    Game g;
    Scene scene;
    std::ifstream levels(SMC_ASSETS "levels.txt"), frames(SMC_ASSETS "frames.txt");
    g.read(levels);
    scene.read(frames);
    auto capture = [&](char const* name) {
        scene.compose(g);
        if (argc<2) return;
        std::ofstream out(std::string(argv[1])+"/"+name+".txt");
        for (auto& s : scene.drawList)
            out<<s.u<<' '<<s.v<<' '<<s.w<<' '<<s.h<<' '<<s.x<<' '<<s.y<<' '<<s.sx<<' '<<s.sy<<' '<<s.rgb<<'\n';
    };
    check(g.screen == Screen::Title && g.areas.size() == 61, "initial state");
    capture("title");
    g.tick({.enter=true});
    check(g.screen == Screen::Select, "title to select");
    g.tick({});
    capture("select");
    g.tick({.enter=true});
    check(g.screen == Screen::Ready, "select to ready");
    g.tick({});
    capture("ready");
    g.tick({.enter=true});
    g.tick({});
    check(g.screen==Screen::Playing && g.player.grounded,"start");
    check(g.room.stage == 0 && g.room.id == 'a' && g.player.x > 0, "first room");
    capture("start");
    auto startX = g.player.x;
    for (int i=0;i<20;++i) g.tick({.right=true});
    check(g.player.x > startX, "walk right");
    g.tick({});
    auto startY = g.player.y;
    g.tick({.jump=true});
    check(!g.player.grounded && g.player.y < startY, "jump");
    for (int i=0;i<40;++i) g.tick({.right=true});
    capture("run");
    for (auto const& area : g.areas) {
        g.stage = area.stage;
        g.enterRoom(area.id);
        g.page(Screen::Playing);
        for (int col=0;col<area.columns;col+=8) {
            g.camera = float(col*32);
            scene.compose(g);
        }
    }
    std::cout<<"OK: "<<g.areas.size()<<" rooms\n";
} catch (std::exception const& e) { std::cerr<<e.what()<<'\n'; return 1; }

