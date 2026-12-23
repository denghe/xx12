#pragma once
#include "game.h"

namespace tank {
inline constexpr int replayTicks = 1800;
inline constexpr int replayShots[]{1,10,25,45,55,66,71,76,95,119,122,123,130,144,155,170,195,229,
    237,255,266,277,284,302,330,365,382,405,416,482,492,517,539,540,541,600,800,880,990,1220,1235,
    1299,1301,1304,1330,1360,1375,1396,1462,1490,1505,1512,1518,1526,1538,1560,1768,1795};
// Same events and late-game fixtures as tools/play.as.
inline void replayStep(Game& game) {
    int tick = game.tick+1;
    Input input{};
    if (tick == 1) {
        game.spawnWarning = false; // keep the original no-warning spawn timing for reference playback
        game.replayRandom = [](int f) {
            if (f==1459) return .98;
            if (f==1502) return .97;
            if (f==1515 || f==1760) return .1;
            return .5;
        };
    }
    if (tick == 70) input.release = Button::Double;
    if (tick == 370) input.release = Button::Help;
    if (tick == 390) input.release = Button::Back;
    if (tick == 410) input.release = Button::Single;
    if (tick == 491) {
        game.players = 2;
        game.level = 70;
        game.loadLevel();
        game.loadedAt = tick; // the AS fixture loads inside glb_update, after ++g_systimer
    }
    if (tick == 540) {
        game.endTimer = 499;
        game.player[0].kills = {8,4,0,0}; game.player[0].score = 23400;
        game.player[1].kills = {0,2,3,3}; game.player[1].score = 16700;
    }
    if (tick == 1300) input.release = Button::Skip;
    if (tick == 1390) input.release = Button::Single;
    input.pause = tick == 165 || tick == 181;
    for (auto& p : input.p) {
        p.up = tick >= 145 && tick < 160;
        p.fire = tick >= 151 && tick < 218;
    }
    input.p[0].right = (tick >= 215 && tick < 230) || tick==252;
    input.p[0].down = tick>=236 && tick<252;
    if ((tick>=252 && tick<310) || tick>=1464) input.p[0].fire = true;
    game.step(input);
}
}
