#include "game.h"
#include "crashlog.h"

namespace {
constexpr float pi = 3.14159265f;
using FX = RoboEffect::Kind;
using State = RoboEnemy::State;
using Kind = RoboEnemy::Kind;
float Distance(XY a, XY b) { return std::hypot(a.x-b.x,a.y-b.y); }
XY Offset(XY p, float angle, float distance) {
    return {p.x + std::cos(angle)*distance,p.y + std::sin(angle)*distance};
}
}

namespace {
constexpr float kDeg = 3.14159265f / 180.f;
// globalParticles.constructParticles() from the original SWF, in construction order.
// Two emitters share some names ("Destroy", "Destroy2", "DestroySmall",
// "GasTankDestroy", "fall"); emitConditionalParticles fires every match.
struct EmitterSpec {
    char const* name;
    int set;
    int frequency;
    int lifeLow, lifeHigh;
    float gravityLow, gravityHigh;
    float xspeedLow, xspeedHigh, yspeedLow, yspeedHigh;
    float startRotLow, startRotHigh, dRotLow, dRotHigh;
    float startScale, endScale, startAlpha, endAlpha;
    int animSpeed, animSpeedRange, animFrameCap;
    float friction;
    bool additive;
    int layerOverride; // -1: emitter's own object layer
    bool stayAfterDeath;
    char const* identifier;
};
constexpr EmitterSpec kEmitters[] = {
    { "EnemyHit", 0, 0, 149, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 4, 2, 0, .024f, false, -1, true, "Fall" },
    { "Destroy", 1, 0, 126, 155, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 4, 0, 0, .045f, true, -1, false, "Fall" },
    { "Shoot", 10, 0, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, true, 4, false, "" },
    { "LaserHit", 4, 0, 47, 48, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 4, 0, 0, 0, true, 4, false, "" },
    { "LaserShoot", 12, 0, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, true, 4, false, "" },
    { "Destroy", 0, 15, 129, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 4, 2, 0, .024f, false, -1, true, "Fall" },
    { "GasTankDestroy", 0, 25, 129, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 5, 0, 0, .024f, false, -1, true, "" },
    { "BoxDestroy", 0, 5, 129, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 5, 0, 0, .024f, false, -1, true, "" },
    { "BulletHitPlayer", 0, 5, 129, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 5, 0, 0, .024f, false, -1, true, "" },
    { "RocketTrail", 5, 0, 27, 26, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 4, 0, 0, 0, true, -1, false, "" },
    { "RocketExplosion", 1, 0, 100, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 4, 0, 0, 0, true, 5, false, "" },
    { "ShootBig", 11, 0, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, true, 4, false, "" },
    { "BulletCasing", 6, 0, 131, 133, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 0, 0, .026f, false, -1, true, "Fall" },
    { "Shrapnel", 7, 0, 186, 188, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 7, 0, 0, .021f, false, 0, true, "Fall" },
    { "Shrapnel2", 8, 0, 186, 188, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 7, 0, 3, .021f, false, 0, true, "Fall" },
    { "Shrapnel3", 9, 0, 186, 188, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 7, 0, 3, .021f, false, 0, true, "Fall" },
    { "Teleport", 14, 0, 60, 91, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 1, 1, 0, 1, 0, 0, 0, true, 4, false, "" },
    { "GasTankDestroy", 15, 0, 36, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 0, 1, 0, 0, 0, true, -1, false, "" },
    { "MedKit", 16, 0, 48, 52, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 0, 0, true, -1, false, "" },
    { "Revenge", 15, 0, 36, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 2, 0, 1, 0, 0, 0, true, -1, false, "" },
    { "TeleportSmall", 14, 0, 60, 91, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 0, 1, 0, 0, 0, true, 4, false, "" },
    { "TeleportRing", 17, 0, 42, 44, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 1, 0, 1, 0, 0, 0, true, -1, false, "" },
    { "Destroy2", 2, 0, 126, 155, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 4, 0, 0, .045f, true, -1, false, "Fall" },
    { "DestroySmall", 3, 0, 126, 155, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 4, 0, 0, .045f, true, -1, false, "Fall" },
    { "Destroy2", 0, 15, 129, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 4, 2, 0, .024f, false, -1, true, "Fall" },
    { "DestroySmall", 0, 8, 129, 224, 0, 0, -5, 5, -5, 5, 0, 0, 0, 0, 1, 1, 1, 1, 4, 2, 0, .024f, false, -1, true, "Fall" },
    { "fall", 18, 0, 57, 61, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 1, 1, 0, 0, 0, true, 4, false, "" },
    { "fall", 18, 0, 100, 100, 0, 0, 0, 0, 0, 0, 0, 0, 4, 4, 1, .5f, 1, 0, 1, 0, 0, 0, true, -1, false, "" },
    { "PulseShoot", 13, 0, 5, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, true, 4, false, "" },
};
}

std::vector<int> Game::EmitParticles(std::string_view name, XY pos, float rotationOffset, int defaultLayer) {
    std::vector<int> result;
    auto randF = [&](float a, float b) {
        float t = float(rng() % 1000000u) / 1000000.f;
        return a + (b - a) * t;
    };
    auto randI = [&](int a, int b) {
        if (a > b) std::swap(a, b);
        return a + int(rng() % unsigned(b - a + 1));
    };
    for (auto const& spec : kEmitters) {
        if (name != spec.name) continue;
        int count = 1;
        if (spec.frequency > 0) count = spec.frequency;
        else if (spec.frequency < 0) {
            float chance = 1.f / (1.f - spec.frequency);
            if (randF(0.f, 1.f) > 1.f - chance) count = 1;
            else count = 0;
        }
        auto& frames = assets.particleSets[spec.set];
        if (frames.empty()) continue;
        for (int n = 0; n < count; ++n) {
            RoboParticle p{};
            p.set = spec.set;
            int len = int(frames.size());
            p.lastFrame = len > 1 ? randI(std::max(0, len - 1 - spec.animFrameCap), len - 1) : 0;
            p.totalLife = std::max(1, randI(spec.lifeLow, spec.lifeHigh));
            p.rotation = randF(spec.startRotLow, spec.startRotHigh) * kDeg + rotationOffset;
            p.dRotation = randF(spec.dRotLow, spec.dRotHigh) * kDeg;
            p.vel = { randF(spec.xspeedLow, spec.xspeedHigh), randF(spec.yspeedLow, spec.yspeedHigh) };
            p.accel = { 0.f, randF(spec.gravityLow, spec.gravityHigh) };
            p.startAlpha = spec.startAlpha; p.endAlpha = spec.endAlpha; p.alpha = p.startAlpha;
            p.startScale = spec.startScale; p.endScale = spec.endScale; p.scale = p.startScale;
            p.stayAfterDeath = spec.stayAfterDeath;
            p.fall = std::string_view(spec.identifier) == "Fall";
            p.friction = spec.friction;
            p.animSpeed = std::max(1, spec.animSpeed + randI(0, spec.animSpeedRange));
            p.additive = spec.additive;
            p.layer = spec.layerOverride >= 0 ? spec.layerOverride : defaultLayer;
            p.globalEmit = spec.layerOverride >= 0;
            p.pos = pos;
            p.baseWidth = frames[0].uvRect.w;
            p.baseHeight = frames[0].uvRect.h;
            p.spawnTick = gameTicks;
            int idx = int(particles.size());
            particles.push_back(p);
            AdvanceParticle(particles.back());
            if (!particles.back().dead) result.push_back(idx);
        }
    }
    return result;
}

void Game::AdvanceParticle(RoboParticle& p) {
    p.vel.x += p.accel.x;
    p.vel.y += p.accel.y;
    if (p.friction > 0.f) {
        p.vel.x *= 1.f - p.friction;
        p.vel.y *= 1.f - p.friction;
    }
    p.pos.x += p.vel.x;
    p.pos.y += p.vel.y;
    if (p.lastFrame > 0) ++p.frame;
    ++p.currentLife;
    float t = std::clamp(float(p.currentLife) / float(std::max(1, p.totalLife)), 0.f, 1.f);
    p.scale = p.startScale + (p.endScale - p.startScale) * t;
    p.alpha = p.startAlpha + (p.endAlpha - p.startAlpha) * t;
    p.rotation += p.dRotation;
    p.dRotation += p.aRotation;
    if (p.currentLife > p.totalLife || p.toKill) {
        if (p.stayAfterDeath) BakeFloorMark(p);
        p.dead = true;
    }
}

