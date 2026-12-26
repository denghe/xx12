#include "view.h"
#include <cstdio>
#include <cstdlib>

using namespace terraex;
using enum Material;

namespace {
void Check(bool ok, char const* name) {
    if (!ok) {
        std::fprintf(stderr,"FAILED: %s\n",name);
        std::exit(1);
    }
}

void Masks() {
    Terrain w;
    TileAtlas atlas;
    constexpr xx::XYi neighbours[]{{0,-1},{1,0},{0,1},{-1,0}};
    w.Set(31,31,Rock);
    for (int mask = 0; mask < 16; ++mask) {
        for (int i = 0; i < 4; ++i) {
            auto p = neighbours[i]+31;
            w.Set(p.x,p.y,mask & (1<<i) ? Iron : Cave);
        }
        w.Refresh();
        Check(w.Get(31,31).mask == mask,"cross-chunk mask");
        Check(w.Get(31,31).backdrop == 15,"excavation preserves the cave layer");
        auto rect = TileAtlas::Rect(mask);
        Check(rect.w == 8 && rect.h == 8 && rect.x >= 1 && rect.y >= 1 && rect.x+8 < atlas.width &&
              rect.y+8 < atlas.width,"atlas UV excludes extruded pixels");
        for (int y = -1; y <= 8; ++y) for (int x = -1; x <= 8; ++x) {
            if (x >= 0 && x < 8 && y >= 0 && y < 8) continue;
            int dst = (rect.y+y)*atlas.width+rect.x+x;
            int src = (rect.y+std::clamp(y,0,7))*atlas.width+rect.x+std::clamp(x,0,7);
            Check(atlas.rock[dst] == atlas.rock[src] && atlas.cave[dst] == atlas.cave[src] &&
                  atlas.ore[dst] == atlas.ore[src],"extruded RGBA edges and corners on all layers");
        }
        int filled{};
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
            auto index = (rect.y+y)*atlas.width+rect.x+x;
            bool solid = shapes[mask].Contains({(x+.5f)/8,(y+.5f)/8});
            Check(solid == bool(atlas.rock[index].a),"pixel and collision coverage agree");
            Check(solid == bool(atlas.cave[index].a),"independent cave outline");
            Check(solid || !atlas.ore[index].a,"ore lies within outline");
            if (mask == 3) Check(solid == (x >= y),"top right");
            if (mask == 6) Check(solid == (x+y >= 7),"bottom right");
            if (mask == 9) Check(solid == (x+y <= 7),"top left");
            if (mask == 12) Check(solid == (x <= y),"bottom left");
            filled += solid;
        }
        Check(filled >= 36 && (mask != 15 || filled == 64),"valid atlas frame");
    }
    auto before = w.chunks[0].revision, right = w.chunks[1].revision;
    auto diagonal = w.chunks[Terrain::cols+1].revision;
    Check(!w.Damage(31,31,3) && !w.Refresh() && w.Get(31,31).hp == 1,"partial hit");
    Check(w.chunks[0].revision > before && w.chunks[1].revision == right,"damage only changes local cache");
    Check(w.Damage(31,31,1) && w.Refresh() == 5,"exactly five dirty cells");
    Check(w.chunks[1].revision > right && w.chunks[Terrain::cols+1].revision == diagonal,"no diagonal invalidation");
    Check(w.Get(32,31).mask == 0 && w.Get(31,32).mask == 0,"both adjacent chunks refreshed");
    w.Set(32,31,Space);
    w.Refresh();
    Check(w.Get(31,31).backdrop == (Up|Down|Left),"space removes a backdrop neighbour");
    w.Set(0,0,Bedrock); w.Set(1,0,Rock);
    Check(w.Refresh() == 5 && !w.Damage(0,0,255),"deduplication, map bounds and bedrock");
}

void PixelAlignment() {
    xx::Camera camera;
    for (int scale = 16; scale <= 192; scale += 8) {
        camera.Init(1,scale,{192,128}); // corner shared by four chunks
        for (float shift : {-.51f,-.5f,-.49f,0.f,.49f,.5f,.51f}) {
            camera.offset = -xx::XY{480+shift,272-shift}/scale;
            TileGrid tiles(camera);
            auto corner = tiles.ToScreenPos({192,128});
            Check(corner == corner.Floor() && std::abs(corner.x-480-shift) <= .501f &&
                  std::abs(corner.y-272+shift) <= .501f,"terrain snaps within half a pixel");
            Check(tiles.ToScreenPos({191.5f,127.5f})+scale*.5f == corner &&
                  tiles.ToScreenPos({192.5f,128.5f})-scale*.5f == corner,"shared chunk corner");
            Check(tiles.CellAt(corner-.5f) == xx::XYi{191,127} && tiles.CellAt(corner) == xx::XYi{192,128},
                  "brush follows the displayed tile boundary");
        }
    }
}

