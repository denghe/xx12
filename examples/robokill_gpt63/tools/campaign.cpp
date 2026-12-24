// Accelerated input driver. Runs only in a temporary profile started by the hidden desktop test.
// Navigation uses room geometry and observed actors. Never edits a save or grants equipment.
#include "game.h"
#include <map>

namespace {
using Coord=std::pair<int,int>;
constexpr int dx[]{0,1,0,-1}, dy[]{-1,0,1,0};
constexpr XY exits[]{{400,28},{776,300},{400,572},{24,300}};
float Distance(XY a,XY b) { return std::hypot(a.x-b.x,a.y-b.y); }
XY Center(int i) { return {36.f+i%15*52,40.f+i/15*52}; }
int Cell(XY p) { return int((p.y-14)/52)*15+int((p.x-10)/52); }

struct Campaign {
    Game& g;
    std::ofstream log;
    int entrance{-1}, lastShop{-1};
    int ticks{}, retries{}, direction{-1}, lastEpisode{-1};
    std::set<std::tuple<int,int,int>> blocked;
    Game::Controls input{};
    explicit Campaign(Game& game):g(game),log(g.saveRoot/"campaign.log") {}

    void Record(const char* event) {
        log<<std::format("{} ticks={} mission={} room={},{} level={} xp={}+{} score={} cash={} hp={:.2f} keys={} rooms={} goals={} retries={} gear=",
            event,ticks,g.episode+1,g.roomX,g.roomY,g.level,g.xp,g.queuedXP,g.score,g.credits,g.shield,
            g.keys,g.cleared.size(),g.objectives.size(),retries);
        for (int i=0;i<8;++i) log<<g.gear[i].id<<',';
        log<<" player="<<int(g.player.x)<<','<<int(g.player.y)<<" enemies="<<g.enemies.size()<<" dir="<<direction;
        if (!g.enemies.empty()) log<<" enemy="<<g.enemies[0].originalType<<" at "<<g.enemies[0].pos.x<<','<<g.enemies[0].pos.y<<" hp="<<g.enemies[0].hp;
        if (g.enemies.empty()) {
            for (auto& p:g.pickups) if (Path(p.pos).x) log<<" pickup="<<p.pos.x<<","<<p.pos.y;
            for (auto& d:g.drops) if (d.x==g.roomX && d.y==g.roomY) log<<" drop="<<d.pos.x<<","<<d.pos.y;
        }
        log<<std::endl;
    }

    float Rating(Item it) const {
        if (!it.id || it.Required()>g.level) return 0;
        constexpr float weights[]{0,5,12,22,13,18,29,19,33,45,54,76,92,62,83,110};
        if (it.Gun()) return weights[it.id]*(1+.12f*(it.mods!=0)+it.rapid*.01f);
        return it.attribute*(it.id==17?4.f:it.id==16?1.f:it.id==21?.3f:.02f);
    }

    void Equip(bool shop) {
        for (int i=8;i<36;++i) {
            auto& it=g.gear[i];
            if (!it.id || !Rating(it)) continue;
            int worst=it.Gun()?0:4;
            for (int j=worst+1;j<(it.Gun()?4:8);++j)
                if (Rating(g.gear[j])<Rating(g.gear[worst])) worst=j;
            if (Rating(it)>Rating(g.gear[worst])) g.MoveItem(i,worst);
        }
        if (!shop) return;
        for (int i=8;i<36;++i) if (g.gear[i].id && g.gear[i].Required()<=g.level) g.MoveItem(i,63);
        for (int n=0;n<8;++n) {
            int buy=-1,slot=-1;
            float best=.001f;
            for (int i=36;i<64;++i) {
                auto it=g.gear[i];
                int cost=it.Value()*7;
                if (!it.id || cost>g.credits) continue;
                for (int j=it.Gun()?0:4;j<(it.Gun()?4:8);++j) {
                    float gain=(Rating(it)-Rating(g.gear[j]))/std::sqrt(float(cost));
                    if (gain>best) { best=gain; buy=i; slot=j; }
                }
            }
            if (buy<0) break;
            if (g.gear[slot].id) g.MoveItem(slot,63);
            g.MoveItem(buy,slot);
        }
    }