bool Game::FloorCellExists(XY p) const {
    int cx = int(std::floor((p.x - 10.f) / 52.f));
    int cy = int(std::floor((p.y - 14.f) / 52.f));
    if (cx < 0 || cx >= 15 || cy < 0 || cy >= 11) return false;
    return floorGrid.size() == 165 && floorGrid[cy * 15 + cx] != '.';
}

void Game::BakeFloorMark(RoboParticle const& p) {
    auto& frames = assets.particleSets[p.set];
    if (frames.empty()) return;
    int idx = int(frames.size()) > 1
        ? std::clamp(p.frame / std::max(1, p.animSpeed), 0, std::min(p.lastFrame, int(frames.size()) - 1))
        : 0;
    auto& frame = frames[idx];
    if (!frame.tex) return;
    float w = frame.uvRect.w, h = frame.uvRect.h;
    float left = p.pos.x - w * .5f, top = p.pos.y - h * .5f;
    for (int i = 0; i <= 2; ++i)
        for (int j = 0; j <= 2; ++j)
            if (!FloorCellExists({ left + i * w * .5f, top + j * h * .5f })) return;
    floorMarks[RoomMarkKey()].push_back({ frame, p.pos, p.rotation, 1.f,
        uint8_t(std::lround(std::clamp(p.tintR, 0.f, 1.f) * 255.f)),
        uint8_t(std::lround(std::clamp(p.tintG, 0.f, 1.f) * 255.f)),
        uint8_t(std::lround(std::clamp(p.tintB, 0.f, 1.f) * 255.f)) });
}

void Game::MarkExplosion(XY center) {
    auto& frame = assets.explosionScars[Roll(0, 5)];
    if (!frame.tex) return;
    float w = frame.uvRect.w, h = frame.uvRect.h;
    float left = center.x - w * .5f, top = center.y - h * .5f;
    for (int i = 0; i <= 2; ++i)
        for (int j = 0; j <= 2; ++j)
            if (!FloorCellExists({ left + i * w * .5f, top + j * h * .5f })) return;
    float rotation = float(rng() % 1000u) / 1000.f;
    floorMarks[RoomMarkKey()].push_back({ frame, center, rotation, 1.f, 255, 255, 255 });
}

void Game::DoShrapnel(int count, float r, float g, float b, XY pos, float baseAngle) {
    float sum = std::clamp(r + g + b, 0.f, 1.f);
    for (int i = 0; i < count; ++i) {
        float pick = float(rng() % 1000u) / 1000.f;
        char const* name = pick < .3f ? "Shrapnel2" : pick < .51f ? "Shrapnel3" : "Shrapnel";
        auto emitted = EmitParticles(name, pos, 0.f, int(RoboFxLayer::Floor));
        for (int idx : emitted) {
            if (idx >= int(particles.size()) || particles[idx].dead) continue;
            auto& p = particles[idx];
            float angle = baseAngle > -9998.f
                ? (baseAngle + (float(rng() % 1000u) / 1000.f - .5f) * pi)
                : float(rng() % 36000u) / 100.f * kDeg;
            float speed = 1.f + float(rng() % 4000u) / 1000.f;
            p.vel = { std::cos(angle) * speed, std::sin(angle) * speed };
            p.tintR = p.tintG = p.tintB = sum;
        }
    }
}

void Game::StepParticles() {
    for (auto& p : particles) {
        if (p.dead) continue;
        bool spawnLocal = p.spawnTick == gameTicks;
        if (!spawnLocal) AdvanceParticle(p);
        if (p.dead) continue;
        if (p.stayAfterDeath) {
            if (p.pos.x < 16.f) { if (p.vel.x < 0) p.vel.x = -p.vel.x; if (p.vel.x < 1.f) p.vel.x = 1.f; }
            if (p.pos.x > 784.f) { if (p.vel.x > 0) p.vel.x = -p.vel.x; if (p.vel.x > -1.f) p.vel.x = -1.f; }
            if (p.pos.y < 16.f) { if (p.vel.y < 0) p.vel.y = -p.vel.y; if (p.vel.y < 1.f) p.vel.y = 1.f; }
            if (p.pos.y > 584.f) { if (p.vel.y > 0) p.vel.y = -p.vel.y; if (p.vel.y > -1.f) p.vel.y = -1.f; }
        }
        if (p.fall && p.pos.x < 780.f && p.pos.y < 580.f && p.pos.x > 20.f && p.pos.y > 20.f) {
            if (!FloorCellExists(p.pos)) {
                p.startAlpha -= .01f;
                p.endAlpha -= .01f;
                if (p.startAlpha < 0.f && p.endAlpha != 0.f) p.toKill = true;
            }
        }
    }
    std::erase_if(particles, [](RoboParticle const& p) { return p.dead; });
}

void Game::DrawFloorMarks() {
    auto it = floorMarks.find(RoomMarkKey());
    if (it == floorMarks.end()) return;
    for (auto& mark : it->second) {
        if (!mark.frame.tex) continue;
        DrawFrameStage(mark.frame, mark.pos, { .5f, .5f }, { mark.scale, mark.scale },
            { mark.r, mark.g, mark.b, 255 }, mark.rotation);
    }
}

void Game::DrawRoomDecals(bool freeDecals) {
    if (roomDecals.empty()) return;
    auto previous=blend;
    for (auto const& d : roomDecals) {
        if ((d.kind==1)!=freeDecals) continue;
        xx::Frame* frame=nullptr;
        if (d.kind==0) {
            if (d.image>=1 && d.image<=int(assets.decalImages.size())) frame=&assets.decalImages[d.image-1];
        } else {
            if (d.image>=1 && d.image<=int(assets.freeDecalImages.size())) frame=&assets.freeDecalImages[d.image-1];
        }
        if (!frame || !frame->tex) continue;
        float a=std::clamp(d.alpha,0.f,1.f), b=std::clamp(d.brightness,0.f,1.f);
        uint8_t va=uint8_t(std::lround(a*255.f));
        uint8_t vb=uint8_t(std::lround(a*b*255.f));
        if (d.additive) {
            BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
            DrawFrameStage(*frame,{d.x,d.y},{.5f,.5f},{d.scaleX,d.scaleY},{vb,vb,vb,255},d.rotation*kDeg);
        } else {
            BlendFunc(blendDefault);
            DrawFrameStage(*frame,{d.x,d.y},{.5f,.5f},{d.scaleX,d.scaleY},{vb,vb,vb,va},d.rotation*kDeg);
        }
    }
    BlendFunc(previous);
}

void Game::DrawRoomLights() {
    if (roomLights.empty()) return;
    auto previous=blend;
    BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
    for (auto const& l : roomLights) {
        if (l.alpha<=.002f) continue;
        xx::Frame* frame=nullptr;
        if (l.kind==0) {
            if (l.image>=1 && l.image<=int(assets.pulseImages.size())) frame=&assets.pulseImages[l.image-1];
        } else {
            if (l.image>=1 && l.image<=int(assets.flickerImages.size())) frame=&assets.flickerImages[l.image-1];
        }
        if (!frame || !frame->tex) continue;
        uint8_t v=uint8_t(std::lround(std::clamp(l.alpha,0.f,1.f)*255.f));
        DrawFrameStage(*frame,l.pos,{.5f,.5f},{l.scaleX,l.scaleY},{v,v,v,255},l.rotation*kDeg);
    }
    BlendFunc(previous);
}

void Game::StepRoomLights() {
    for (auto& l : roomLights) {
        ++l.ticks;
        ++l.randTicks;
        if (!detailHigh) { l.alpha=0.f; continue; }
        if (l.enabledTicks==0 && l.ticks>4 && int(enemies.size())<l.cutoff) l.enabledTicks=1;
        if (l.enabledTicks>0) {
            ++l.enabledTicks;
            float a=std::clamp(l.enabledTicks/100.f,0.f,1.f);
            if (l.kind==0) {
                a*=(1.f+std::sin(float(l.randTicks)*2.f*kDeg))/2.f;
            } else {
                int period=l.randTicks%300;
                if (period>250 && ((period-250)%15)>8) a*=.5f;
            }
            l.alpha=a;
        } else l.alpha=0.f;
    }
}