void Contacts() {
    Contact c;
    Check(!shapes[6].Intersect({.2,.2},.41f,c),"empty side of slope");
    Check(shapes[6].Intersect({.2,.2},.45f,c) && std::abs(c.normal.x+.707107f) < .0001f &&
          std::abs(c.point.y-.5f) < .0001f,"slope projection and normal");
    Check(!shapes[15].Intersect({1.1,1.1},.13f,c),"finite segment endpoint");
    Check(shapes[0].Intersect({.5,.5},.25f,c) && c.depth > .7f,"embedded center");
    Check(!shapes[0].Contains({.05,.05}) && !shapes[1].Contains({.05,.95}),"clipped corners");

    // The ramp x+y=64 passes through a corner shared by four chunks.
    Terrain w;
    for (int y = 27; y < 37; ++y) for (int x = 27; x < 37; ++x)
        if (x+y >= 63) w.Set(x,y,Rock);
    w.Refresh();
    for (int i = -128; i <= 128; ++i) {
        float x = 32+i/64.f;
        xx::XY point{x,64-x}, normal{-.70710678f,-.70710678f};
        w.Contacts(point+normal*.26f,.25f,[](int,int,Contact) { Check(false,"no invisible ramp wall"); });
        Contact deepest;
        w.Contacts(point+normal*.24f,.25f,[&](int,int,Contact hit) {
            if (hit.depth > deepest.depth) deepest = hit;
        });
        Check(std::abs(deepest.depth-.01f) < .00001f && Dot(deepest.normal,normal) > .9999f,
              "continuous ramp contact through joins");
    }
}

void StationaryDrill() {
    Terrain w;
    Ship s;
    w.Generate();
    s.Spawn();
    auto start = s.pose.position;
    auto p = Terrain::landing+xx::XYi{4,12};
    auto& t = w.Get(p.x,p.y);
    Check(t.mask == (Down|Left) && t.hp == 4,"landing contact is a slope");
    for (int i = 0; i < 3*Ship::hitInterval; ++i) {
        s.Tick(w,{0,0,true});
        Check(t.hp == 3-i/Ship::hitInterval && s.mined == 0,"drill hit cadence");
    }
    s.Tick(w,{0,0,true});
    Check(s.mined == 1 && s.pose.position == start && t.type == Cave && !t.mask && t.backdrop == 15,
          "stationary drill exposes the intact backdrop");
    Check(w.Get(p.x-1,p.y).mask == (Up|Down|Left),"immediate neighbour change after breaking");
    w.Set(p.x,p.y,Bedrock);
    w.Refresh();
    for (int i = 0; i < 60; ++i) s.Tick(w,{0,0,true});
    Check(t.type == Bedrock && t.hp == 255 && s.mined == 1,"drill cannot break bedrock");
}

void Mining() {
    Terrain w;
    Ship s;
    w.Generate();
    s.Spawn();
    auto p = Terrain::landing+xx::XYi{13,5};
    constexpr int ledge[]{6,14,14,14,12};
    for (int i = 0; i < 5; ++i) Check(w.Get(p.x+i,p.y).mask == ledge[i],"three-cell ledge");
    Check(w.Get(p.x-1,p.y+1).mask == 6 && w.Get(p.x+5,p.y+1).mask == 12,"two-step slopes");
    auto start = s.pose.position;
    for (int i = 0; i < 120; ++i) s.Tick(w,{});
    Check(s.mined == 0 && s.pose.position == start,"idle at landing");
    for (int i = 0; i < 480; ++i) {
        s.Tick(w,{1});
        for (auto circle : Ship::hull) {
            w.Contacts(s.pose.position+s.pose.Forward()*circle.offset,circle.radius,
                       [](int,int,Contact h) { Check(h.depth < .001f,"hull stays clear"); });
        }
    }
    Check(s.mined > 3 && s.pose.position.x < start.x-2,"drill moves through terrain");
    int count = s.minerals;
    for (int x = 20; x <= 45; ++x) w.Set(x,64,Gold);
    w.Refresh();
    s.Dig(w,{20,64},{45,64},0);
    Check(s.minerals == count+26,"continuous stroke counts each mineral once");
    for (int x = 20; x <= 45; ++x) Check(w.Get(x,64).type == Cave,"continuous single-cell brush");
    for (int y = 0; y < Terrain::width; ++y) for (int x = 0; x < Terrain::width; ++x) {
        auto& t = w.Get(x,y);
        Check(t.mask == (t.Solid() ? w.Mask(x,y) : 0),"local updates match full scan");
    }
}

void Steering() {
    Terrain w;
    Ship s;
    s.pose = {{34,32.5f},0};
    for (int y = 28; y <= 36; ++y) w.Set(31,y,Iron);
    w.Refresh();
    for (int i = 0; i < 120; ++i) s.Tick(w,{-1});
    Check(std::abs(s.pose.position.x-33.2f) < .001f && w.Get(31,32).hp == MaxHealth(Iron),
          "tail stops at wall without mining");
    for (int i = 0; i < 120; ++i) s.Tick(w,{1});
    auto start = s.pose.position;
    Check(start.x > 36 && s.mined == 0,"forward travel away from wall");
    for (int i = 0; i < 55; ++i) s.Tick(w,{0,1});
    Check(s.pose.Forward().y > .99f && !s.speed,"turn clockwise and coast to a stop");
    auto stop = s.pose.position;
    for (int i = 0; i < 55; ++i) s.Tick(w,{0,-1});
    Check(s.pose.Forward().x > .99f && s.pose.position == stop,"turn in place");
}

void FixedStep() {
    for (int fps : {20,60,144,240}) {
        SimulationClock clock;
        int ticks{};
        for (int i = 0; i < fps; ++i) ticks += clock.Advance(1./fps);
        Check(ticks == 120 && clock.Advance(5) == 30,"fixed tick and bounded catch-up");
    }
}
} // namespace

int main() {
    Masks(); PixelAlignment(); Contacts(); StationaryDrill(); Mining(); Steering(); FixedStep();
    std::puts("terraex: masks, atlas, pixel alignment, slopes, contacts, drilling, brush, chunks, steering and clock passed");
}