    int Plan() {
        // Prefer unvisited branches before the last objective. A locked destination costs a key.
        struct Visit { int x,y,first,depth; };
        std::vector<Visit> todo{{g.roomX,g.roomY,-1,0}};
        std::set<Coord> seen{{g.roomX,g.roomY}};
        int best=9999,choice=-1;
        for (size_t k=0;k<todo.size();++k) {
            auto [x,y,first,depth]=todo[k];
            auto room=g.FindRoom(x,y);
            bool goal=room->Has(3) || room->Has(4);
            if (k && (!g.cleared.contains({x,y}) || (goal && !g.objectives.contains({x,y})))) {
                int cost=depth+(goal?200:0)+(room->Has(1)?60:0);
                if (cost<best) { best=cost; choice=first; }
                if (!g.cleared.contains({x,y})) continue;
            }
            for (int d=0;d<4;++d) {
                int a=x+dx[d],b=y+dy[d];
                if (blocked.contains({x,y,d}) || seen.contains({a,b})) continue;
                auto next=g.FindRoom(a,b);
                if (!next || (next->Has(1) && !g.keys && !g.unlocked.contains({a,b}))) continue;
                seen.emplace(a,b);
                todo.push_back({a,b,k?first:d,depth+1});
            }
        }
        return choice;
    }

    XY Path(XY target) {
        int start=Cell(g.player),end=Cell(target);
        if (start==end) return target;
        std::array<int,165> parent{};
        parent.fill(-1);
        parent[start]=start;
        std::array<int,165> q{start};
        int tail=1;
        for (int i=0;i<tail && parent[end]<0;++i) {
            int a=q[i];
            for (int d=0;d<4;++d) {
                int x=a%15+dx[d],y=a/15+dy[d],b=x+15*y;
                if (x<0 || x>=15 || y<0 || y>=11 || parent[b]>=0 || g.floorGrid[b]=='.') continue;
                auto block=g.BlockAt(Center(b),14);
                if (block && (block->frame<0 || (block->frame>3 && block->frame!=6 && block->frame!=7 && block->frame!=18))) continue;
                parent[b]=a;
                q[tail++]=b;
            }
        }
        if (parent[end]<0) return {};
        int next=end;
        while (parent[next]!=start) next=parent[next];
        return Center(next);
    }

    Game::Controls Walk(XY target) {
        XY step=Path(target);
        if (!step.x) return {};
        auto axis=[](float delta){return delta>2?1.f:delta<-2?-1.f:0.f;};
        XY move{axis(step.x-g.player.x-11*g.playerVelocity.x),axis(step.y-g.player.y-11*g.playerVelocity.y)};
        if (Distance(step,target)<1 && (target.x<=24 || target.y<=28 || target.x>=776 || target.y>=572))
            move={axis(target.x-g.player.x),axis(target.y-g.player.y)};
        if (auto block=g.BlockAt(step,14)) {
            float dist=Distance(g.player,block->pos);
            return {dist<64?XY{}:move,block->pos,true};
        }
        return {move,step,false};
    }

    bool Visible(XY target) {
        int n=int(Distance(g.player,target)/12);
        for (int i=1;i<n;++i) {
            float t=float(i)/n;
            if (auto b=g.BlockAt({g.player.x+(target.x-g.player.x)*t,g.player.y+(target.y-g.player.y)*t},4))
                if (b->frame<0 || (b->frame>3 && b->frame!=6 && b->frame!=7 && b->frame!=18)) return false;
        }
        return true;
    }