void Game::DrawParticleLayer(int layer) {
    if (particles.empty()) return;
    auto previous = blend;
    for (auto& p : particles) {
        if (p.dead || p.layer != layer) continue;
        auto& frames = assets.particleSets[p.set];
        if (frames.empty()) continue;
        int idx = int(frames.size()) > 1
            ? std::clamp(p.frame / std::max(1, p.animSpeed), 0, std::min(p.lastFrame, int(frames.size()) - 1))
            : 0;
        auto& frame = frames[idx];
        if (!frame.tex) continue;
        float a = std::clamp(p.alpha, 0.f, 1.f);
        if (a <= .002f) continue;
        uint8_t v = uint8_t(std::lround(a * 255.f));
        uint8_t tr = uint8_t(std::lround(std::clamp(p.tintR, 0.f, 1.f) * v));
        uint8_t tg = uint8_t(std::lround(std::clamp(p.tintG, 0.f, 1.f) * v));
        uint8_t tb = uint8_t(std::lround(std::clamp(p.tintB, 0.f, 1.f) * v));
        if (p.additive) {
            BlendFunc({ xx::BlendFactor::One, xx::BlendFactor::One, xx::BlendOp::Add });
            DrawFrameStage(frame, p.pos, { .5f, .5f }, { p.scale, p.scale }, { tr, tg, tb, 255 }, p.rotation);
        } else {
            BlendFunc(blendDefault);
            DrawFrameStage(frame, p.pos, { .5f, .5f }, { p.scale, p.scale }, { tr, tg, tb, v }, p.rotation);
        }
    }
    BlendFunc(previous);
}

void Game::LoadCombatAssets() {
    auto sequence = [&](auto& frames, std::string_view base, int count, int first=1) {
        for (int i=first; i<first+count; ++i)
            frames.push_back(LoadFrame(std::format("{}{:03}.png",base,i)));
    };
    assets.floor=LoadFrame("floor_base.jpg");
    assets.walls=LoadFrame("walls.png");
    for (int i=0; i<5; ++i) assets.pits[i]=LoadFrame(std::format("pit_{:02}.jpg",i+1));
    for (int i=0; i<17; ++i) assets.tiles[i]=LoadFrame(std::format("floor_tile_{:02}.png",i+1));
    // FFDec uses numeric filenames for bitmaps shared by several SymbolClass entries.
    for (int i=0; i<29; ++i)
        assets.props[i]=LoadFrame(i==11 ? "145.png" : i==14 ? "240.png" : std::format("prop_{:02}.png",i+1));
    assets.laserTile=LoadFrame("lazer_machine.png");
    assets.flameTile=LoadFrame("flamethrowertile.png");
    assets.redGlow=LoadFrame("red_glow.png");
    auto& body=assets.bodies;
    sequence(body[0],"hulk_head",4);
    body[1].push_back(LoadFrame("442.png"));
    sequence(body[1],"charge_shield",7,2);
    sequence(body[12],"spider",16);
    sequence(body[13],"swarm",16);
    sequence(assets.legs,"grunt_legs",20);
    sequence(assets.ring,"ringanim",11);
    sequence(assets.smoke,"smoke_c",15);
    sequence(assets.trail,"inertia_trail_",4);
    for (auto [type,name] : std::initializer_list<std::pair<int,const char*>>{
        {2,"401"},{4,"grunt_head"},{11,"249"},{14,"fly_bot"},{15,"spidergunner"},
        {24,"coms_tower"},{25,"hunter_head"},{26,"turrettop_2"},{27,"grunt_head_2"},{29,"flybot_2"},
        {30,"spider_spit"},{32,"walker"},{33,"minelayer"},{34,"sleeper"},
        {35,"hoverswarm"},{36,"inertia"},{37,"401"},{38,"442"}})
        body[type].push_back(LoadFrame(std::string(name)+".png"));
    sequence(assets.shots[30],"spider_shot",4);
    for (auto [type,name] : std::initializer_list<std::pair<int,const char*>>{
        {0,"pulsebullet_H"},{11,"droidshot"},{14,"droidshot"},{15,"spidergunnershot"},
        {25,"hunter_bullet"},{26,"big_turret_bullet"},{29,"droidshot"},{32,"sleeperbullet"},
        {33,"85"},{34,"sleeperbullet"},{36,"droidshot"}})
        assets.shots[type].push_back(LoadFrame(std::string(name)+".png"));
    assets.beam=LoadFrame("85.png");
    assets.turretBase=LoadFrame("turretmedium.png");
    assets.light=LoadFrame("sleeper_light.png");
    assets.glow=LoadFrame("minelayerglow.png");
    assets.flash=LoadFrame("gun_flash_2.png");
    assets.flame=LoadFrame("gastankdestroy.png");
    auto& sets=assets.particleSets;
    auto numbered=[&](int set,std::string_view base,int first,int last,std::string_view lastOverride={}) {
        for(int i=first;i<=last;++i) {
            auto name=i==last && !lastOverride.empty()?std::string(lastOverride):std::format("{}{:03}.png",base,i);
            sets[set].push_back(LoadFrame(name));
        }
    };
    numbered(int(RoboParticleSet::Purple),"p_purple",1,24);
    numbered(int(RoboParticleSet::SmokeD),"smoke_d",1,16,"364.png");
    numbered(int(RoboParticleSet::SmokeC),"smoke_c",1,16,"364.png");
    numbered(int(RoboParticleSet::SmokeB),"smoke_b",1,16);
    numbered(int(RoboParticleSet::Ring),"ringanim",1,11);
    numbered(int(RoboParticleSet::Trail),"trail",1,16);
    numbered(int(RoboParticleSet::Shellcase),"shellcase",1,24);
    numbered(int(RoboParticleSet::Shrapnel),"shrapnel",1,24);
    numbered(int(RoboParticleSet::Shrapnel2),"shrapnel_2",1,24);
    numbered(int(RoboParticleSet::Shrapnel3),"shrapnel_3",1,24);
    auto single=[&](int set,std::string_view name) { sets[set].push_back(LoadFrame(name)); };
    single(int(RoboParticleSet::GunFlash),"gun_flash.png");
    single(int(RoboParticleSet::GunFlash2),"gun_flash_2.png");
    single(int(RoboParticleSet::LaserFlash),"laser_flash.png");
    single(int(RoboParticleSet::PulseFlash),"pulse_flash.png");
    single(int(RoboParticleSet::LaserHit),"laserhit.png");
    single(int(RoboParticleSet::GasDestroy),"gastankdestroy.png");
    single(int(RoboParticleSet::Medkit),"medkit.png");
    single(int(RoboParticleSet::TeleportRing),"teleport_ring.png");
    single(int(RoboParticleSet::ShieldLow),"shield_low.png");
    for(int i=0;i<46;++i) assets.decalImages[i]=LoadFrame(std::format("decal_{:02}.png",i+1));
    for(int i=0;i<60;++i) assets.freeDecalImages[i]=LoadFrame(std::format("decal_free_{:02}.png",i+1));
    for(int i=0;i<15;++i) assets.pulseImages[i]=LoadFrame(std::format("pulse_{:02}.png",i+1));
    for(int i=0;i<2;++i) assets.flickerImages[i]=LoadFrame(std::format("flicker_{:02}.png",i+1));
    for(int i=0;i<6;++i) assets.explosionScars[i]=LoadFrame(std::format("explosionscar_{}.png",i+1));
    for(int i=1;i<=10;++i) assets.doorFrames.push_back(LoadFrame(std::format("door{:03}.png",i)));
    assets.respawnOff=LoadFrame("respawn2.png");
    assets.respawnOn=LoadFrame("respawn.png");
    assets.commWindow=LoadFrame("shop_character.png");
    assets.okButton=LoadFrame("ok.png");
    assets.controlHelp=LoadFrame("control.png");
    for(int i=0;i<9;++i) assets.foreman[i]=LoadFrame(std::format("foreman{:03}.png",i+1));
    assets.decalFree33=LoadFrame("decal_free_33.png");
    assets.decalFree20=LoadFrame("decal_free_20.png");
    assets.pulse01=LoadFrame("pulse_01.png");
    assets.pulse04=LoadFrame("pulse_04.png");
    assets.ship=LoadFrame("ship.png");
    assets.doorMask=LoadFrame("doormask.png");
    // HUD keys icon (Embeds.key1_png = _assets/240.png), over-arrows and key door hint.
    assets.keyIcon=LoadFrame("240.png");
    assets.arrow=LoadFrame("arrow.png");
    assets.keyRequired=LoadFrame("keyrequired.png");
}

