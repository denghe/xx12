#include "game.h"
#include "levels.h"
#include <algorithm>
#include <numeric>

namespace tank {
void Game::resetPlayers() {
    store.fill(1);
    for (auto& p : player) {
        p.life = 3;
        p.score = 0;
        p.power = 1;
    }
}

int Game::random(int n) {
    return replayRandom ? int(replayRandom(tick)*n) : std::uniform_int_distribution<int>(0, n-1)(rng);
}

int Game::bestScore() const {
    return players == 1 ? player[0].score : std::max(player[0].score,player[1].score);
}

Button Game::buttonAt(float x, float y) const {
    if (x < 0 || x >= 480 || y < 0 || y >= 270) return Button::None;
    if (scene == Scene::Logo || (scene == Scene::End && frame == 60)) return Button::Skip;
    if (scene == Scene::Menu && frame == 10 && x >= 150 && x < 330) {
        if (y >= 126 && y < 156) return Button::Single;
        if (y >= 163 && y < 193) return Button::Double;
        if (y >= 200 && y < 230) return Button::Help;
    }
    if (scene == Scene::Instructions && x >= 190 && x < 290 && y >= 242 && y < 264)
        return Button::Back;
    return Button::None;
}

void Game::enter(Scene next) {
    scene = next;
    frame = 1;
    pending = Button::None;
    if (next == Scene::Count) tally = {};
    if (next == Scene::Over) newRecord = false;
}

void Game::update120(Input input) {
    if (input.release != Button::None) queuedRelease = input.release;
    timeline = phase == 0;
    phase = (phase+1) % stepsPerFrame;
    stepSize = 1.f / stepsPerFrame;
    if (timeline) {
        input.release = queuedRelease;
        queuedRelease = Button::None;
        step(input);
    } else {
        sounds.clear();
        // The transition into Play only sets up the scene. Start simulating
        // on its first full timeline frame, like the original game.
        if (scene == Scene::Play && frame > 1) play(input);
    }
}

// CGLOBAL.update and the child MovieClips. The counter is 1-based, as in
// _currentframe. Entering a root frame doesn't call its update until next tick.
void Game::step(Input const& input) {
    ++tick;
    ++frame;
    sounds.clear();
    switch (scene) {
    case Scene::Logo:
        if (waitForStart) {
            if (input.release == Button::Skip) {
                enter(Scene::Menu);
            }
            break;
        }
        if (input.release == Button::Skip && frame < 20) frame = 20;
        if (frame >= 50) enter(Scene::Menu);
        break;
    case Scene::Menu:
        frame = std::min(frame,10);
        if (pending != Button::None) {
            sounds.push_back(Shot);
            if (pending == Button::Help) enter(Scene::Instructions);
            else {
                players = pending == Button::Double ? 2 : 1;
                level = 1;
                resetPlayers();
                enter(Scene::Start);
            }
        } else if (frame == 10) pending = input.release;
        break;
    case Scene::Instructions:
        if (pending == Button::Back) {
            sounds.push_back(Shot);
            enter(Scene::Menu);
        } else pending = input.release;
        break;
    case Scene::Start:
        if (level > 70) enter(Scene::End);
        else if (frame == 2) {
            // Closing curtains cover the previous map; only the dynamic clips
            // are hidden. The new tiles replace it once the stage is covered.
            auto hide = [](Tank& t) {
                t.enabled = false;
                for (auto& b : t.bullets) b.enabled = false;
            };
            for (auto& e : enemies) hide(e);
            for (int i=0; i<players; ++i) hide(player[i]);
            item.time = 0;
        } else if (frame == 12) loadLevel();
        else if (frame == 52) enter(Scene::Play);
        break;
    case Scene::Play: play(input); break;
    case Scene::Count: count(); break;
    case Scene::End:
        frame = std::min(frame,60);
        if (pending == Button::Skip) enter(Scene::Over);
        else if (frame == 60) pending = input.release;
        break;
    case Scene::Over:
        if (frame == 2 && bestScore() > highScore) {
            highScore = bestScore();
            newRecord = true;
        }
        if ((!newRecord && frame >= 3) || frame >= 61) enter(Scene::Menu);
        break;
    }
}

void Game::loadLevel() {
    loadedAt = tick;
    gameTime = appeared = spawnDelay = endTimer = overTimer = kingTime = stopTime = 0;
    pauseFrame = lossFrame = 0;
    warnIndex = -1;
    warnTime = 0;
    baseLost = false;
    item.time = 0;
    int layout = (level-1) % 35;
    for (int i=0; i<20; ++i) {
        auto& e = enemies[i];
        e.alive = e.enabled = false;
        for (auto& b : e.bullets) b.enabled = b.alive = false;
        e.kind = Kind(level <= 35 ? waves[layout][i]-'1' : random(4));
        e.carrier = level % 5 == 0 || (i-3) % 7 == 0;
    }
    for (int y=0; y<26; ++y) for (int x=0; x<26; ++x)
        map[y][x] = {Tile(maps[layout][y*26+x]-'0'),2};
    // The eagle is only a display layer over four real stone cells.
    for (int y=23; y<26; ++y) for (int x=11; x<=14; ++x) map[y][x].type = Stone;
    for (int y=0; y<2; ++y) for (int x=0; x<2; ++x) {
        for (int start : {8,16}) map[24+y][start+x].type = Empty;
        for (int start : {0,12,24}) map[y][start+x].type = Empty;
    }
    for (int i=0; i<players; ++i) {
        auto& p = player[i];
        p.kills = {};
        for (auto& b : p.bullets) b.enabled = b.alive = false;
        p.enabled = p.alive = false;
        if (p.life > 0) p.spawn(i);
    }
    sounds.push_back(Start);
}

void Game::play(Input const& input) {
    if (timeline && overTimer && !lossFrame) {
        lossFrame = 1;
        return;
    }
    if (timeline && lossFrame) ++lossFrame;
    bool pressed = input.pause && !lastPause;
    if (!lossFrame) lastPause = input.pause;
    if (!pauseFrame && pressed && !overTimer) {
        pauseFrame = 1;
        return;
    }
    if (!pauseFrame) updateAll(input);
    if (timeline && lossFrame >= 60) { enter(Scene::Over); return; }
    if (timeline && endTimer >= 500) { enter(Scene::Count); return; }
    // showAll is an AS simulation step: explosions and the wall recovery
    // continue even while paused. It must not depend on Draw being called.
    showAll();
    if (pauseFrame && (timeline || pressed)) {
        if (pauseFrame == 4) pauseFrame = 0;
        else if (pressed) pauseFrame = 4;
        else pauseFrame = std::min(3,pauseFrame+1);
    }
}

void Game::count() {
    auto& c = tally;
    if (!c.phase) {
        c.phase = 1;
        c.delay = 50;
        return;
    }
    if (--c.delay > 0) return;
    if (c.phase == 1) {
        for (int k=0; k<4; ++k) {
            bool changed = false, more = false;
            for (int i=0; i<players; ++i) {
                auto& shown = c.shown[i][k];
                if (shown > player[i].kills[k]) continue;
                changed = true;
                if (++shown <= player[i].kills[k]) more = true;
            }
            if (changed) {
                c.delay = more ? 8 : 40;
                sounds.push_back(Cntdida);
                return;
            }
        }
        for (int i=0; i<players; ++i)
            c.total[i] = std::accumulate(player[i].kills.begin(),player[i].kills.end(),0);
        if (players == 2 && c.total[0] != c.total[1]) c.winner = c.total[0] > c.total[1] ? 0 : 1;
        c.delay = 75;
        c.phase = 2;
    } else if (c.phase == 2) {
        if (c.winner != -1) {
            player[c.winner].addScore(1000);
            sounds.push_back(Bonus);
        }
        c.delay = 250;
        c.phase = 3;
    } else {
        ++level;
        enter(Scene::Start);
    }
}
}