    Game::Controls Fight() {
        bool laser=false;
        for (int i=0;i<4;++i) laser|=g.gear[i].Family()==3;
        float closest=1e6f;
        RoboEnemy const* target=nullptr;
        bool visible=false;
        for (auto& e:g.enemies) {
            float d=Distance(g.player,e.pos);
            bool clear=laser || Visible(e.pos);
            float cost=d+(clear?0:1000)+(e.originalType==34 && e.hp==e.maxHp?500:0);
            if (cost<closest) { target=&e; closest=cost; visible=clear; }
        }
        if (!target) return {};
        float dist=Distance(g.player,target->pos);
        float lead=laser?std::max(5.f,dist/50):dist/7;
        XY aim{target->pos.x+target->velocity.x*lead,target->pos.y+target->velocity.y*lead};
        if (Distance(g.player,aim)<33) {
            float a=std::atan2(target->pos.y-g.player.y,target->pos.x-g.player.x);
            aim={g.player.x+40*std::cos(a),g.player.y+40*std::sin(a)};
        }
        XY step=visible?target->pos:Path(target->pos);
        float best=-1e9f;
        XY move{};
        for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j) {
            float f=i && j?.7071f:1.f;
            XY future=g.player,v=g.playerVelocity;
            float score=0;
            for (int k=1;k<=17;++k) {
                v={(v.x+.2f*i*f)*.85f,(v.y+.2f*j*f)*.85f};
                g.MoveActor(future,{2*v.x,2*v.y},14);
                if (k%3!=2) continue;
                for (auto& b:g.bullets) if (b.enemy) {
                    XY pos{b.pos.x+b.velocity.x*k*.01f,b.pos.y+b.velocity.y*k*.01f};
                    score-=std::max(0.f,24-Distance(pos,future))*b.damage;
                }
                for (auto& e:g.enemies) {
                    XY pos{e.pos.x+e.velocity.x*k,e.pos.y+e.velocity.y*k};
                    score-=std::max(0.f,e.radius+55-Distance(pos,future))*7;
                }
            }
            float range=visible?(laser?280.f:145.f):0.f;
            score-=std::abs(Distance(step,future)-range);
            if (visible) score-=.05f*Distance(future,{400,300});
            if (g.roomTicks%1300>1050 || !step.x) score+=((g.roomTicks/250)%2?i:-i)*32+j*16;
            if (score>best) { best=score; move={float(i),float(j)}; }
        }
        return {move,aim,true};
    }

    Game::Controls Travel() {
        if (g.shopPos.x && lastShop!=g.episode) return Walk(g.shopPos);
        for (auto& p:g.pickups) {
            if (!Path(p.pos).x) continue;
            return Walk(p.pos);
        }
        for (auto& d:g.drops) if (d.x==g.roomX && d.y==g.roomY) {
            // Keep free slots for rare chests and incidental pickups along the route.
            int reserve=g.episode==8 ? 10 : 2;
            if (d.item.id>0 && std::count_if(g.gear.begin()+8,g.gear.begin()+36,[](auto& it){return !it.id;})<=reserve) continue;
            if (Path(d.pos).x) return Walk(d.pos);
        }
        if (direction<0) direction=Plan();
        if (direction<0 && entrance>=0) {
            direction=entrance;
            blocked.emplace(g.roomX+dx[entrance],g.roomY+dy[entrance],(entrance+2)%4);
        }
        if (direction<0) return {};
        if (!Path(exits[direction]).x) {
            blocked.emplace(g.roomX,g.roomY,direction);
            direction=-1;
            return {};
        }
        return Walk(exits[direction]);
    }

    bool Tick() {
        if (++ticks>2500000 || retries>250 || g.saveError || g.roomTicks>22000) {
            Record("FAIL");
            return false;
        }
        if (g.screen==RoboScreen::GameOver) {
            ++retries;
            Record("RETRY");
            g.BeginGame();
            return true;
        }
        if (g.screen==RoboScreen::LevelUp) {
            Record("LEVEL");
            g.ConfirmLevelUp();
            return true;
        }
        if (g.screen==RoboScreen::Complete) {
            Record("COMPLETE");
            if (g.episode==9) { Record("PASS"); return false; }
            direction=-1;
            g.NextMission();
            return true;
        }
        if (g.screen==RoboScreen::Shop) {
            lastShop=g.episode;
            Equip(true);
            Record("SHOP");
            g.screen=RoboScreen::Game;
        }
        if (g.roomTicks==0) {
            if (lastEpisode!=g.episode) { lastEpisode=g.episode; blocked.clear(); }
            entrance=direction<0?-1:(direction+2)%4;
            direction=-1;
            Record("ENTER");
        }
        if (g.roomTicks%20==0) Equip(false);
        if (g.roomTicks%2000==1999) Record("WAIT");
        if (g.enemies.empty()) input=g.roomCleared?Travel():Game::Controls{};
        else if (g.roomTicks%4==0 || !input.fire) input=Fight();
        g.StepGame(input);
        return true;
    }
};
}

void Game::RunCampaignTest() {
    static Campaign driver(*this);
    for (int i=0;i<300;++i) if (!driver.Tick()) {
        campaignTest=false;
        break;
    }
}