void Game::SpawnEnemy(Kind kind, XY pos, int type, int toughness, bool shouldTeleport) {
    RoboEnemy e;
    e.kind=kind; e.originalType=type; e.id=++nextEnemyId;
    e.teleporting=shouldTeleport?0:-1;
    e.radius=kind==Kind::Hulk ? 20.f : kind==Kind::Spider ? 12.f : 15.f;
    e.flying=type==14 || type==29 || type==35 || type==37 || type==36;
    e.pos=e.spritePos=FreePosition(pos,e.radius,e.flying);
    e.legPos=e.pos;
    e.animTime=float(e.id%11)*.07f;
    e.speed=kind==Kind::Spider ? 61.f : kind==Kind::Hulk ? 26.f : 39.f;
    if (type==11 || type==26 || type==2 || type==37 || type==24) e.speed=0;
    if (type==34) e.state=State::Idle;
    if (type==35) e.speed=160;
    SetToughness(e,toughness);
    e.heading=std::atan2(player.y-e.pos.y,player.x-e.pos.x);
    e.legAngle=e.heading+pi*.5f;
    e.phase=Roll(0,1000);
    e.offset=Roll(0,type==11 || type==26 || type==32?199:1000);
    e.rearOffset=Roll(0,199);
    if (type==0) e.delay=Roll(50,150);
    if (type==14 || type==15 || type==29) e.delay=Roll(0,299);
    if (type==33) e.period=Roll(200,260);
    enemies.push_back(e);
}

void Game::UpdateEnemy(RoboEnemy& e, float dt) {
    int t=e.originalType;
    // GameObjectBase.falling: enemies walk off an edge (or get knocked into a pit),
    // shrink/fade and slide toward the room center before being removed.
    if (e.fallProgress>0) {
        ++e.fallProgress;
        float k=e.fallProgress/500.f;
        e.pos={e.fallStart.x+(400.f-e.fallStart.x)*k,e.fallStart.y+(300.f-e.fallStart.y)*k};
        e.legPos={e.pos.x-(e.pos.x-400)/100,e.pos.y-(e.pos.y-300)/80};
        if (e.fallProgress>100) { e.hp=-1; e.contact=true; e.fallSilent=true; }
        return;
    }
    // GameObjectBase.shouldTeleport: enemies hidden by ambushRoom wait until the
    // ambush ends, then fade in over 50 ticks (Sounds.teleport at delta == 1).
    if (e.teleporting>=0 && e.teleporting<50) {
        if (ambushActive) return;
        if (++e.teleporting==1) {
            PlaySfx(sndTeleport);
            EmitParticles("Teleport",e.pos,0.f,int(RoboFxLayer::AbovePlayer));
            EmitParticles("TeleportSmall",e.pos,0.f,int(RoboFxLayer::Floor));
        }
        if (e.teleporting<50) return;
    }
    float dist=Distance(e.pos,player);
    float aimAngle=std::atan2(player.y-e.pos.y,player.x-e.pos.x);
    if (e.frozen>0) { --e.frozen; return; }
    ++e.ticks;
    e.animTime+=dt;
    e.flashTimer=std::max(0.f,e.flashTimer-dt);
    e.attackPulse=std::max(0.f,e.attackPulse-dt);
    e.angle=aimAngle+pi*.5f;
    float wave=std::sin(e.animTime*5);
    bool spawner=t==2 || t==37;
    if (t==34 && e.state==State::Idle) {
        e.glow=.22f+.18f*wave;
        if (e.hp==e.maxHp) { ++e.phase; return; }
        e.state=State::Chase;
        effects.push_back({FX::Charge,e.pos,.45f,.45f,52,{255,95,50,210}});
    }
    e.direct=ClearRectangle(int((e.pos.y-14)/52)*15+int((e.pos.x-10)/52),routeOrigin,e.flying);
    if (t==32 && e.ticks==1) e.mounts={Offset(e.pos,aimAngle,16),Offset(e.pos,aimAngle,-16)};
    Attack(e,aimAngle,dist);
    e.angle=e.heading+pi*.5f;
    MoveEnemy(e,aimAngle,dist);
    if (t==36 && e.ticks%5==0)
        effects.push_back({FX::Trail,e.pos,.22f,.22f,23,{140,220,255,210},e.angle});
    if (Distance(e.pos,player)<e.radius+14) {
        HitPlayer(Capacity()*.1f+e.hp,e.pos);
        e.contact=true;
        e.hp=-1;
    }
    e.spritePos=Offset(e.pos,aimAngle,-e.attackPulse*21);
    if (e.flying) e.spritePos.y+=wave*3.f;
    if (spawner) {
        e.angle=e.animTime*(t==37?-1.f:1.f);
        e.spriteScale=1.f+.045f*wave;
    }

    if (t==35) e.angle+=.25f*std::sin(e.animTime*14);
    if (t==29) e.spritePos.y+=std::sin(e.animTime*2.4f)*4;
    if (t==38) e.spriteScale=e.state==State::Attack?1.15f:1.f+.06f*wave;
    if (t==33) e.glow=std::clamp((200-e.cycle)/160.f,0.f,1.f);
    if (t==34) e.glow=std::min(1.f,e.cycle/100.f);
    e.frame=t==0 ? e.ticks/4 : int(e.legPhase);
    // GameObjectBase._update: canFall() && noExistGreedy(0.75).
    if (!e.flying) {
        auto noFloor=[&](XY p) {
            int cx=int((p.x-10)/52), cy=int((p.y-14)/52);
            if (cx<0 || cx>=15 || cy<0 || cy>=11) return true;
            return floorGrid[cy*15+cx]=='.';
        };
        float h=e.radius*.9f;
        if (noFloor({e.pos.x-h,e.pos.y-h}) && noFloor({e.pos.x+h,e.pos.y-h}) &&
            noFloor({e.pos.x-h,e.pos.y+h}) && noFloor({e.pos.x+h,e.pos.y+h})) {
            e.fallProgress=1;
            e.fallStart=e.pos;
        }
    }
}

void Game::HitEnemy(RoboEnemy& e,RoboBullet const& shot) {
    e.hp-=shot.damage;
    if (e.originalType==13 || e.originalType==35) enraged=true;
    if (e.originalType==12) e.runAway=2;
    e.flashTimer=.06f;
    if ((shot.mods&Item::Freeze) && e.originalType!=25 && e.originalType!=34 && !e.wasFrozen) {
        e.frozen=100;
        e.wasFrozen=true;
    }
    if ((shot.mods&Item::Knockback) && e.speed>0 && e.originalType!=32)
        MoveActor(e.pos,{std::sin(shot.angle)*10,-std::cos(shot.angle)*10},e.radius,e.flying,e.flying);
}

void Game::DamageBlock(Block& block, int amount) {
    int f=block.frame;
    // LaserTile / FlameThrowerTile: FloorProp.hasBeenHit never removes them (animFrame 999).
    if (f<0) { block.flash=5; return; }
    bool gas=f==6 || f==7 || f==18;
    if (block.hp<0 || (f>3 && !gas)) return;
    block.flash=5;
    block.hp-=amount;
    if (block.hp>=0) return;
    routeOrigin=-1;
    broken.emplace(roomX,roomY,int(block.pos.y)*800+int(block.pos.x));
    if (gas) {
        MarkExplosion(block.pos);
        EmitParticles("GasTankDestroy",block.pos,0.f,int(RoboFxLayer::Floor));
        EmitParticles((Roll(0,1)?"Destroy":"Destroy2"),block.pos,0.f,int(RoboFxLayer::Floor));
        PlaySfx(sndGasTankDestroy);
        Blast(block.pos,100,10,false);
    } else {
        MarkExplosion(block.pos);
        DoShrapnel(4,.5f,0.f,.5f,block.pos);
        PlaySfx(sndExplosion);
        DropLoot(block.pos,0,true);
    }
}

void Game::Blast(XY pos, float radius, float damage, bool enemy) {
    if (enemy) {
        if (Distance(player,pos)<radius) HitPlayer(damage,pos);
    } else {
        for (auto& e : enemies) if (Distance(e.pos,pos)<radius) {
            e.hp-=damage; e.flashTimer=.12f;
        }
        for (auto& b : blocks) if (Distance(b.pos,pos)<radius) DamageBlock(b,10);
    }
}

void Game::StepTileTraps() {
    auto effectiveAngle=[](RoboTileTrap const& t) { return t.rotation+180.f+(t.scaleY<0 ? 180.f : 0.f); };
    auto axis=[](float v) { return v<-.9f ? -1.f : v>.9f ? 1.f : 0.f; };
    for (auto& t : roomTraps) {
        ++t.phaseA; ++t.phaseB; ++t.ticks;
        float angle=effectiveAngle(t)*kDeg;
        if (t.kind==2) {
            // FlameThrowerTile._update: every 100 ticks fire a BigTurretBullet along effectiveAngle().
            if (t.ticks%100) continue;
            float dirX=axis(std::sin(angle)), dirY=-axis(std::cos(angle));
            XY origin{t.pos.x+dirX*30.f, t.pos.y+dirY*50.f};
            float speedMult=.9f+Roll(0,1000)/1000.f*.2f;
            RoboBullet b{origin,{dirX*350.f*speedMult,dirY*350.f*speedMult},Capacity()/10.f,3.5f,true};
            b.source=26;
            b.angle=angle;
            bullets.push_back(b);
            PlaySfx(sndFlameTurretFire);
        } else if (t.kind==1) {
            // LaserTile.shoot: every 200 ticks, beam between both paired tiles' tformed(0,22).
            if (t.ticks%200 || t.target<0) continue;
            auto point=[](RoboTileTrap const& tile, float ly) {
                float r=tile.rotation*kDeg;
                return XY{tile.pos.x-std::sin(r)*ly*tile.scaleY, tile.pos.y+std::cos(r)*ly*tile.scaleY};
            };
            XY start=point(t,22.f), end=point(roomTraps[t.target],22.f);
            float dist=std::hypot(end.x-start.x,end.y-start.y);
            RoboBullet b{start,{},Capacity()/5.f,1.5f,true};
            b.origin=start;
            b.target=end;
            b.beamDuration=100; // StaticLaserBase: _loc1_ = 100
            b.staticBeam=true;
            b.pos={(start.x+end.x)*.5f,(start.y+end.y)*.5f};
            b.angle=std::atan2(end.y-start.y,end.x-start.x)-pi*.5f;
            b.beamScale={.5f+Roll(0,100)/100.f,dist/71.f};
            bullets.push_back(b);
            PlaySfx(sndLaserBeam);
        }
    }
}

void Game::StepCombat(float dt) {
    if ((gameTicks % 30) == 0)
        RoboCrashCheckpoint(std::format("combat begin tick={} room={},{} enemies={} bullets={} blocks={} effects={} player={:.1f},{:.1f}",
            gameTicks,roomX,roomY,enemies.size(),bullets.size(),blocks.size(),effects.size(),player.x,player.y));
    BuildRoutes();
    StepAmbush();
    for (auto& fx : effects) fx.life-=dt;
    std::erase_if(effects,[](auto& fx){return fx.life<=0;});
    for (auto& block : blocks) if (block.flash>0) --block.flash;
    StepTileTraps();
    for (int d=0; d<4; ++d) {
        // Door._update: doorOpen plays on the first opening step (minDelay guards multiple doors).
        // openProgress is an AS3 int, so each +-2.5 step truncates toward zero just like Flash.
        if (roomDoorOpen[d]) {
            if (doorOpen[d]==0.f) PlaySfx(sndDoorOpen);
            doorOpen[d]=float(int(std::min(doorOpen[d]+2.5f,100.f)));
        }
        else doorOpen[d]=float(int(std::max(doorOpen[d]-2.5f,0.f)));
    }
    std::vector<std::tuple<int,XY,int>> pending;
    for (auto& e : enemies) {
        if (e.hp<0) continue;
        UpdateEnemy(e,dt);
        if (e.hp<0 || e.frozen) continue;
        if (e.originalType==12 && e.created && e.toughness && e.ticks%80==0 && enemies.size()+pending.size()<48)
            pending.emplace_back(13,e.pos,e.toughness-1);
        if ((e.originalType==2 || e.originalType==37) && (e.ticks+e.offset)%200==0 &&
            e.created<15 && enemies.size()+pending.size()<48) {
            int child=e.originalType==37?35:e.cycle?13:4;
            if (child==4 && std::ranges::any_of(enemies,[](auto& other){return other.originalType==13 || other.originalType==35;})) e.cycle=child=13;
            pending.emplace_back(child,Offset(e.pos,e.created*2.4f,36),e.toughness);
            PlaySfx(sndEnemySpawn);
            ++e.created;
            effects.push_back({FX::Spawn,e.pos,.55f,.55f,76,{100,220,255,250}});
        }
    }
    for (auto [type,pos,toughness] : pending) SpawnEnemy(type==4?Kind::Alien:Kind::Spider,pos,type,toughness);
    pending.clear();
    auto rocketImpact = [&](RoboBullet const& b) {
        // GrenadeBulletBase.removeWithEffects / SpiderShot.kill.
        PlaySfx(sndRocketHit);
        EmitParticles("RocketExplosion",b.pos,0.f,int(RoboFxLayer::Floor));
    };
    auto wallImpact = [&](RoboBullet const& b) {
        if (b.explosive || b.missile) rocketImpact(b);
        else {
            if (detailHigh) EmitParticles("EnemyHit",b.pos,0.f,int(RoboFxLayer::Floor));
            PlaySfx(sndWallHit);
        }
    };
    for (auto& b : bullets) {
        b.age+=dt;
        b.life-=dt;
        b.frame=int(b.age*24);
        ++b.ticks;
        bool impactVisual=false;
        if (b.beamDuration) {
            if (b.staticBeam) {
                // LaserTileLaser / StaticLaserBase._update: fixed midpoint, random thickness,
                // full-length beam for 100 ticks; PlayerBase.handleCollisions hit box (fudge 0.5).
                XY d{b.target.x-b.origin.x,b.target.y-b.origin.y};
                float dist=std::hypot(d.x,d.y);
                b.pos={(b.origin.x+b.target.x)*.5f,(b.origin.y+b.target.y)*.5f};
                b.angle=std::atan2(d.y,d.x)-pi*.5f;
                b.beamScale={.5f+Roll(0,100)/100.f,dist/71.f};
                if (!b.staticHit) {
                    float hackW,hackH;
                    if (std::abs(d.y)>std::abs(d.x)) { hackW=8.f; hackH=dist*2.f; }
                    else { hackW=dist*2.f; hackH=8.f; }
                    // Player sprite is 45x45 (player_head001.png).
                    if (std::abs(player.x-b.pos.x)<.25f*(45.f+hackW) &&
                        std::abs(player.y-b.pos.y)<.25f*(45.f+hackH)) {
                        b.staticHit=true;
                        HitPlayer(b.damage,b.pos);
                        PlaySfx(sndPlayerLaserHit);
                        EmitParticles("LaserHit",player,0.f,int(RoboFxLayer::Floor));
                        for (int n=0;n<5;++n) EmitParticles("EnemyHit",player,0.f,int(RoboFxLayer::Floor));
                    }
                }
                if (b.ticks>b.beamDuration) b.life=0;
                continue;
            }
            float progress=float(b.ticks)/b.beamDuration;
            float head=std::min(1.f,3*progress), tail=std::clamp(1.5f*progress-.5f,0.f,1.f);
            XY d{b.target.x-b.origin.x,b.target.y-b.origin.y};
            b.pos={b.origin.x+d.x*(head+tail)*.5f,b.origin.y+d.y*(head+tail)*.5f};
            float projectileHeight=1.f;
            if (!b.enemy && b.item>=0 && b.item<int(assets.projectiles.size()) && assets.projectiles[b.item].tex)
                projectileHeight=std::max(1.f,assets.projectiles[b.item].Size().y);
            b.beamScale={1,(head-tail)*std::hypot(d.x,d.y)/(b.enemy?71.f:projectileHeight)};
            if (b.ticks==b.beamDuration/3+1) {
                if (b.enemy) {
                    if (Distance(player,b.pos)<52) HitPlayer(b.damage,b.origin);
                } else {
                    for (auto& e : enemies) if (Distance(e.pos,b.target)<50) {
                        if ((e.originalType==1 || e.originalType==38) && e.state==State::Idle) continue;
                        HitEnemy(e,b);
                    }
                    for (auto& block : blocks) if (Distance(block.pos,b.target)<50) DamageBlock(block,5);
                }
                EmitParticles("LaserHit",b.target,0.f,int(RoboFxLayer::Floor));
            }
            if (b.ticks>b.beamDuration) b.life=0;
            continue;
        }
        if (b.missile && b.ticks>1) {
            b.velocity.x+=7*std::sin(b.angle);
            b.velocity.y-=7*std::cos(b.angle);
        }
        int count=std::max(1,int(std::ceil(std::hypot(b.velocity.x,b.velocity.y)*dt/3)));
        for (int i=0;i<count && b.life>0;++i) {
            b.pos.x+=b.velocity.x*dt/count;
            b.pos.y+=b.velocity.y*dt/count;
            bool wallX=b.pos.x<10 || b.pos.x>790;
            bool wallY=b.pos.y<14 || b.pos.y>586;
            if (wallX || wallY) {
                bool bounce=!b.enemy && b.weaponIndex==4 && !b.bounced;
                if (!bounce) {
                    wallImpact(b);
                    impactVisual=true;
                    b.life=0;
                    break;
                }
                if (b.ticks<10) continue;
                if (wallX) b.velocity.x=-b.velocity.x;
                if (wallY) b.velocity.y=-b.velocity.y;
                b.pos={std::clamp(b.pos.x,10.f,790.f),std::clamp(b.pos.y,14.f,586.f)};
                b.angle=std::atan2(b.velocity.y,b.velocity.x)+pi*.5f;
                b.bounced=true;
                continue;
            }
            if (auto block=BlockAt(b.pos,3)) {
                constexpr int boxDamage[]{1,1,10,5,4};
                auto weaponDamage=b.weaponIndex>=0 && b.weaponIndex<int(std::size(boxDamage)) ? boxDamage[b.weaponIndex] : boxDamage[0];
                DamageBlock(*block,b.enemy ? (b.source==26 || b.source==25?5:1) : weaponDamage);
                wallImpact(b);
                impactVisual=true;
                b.life=0;
                break;
            }
            if (b.enemy) {
                if (Distance(player,b.pos)<17) {
                    EmitParticles("BulletHitPlayer",player,0.f,int(RoboFxLayer::Floor));
                    HitPlayer(b.damage,b.pos);
                    EmitParticles("EnemyHit",b.pos,0.f,int(RoboFxLayer::Floor));
                    PlaySfx(sndObjectHit);
                    impactVisual=true;
                    b.life=0;
                }
                continue;
            }
            for (auto& e : enemies) {
                if (e.hp<0 || Distance(e.pos,b.pos)>e.radius+3 || std::ranges::find(b.hits,e.id)!=b.hits.end()) continue;
                if ((e.originalType==1 || e.originalType==38) && e.state==State::Idle && !b.explosive) {
                    b.angle+=pi+(Roll(0,1)?1:-1)*Roll(20,40)*pi/180;
                    float speed=std::hypot(b.velocity.x,b.velocity.y);
                    b.velocity={std::sin(b.angle)*speed,-std::cos(b.angle)*speed};
                    b.hits.push_back(e.id);
                    effects.push_back({FX::Charge,e.pos,.18f,.18f,48,{130,228,255,220}});
                    break;
                }
                if (!b.explosive) HitEnemy(e,b);
                if (detailHigh) EmitParticles("EnemyHit",e.pos,0.f,int(RoboFxLayer::Floor));
                if (b.explosive) EmitParticles(Roll(0,1)?"Destroy":"Destroy2",b.pos,0.f,int(RoboFxLayer::Floor));
                if (!b.piercing) {
                    if (!b.explosive) PlaySfx(sndObjectHit);
                    b.life=0;
                    break;
                }
                b.hits.push_back(e.id);
            }
        }
        if (b.life<=0) {
            if ((b.explosive || b.missile) && !impactVisual) rocketImpact(b);
            if (b.explosive) Blast(b.pos,b.splashRadius,b.damage,b.enemy);
            if (b.source==30 && !enemies.empty() && enemies.size()<48) {
                SpawnEnemy(Kind::Spider,b.pos,13,1);
                effects.push_back({FX::Spawn,enemies.back().pos,.36f,.36f,48,{164,230,94,245}});
            }
        }
    }
    std::erase_if(bullets,[](auto& b){return b.life<=0;});
    std::erase_if(blocks,[](auto& b){return b.hp<0;});
    for (auto& e : enemies) if (e.hp<0 && !e.fallSilent) {
        MarkExplosion(e.pos);
        DoShrapnel(2,.0f,1.f,.79f,e.pos);
        EmitParticles(Roll(0,1)?"Destroy2":"Destroy",e.pos,0.f,int(RoboFxLayer::Floor));
        if (e.originalType==12 && !e.created) Shoot(e,e.heading,0,0,1,true);
        if (e.originalType==30 && !e.contact) for (int i=0;i<3;++i)
            pending.emplace_back(13,Offset(e.pos,i*2*pi/3,26),e.toughness+1);
        ++score;
        ++totalKills;
        int t=e.originalType;
        if (!e.speed) routeOrigin=-1;
        if (!e.contact && !e.flying) DropLoot(e.pos,t==13?0:t==25 || t==32 || t==34?2:1);
        if (!e.contact && level-1<=(episode+1)*3+2)
            queuedXP+=e.xpReward;
        PlaySfx(sndExplosion);
    }
    std::erase_if(enemies,[](auto& e){return e.hp<0;});
    for (auto [type,pos,toughness] : pending) SpawnEnemy(Kind::Spider,pos,type,toughness);
    for (auto pos : traps) {
        constexpr int types[]{13,13,11,0,15,29,35,36,32,36};
        int type=types[episode];
        for (int n=0;n<(episode==1 || episode==6?4:1);++n)
            SpawnEnemy(type==13 || type==35?Kind::Spider:Kind::Droid,pos,type,episode==9?2:1,true);
        PlaySfx(sndTrap);
        enraged=true;
        hasHadTrap=true;
        roomCleared=false;
        RefreshDoors();
    }
    traps.clear();
    for (auto& fx : effects) {
        float progress=1-fx.life/fx.maxLife;
        fx.frame=std::clamp(int(progress*100),0,99);
        fx.size=fx.radius*(.65f+.5f*progress);
    }
    StepRoomLights();
    StepParticles();
    if ((gameTicks % 30) == 0)
        RoboCrashCheckpoint(std::format("combat end tick={} room={},{} enemies={} bullets={} blocks={} effects={} player={:.1f},{:.1f}",
            gameTicks,roomX,roomY,enemies.size(),bullets.size(),blocks.size(),effects.size(),player.x,player.y));
}

void Game::DrawCombat() {
    auto frameAt = [](auto& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    auto vectorFrameAt = [](std::vector<xx::Frame>& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    if (auto* frame=frameAt(assets.pits,pitIndex)) DrawFrameStage(*frame,{0,0},{0,0});
    // GameLevel.getFloor: floor_base is multiplied by the per-episode ColorTransform
    // ({1.1,1,1} e1, {1,1.05,1.3} e2, {1.2,1.1,1} e3, {1,1.1,1.5} e4, {.9,.95,.9} e5,
    // {1.1,1,1} e6, {1,1.05,1.4} e7, {1,1.2,1.6} e10; the other decks stay untinted).
    static constexpr float epTint[10][3]{
        {1.1f,1.f,1.f},{1.f,1.05f,1.3f},{1.2f,1.1f,1.f},{1.f,1.1f,1.5f},{.9f,.95f,.9f},
        {1.1f,1.f,1.f},{1.f,1.05f,1.4f},{1.f,1.f,1.f},{1.f,1.f,1.f},{1.f,1.2f,1.6f}};
    auto tintChannel=[](int c,float k) { return uint8_t(std::clamp(int(std::lround(c*k)),0,255)); };
    float tr=epTint[std::clamp(episode,0,9)][0], tg=epTint[std::clamp(episode,0,9)][1], tb=epTint[std::clamp(episode,0,9)][2];
    for (auto& tile : tiles)
        DrawFrameStage(tile.base,tile.pos,{.5f,.5f},{1,1},{tintChannel(255,tr),tintChannel(255,tg),tintChannel(255,tb),255});
    for (auto& tile : tiles) if (auto* frame=frameAt(assets.tiles,tile.frame))
        DrawFrameStage(*frame,tile.pos,{.5f,.5f},{1,1},{tintChannel(160,tr),tintChannel(173,tg),tintChannel(185,tb),255});
    DrawRoomDecals(false);
    DrawFrameStage(assets.walls,{0,0},{0,0});
    DrawRoomDecals(true);
    DrawFloorMarks();
    auto pulseAlpha=[&](int phase,bool pulse,float speed,bool blink,int interval,float blinkAlpha) {
        int t=int(gameTicks)+phase;
        float a=1.f;
        if (blink && interval>0 && t%interval>interval/2) a*=blinkAlpha;
        if (pulse) a*=(1.f+std::sin(float(t)*2.f*speed*kDeg))/2.f;
        return a;
    };
    // RespawnPoint lives on z-order "" (below Background and Floor).
    if (roomHasRespawn) {
        bool active=enemies.empty();
        if (active) {
            DrawFrameStage(assets.respawnOn,respawnPos,{.5f,.5f});
            constexpr XY offsets[]{{-15,-14},{14,-15},{-13,14},{16,16}};
            auto previous=blend;
            BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
            for (int i=0;i<4;++i) {
                float a=pulseAlpha(respawnGlowPhase[i],true,1.f,false,0,1.f);
                uint8_t v=uint8_t(std::lround(std::clamp(a,0.f,1.f)*255.f));
                DrawFrameStage(assets.decalFree33,{respawnPos.x+offsets[i].x,respawnPos.y+offsets[i].y},
                    {.5f,.5f},{1.f,1.f},{v,v,v,255});
            }
            BlendFunc(previous);
        } else DrawFrameStage(assets.respawnOff,respawnPos,{.5f,.5f});
    }
    constexpr XY doors[]{{400,28},{772,300},{400,572},{28,300}};
    for (int d=0; d<4; ++d) if (HasAdjacentRoom(d)) {
        int frame=std::clamp(int(doorOpen[d]/100.f*10.f),0,int(assets.doorFrames.size())-1);
        if (frame>=0 && frame<int(assets.doorFrames.size()))
            DrawFrameStage(assets.doorFrames[frame],doors[d],{.5f,.5f},{1.f,1.f},xx::RGBA8_White,d*pi*.5f);
    }
    DrawParticleLayer(int(RoboFxLayer::Background));
    if (shopPos.x) {
        DrawFrameStage(assets.shop,shopPos,{.5f,.5f});
        auto previous=blend;
        BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
        auto glow=[&](xx::Frame& frame,XY offset,float scale,float alpha) {
            uint8_t v=uint8_t(std::lround(std::clamp(alpha,0.f,1.f)*255.f));
            DrawFrameStage(frame,{shopPos.x+offset.x,shopPos.y+offset.y},{.5f,.5f},{scale,scale},{v,v,v,255});
        };
        glow(assets.decalFree33,{0,1},1.8f,pulseAlpha(shopGlowPhase[0],true,1.9f,true,200,.5f));
        glow(assets.decalFree20,{22,1},1.f,pulseAlpha(shopGlowPhase[1],false,1.f,true,200,.5f));
        glow(assets.decalFree20,{-21,1},1.f,pulseAlpha(shopGlowPhase[2],false,1.f,true,200,.5f));
        BlendFunc(previous);
    }
    if (shuttlePos.x) DrawFrameStage(assets.shuttle,shuttlePos);
    for (auto& b : blocks) {
        if (b.frame<0) continue;
        if (auto* frame=frameAt(assets.props,b.frame)) {
            float propAlpha=std::clamp(b.alpha,0.f,1.f);
            DrawFrameStage(*frame,b.pos,{.5f,.5f},{b.scaleX,b.scaleY},
                {255,255,255,uint8_t(std::lround(propAlpha*255.f))},b.rotation*kDeg);
            if (b.flash>0) {
                auto previous=blend;
                BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
                DrawFrameStage(*frame,b.pos,{.5f,.5f},{b.scaleX,b.scaleY},
                    {uint8_t(std::lround(255*propAlpha)),uint8_t(std::lround(235*propAlpha)),
                     uint8_t(std::lround(220*propAlpha)),255},b.rotation*kDeg);
                BlendFunc(previous);
            }
        }
    }
    // decalSet LaserTile / FlameThrowerTile (Flash z-order "Player", created after floor props).
    for (auto& t : roomTraps) {
        auto* base=t.kind==1 ? &assets.laserTile : &assets.flameTile;
        float r=t.rotation*kDeg;
        auto child=[&](xx::Frame& frame,float localY,float alpha) {
            if (!frame.tex || alpha<=.002f) return;
            XY p{t.pos.x-std::sin(r)*localY*t.scaleY, t.pos.y+std::cos(r)*localY*t.scaleY};
            uint8_t v=uint8_t(std::lround(std::clamp(alpha,0.f,1.f)*255.f));
            DrawFrameStage(frame,p,{.5f,.5f},{t.scaleX,t.scaleY},{v,v,v,255},r);
        };
        if (base && base->tex) DrawFrameStage(*base,t.pos,{.5f,.5f},{t.scaleX,t.scaleY},xx::RGBA8_White,r);
        bool flash=false;
        for (auto& b : blocks) if (b.frame<0 && b.flash>0 && std::abs(b.pos.x-t.pos.x)<.5f && std::abs(b.pos.y-t.pos.y)<.5f) flash=true;
        auto previous=blend;
        BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
        if (flash && base && base->tex) DrawFrameStage(*base,t.pos,{.5f,.5f},{t.scaleX,t.scaleY},{255,235,220,230},r);
        if (t.kind==1) {
            // LaserTile_constructor: decal_free_33 blink+pulse at (0,15), pulse at (0,19).
            child(assets.decalFree33,15.f,pulseAlpha(t.phaseA,true,1.f,true,200,.5f));
            child(assets.decalFree33,19.f,pulseAlpha(t.phaseB,true,1.f,false,0,1.f));
        } else {
            // FlameThrowerTile_constructor: gun_flash_2 pulse 2.5 at (0,16), red_glow pulse 1 at (0,16).
            child(assets.flash,16.f,pulseAlpha(t.phaseA,true,2.5f,false,0,1.f));
            child(assets.redGlow,16.f,pulseAlpha(t.phaseB,true,1.f,false,0,1.f));
        }
        BlendFunc(previous);
    }
    DrawParticleLayer(int(RoboFxLayer::Floor));
    DrawRoomLights();
}

// ZOrder "Player" layer: enemies, enemy/player projectiles and (added in Draw) the
// player's weapons.  Drawn after the BelowPlayer layer (legs, riot shield) and before
// the PlayerHead layer (player robot head & shoulders).
void Game::DrawCombatActors() {
    auto frameAt = [](auto& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    for (auto& e : enemies) {
        int t=e.originalType;
        // ambushRoom hides every enemy until the ambush ends.
        if (ambushActive && e.teleporting>=0) continue;
        auto* frames=t>=0 && t<int(assets.bodies.size()) ? &assets.bodies[t] : nullptr;
        auto color=e.frozen ? xx::RGBA8{90,215,255,255} : e.flashTimer>0 ? xx::RGBA8{255,128,105,255}:xx::RGBA8_White;
        float fallScale=1.f;
        if (e.teleporting>=0 && e.teleporting<50)
            color.a=uint8_t(std::lround(color.a*std::clamp(e.teleporting/50.f,0.f,1.f)));
        if (e.fallProgress>0) {
            color.a=uint8_t(std::lround(color.a*std::clamp(1.f-.01f*e.fallProgress,0.f,1.f)));
            fallScale=std::clamp(1.f-.005f*e.fallProgress,0.f,1.f);
        }
        if ((t==4 || t==27 || t==25 || t==0 || (t==34 && e.state!=State::Idle) || t==1 || t==38) && !assets.legs.empty())
            DrawFrameStage(assets.legs[std::clamp(int(e.legPhase)%int(assets.legs.size()),0,int(assets.legs.size())-1)],e.legPos,{.5f,.5f},{fallScale,fallScale},color,e.legAngle);
        if ((t==15 || t==30) && !assets.bodies[12].empty())
            DrawFrameStage(assets.bodies[12][std::clamp(e.frame%int(assets.bodies[12].size()),0,int(assets.bodies[12].size())-1)],e.legPos,{.5f,.5f},{fallScale,fallScale},color,e.legAngle);
        if (t==32 && !assets.legs.empty()) for (auto pos : e.mounts)
            DrawFrameStage(assets.legs[std::clamp(int(e.legPhase)%int(assets.legs.size()),0,int(assets.legs.size())-1)],pos,{.5f,.5f},{fallScale,fallScale},color,e.legAngle);
        if (t==11 || t==26) DrawFrameStage(assets.turretBase,e.pos,{.5f,.5f},{fallScale,fallScale},color);
        xx::Frame* body=nullptr;
        if (frames && !frames->empty()) {
            if ((t==1 || t==38) && e.state==State::Idle && !assets.bodies[1].empty())
                body=&assets.bodies[1][std::clamp(std::min(e.cycle,e.period-e.cycle),0,int(assets.bodies[1].size())-1)];
            else body=&(*frames)[std::clamp(e.frame%int(frames->size()),0,int(frames->size())-1)];
        }
        if (body) DrawFrameStage(*body,e.spritePos,{.5f,.5f},{e.spriteScale*fallScale,e.spriteScale*fallScale},color,e.angle);
        if (t==32 && !assets.bodies[11].empty()) for (auto pos : e.mounts)
            DrawFrameStage(assets.bodies[11][0],pos,{.5f,.5f},{.65f*fallScale,.65f*fallScale},color,e.heading+pi*.5f);
    }
    for (auto& b : bullets) {
        if (b.beamDuration) continue;
        int shotIndex=b.missile?30:b.enemy?b.source:0;
        auto* frames=shotIndex>=0 && shotIndex<int(assets.shots.size()) ? &assets.shots[shotIndex] : nullptr;
        xx::Frame* sprite=nullptr;
        if (!b.enemy) sprite=frameAt(assets.projectiles,b.item);
        else if (frames && !frames->empty()) sprite=&(*frames)[std::clamp(b.frame%int(frames->size()),0,int(frames->size())-1)];
        if (!sprite) sprite=&assets.enemyBullet;
        bool additive=b.enemy || b.weaponIndex==0 || b.weaponIndex==4;
        if (additive) BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
        else BlendFunc(blendDefault);
        DrawFrameStage(*sprite,b.pos,{.5f,.5f},{1,1},xx::RGBA8_White,b.angle);
    }
    BlendFunc(blendDefault);
}

void Game::DrawCombatOverlay() {
    auto frameAt = [](auto& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    auto vectorFrameAt = [](std::vector<xx::Frame>& frames, int index) -> xx::Frame* {
        return index >= 0 && index < int(frames.size()) ? &frames[index] : nullptr;
    };
    constexpr XY doors[]{{400,28},{772,300},{400,572},{28,300}};
    auto pulseAlpha=[&](int phase,bool pulse,float speed,bool blink,int interval,float blinkAlpha) {
        int t=int(gameTicks)+phase;
        float a=1.f;
        if (blink && interval>0 && t%interval>interval/2) a*=blinkAlpha;
        if (pulse) a*=(1.f+std::sin(float(t)*2.f*speed*kDeg))/2.f;
        return a;
    };
    if (roomHasShip && assets.ship.tex) {
        DrawFrameStage(assets.ship,shipPos,{.5f,.5f});
        struct ShipGlow { xx::Frame* frame; XY off; float scale; bool pulse; float speed; bool blink; int interval; float blinkAlpha; };
        ShipGlow glows[] = {
            { &assets.pulse01, {46,-189}, 1.f, false, 0, true, 6, .8f },
            { &assets.pulse01, {-46,-188}, 1.f, false, 0, true, 6, .8f },
            { &assets.decalFree33, {6,138}, .73f, true, 1.f, false, 0, 1.f },
            { &assets.decalFree33, {-7,139}, .57f, true, 1.f, false, 0, 1.f },
            { &assets.decalFree20, {-71,-73}, 1.75f, true, 1.f, false, 0, 1.f },
            { &assets.decalFree20, {72,-74}, 1.79f, true, 1.f, false, 0, 1.f },
            { &assets.pulse04, {-7,-54}, 1.f, false, 0, true, 200, .1f },
            { &assets.pulse04, {8,-54}, 1.f, false, 0, true, 200, .1f },
        };
        auto previous=blend;
        BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
        for (int i=0;i<8;++i) {
            auto& g=glows[i];
            float a=pulseAlpha(shipGlowPhase[i],g.pulse,g.speed,g.blink,g.interval,g.blinkAlpha);
            uint8_t v=uint8_t(std::lround(std::clamp(a,0.f,1.f)*255.f));
            DrawFrameStage(*g.frame,{shipPos.x+g.off.x,shipPos.y+g.off.y},{.5f,.5f},{g.scale,g.scale},{v,v,v,255});
        }
        BlendFunc(previous);
    }
    for (int d=0; d<4; ++d) if (HasAdjacentRoom(d) && doorOpen[d]>=0.f) {
        float a=std::clamp(doorOpen[d]/30.f,0.f,1.f);
        if (a>0.001f) {
            uint8_t v=uint8_t(std::lround(a*255.f));
            DrawFrameStage(assets.doorMask,doors[d],{.5f,.5f},{1.f,1.f},{v,v,v,v},d*pi*.5f);
        }
    }
    // Flash stores light masks as opaque RGB on black. Batch them with additive blending.
    auto previousBlend=blend;
    BlendFunc({xx::BlendFactor::One,xx::BlendFactor::One,xx::BlendOp::Add});
    for (auto& b : bullets) if (b.beamDuration) {
        if (b.enemy) DrawFrameStage(assets.beam,b.pos,{.5f,.5f},b.beamScale,xx::RGBA8_White,b.angle);
        else if (auto* frame=frameAt(assets.projectiles,b.item)) DrawFrameStage(*frame,b.pos,{.5f,.5f},b.beamScale,xx::RGBA8_White,b.angle);
    }
    for (auto& e : enemies) if (e.glow>0.f && !(ambushActive && e.teleporting>=0) &&
        !(e.teleporting>=0 && e.teleporting<50)) {
        uint8_t v=uint8_t(std::lround(std::clamp(e.glow,0.f,1.f)*255.f));
        DrawFrameStage(e.originalType==33?assets.glow:assets.light,e.spritePos,{.5f,.5f},{1,1},
            {v,v,v,255},e.angle);
    }
    DrawParticleLayer(int(RoboFxLayer::AbovePlayer));
    for (auto& fx : effects) {
        auto color=fx.color;
        color.a=uint8_t(color.a*fx.life/fx.maxLife);
        auto sprite=[&](xx::Frame& image,float size) {
            if (!image.tex) return;
            float ratio=size/image.Size().y;
            DrawFrameStage(image,fx.pos,{.5f,.5f},{ratio,ratio},color,fx.angle);
        };
        switch (fx.kind) {
        case FX::Trail: if (auto* frame=vectorFrameAt(assets.trail,fx.frame*4/100)) sprite(*frame,fx.radius); break;
        case FX::Muzzle: sprite(assets.flash,fx.radius); break;
        case FX::Explosion:
            if (fx.frame<42) sprite(assets.flame,fx.size);
            if (auto* frame=vectorFrameAt(assets.smoke,fx.frame*15/100)) sprite(*frame,fx.size);
            break;
        case FX::Spawn: case FX::Charge: if (auto* frame=vectorFrameAt(assets.ring,fx.frame*11/100)) sprite(*frame,fx.size); break;
        case FX::Acid: if (!assets.shots[30].empty()) sprite(assets.shots[30][std::clamp(fx.frame*4/100,0,int(assets.shots[30].size())-1)],fx.radius); break;
        case FX::Hit: sprite(assets.flash,fx.size); break;
        }
    }
    BlendFunc(previousBlend);
    // GameLevel.createOverArrows: once the room is empty, an arrow (or the key
    // requirement icon for a locked exit) points at every usable door.
    auto current=FindRoom(roomX,roomY);
    bool levelEnd=current && current->Has(3);
    if (enemies.empty() && !ambushActive && !levelEnd) {
        for (int d=0; d<4; ++d) if (HasAdjacentRoom(d)) {
            float a=(d*90.f-90.f)*kDeg;
            XY p{400.f+std::cos(a)*350.f,300.f+std::sin(a)*250.f};
            constexpr int ddx[4]{0,1,0,-1}, ddy[4]{-1,0,1,0};
            auto target=FindRoom(roomX+ddx[d],roomY+ddy[d]);
            if (target && target->Has(1)) {
                // Locked key door: keyrequired.png. Once unlocked, Door.unlock removes its
                // over-arrow for the rest of the level, so nothing is drawn here.
                if (!unlocked.contains({target->x,target->y}) && assets.keyRequired.tex)
                    DrawFrameStage(assets.keyRequired,p,{.5f,.5f});
            } else if (assets.arrow.tex) {
                // The original leaves arrow.png unrotated at every usable door.
                DrawFrameStage(assets.arrow,p,{.5f,.5f});
            }
        }
    }
    DrawParticleLayer(int(RoboFxLayer::AfterAbovePlayer));
}
