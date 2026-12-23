#include "movie.h"
#include <charconv>
#include <deque>
#include <fstream>
#include <iomanip>
#include <memory>
#include <numbers>
#include <random>

namespace hit {
V root, game;
bool keys[256]{}, lowQuality{}, gamepadAttackBoost{};
Clip* hover{};
Audio* audio{};
std::array<Symbol,2200> symbols;
static std::unordered_map<std::string,int> links;
static std::vector<std::unique_ptr<Clip>> objects;
static std::mt19937 rng{std::random_device{}()};
static bool pressed{};
void seed(unsigned value) { rng.seed(value); }
static std::string lower(std::string s) {
    for (auto& c:s) if (c>='A' && c<='Z') c+='a'-'A';
    return s;
}

// Timeline layers live below ActionScript's dynamic depth zero.
constexpr int baseDepth=-16384;
static void loadScene(std::filesystem::path const& path) {
    std::ifstream in(path);
    auto transform=[&](Placement& p) {
        int has;
        in>>has;
        if (has) in>>p.m.a>>p.m.b>>p.m.c>>p.m.d>>p.m.x>>p.m.y;
        in>>has;
        if (has) {
            for (auto& v:p.color.mult) { in>>v; v/=256; }
            for (auto& v:p.color.add) in>>v;
        }
    };
    Symbol* s=nullptr;
    int last=0, serial=0;
    auto advance=[&](int f) {
        while (last<f) {
            ++last;
            s->frames.at(last).layers=s->frames[last-1].layers;
        }
    };
    auto finish=[&] { if (s) advance(s->count()); };
    for (std::string op;in>>op;) {
        int i; in>>i;
        if (op=="sprite" || op=="button" || op=="field") {
            finish(); s=&symbols.at(i); last=0;
            if (op=="sprite") { int n; in>>n; s->frames.resize(n+1); }
            if (op=="button") in>>s->press>>s->over>>s->out;
            if (op=="field") in>>std::quoted(s->field)>>s->bounds.x>>s->bounds.y>>s->bounds.r>>s->bounds.b;
        } else if (op=="link") {
            std::string name; in>>std::quoted(name); links[name]=i;
        } else if (op=="state") {
            auto& p=s->button.emplace_back(); p.id=i;
            for (auto& v:p.states) in>>v;
            transform(p);
        } else {
            advance(i); auto& f=s->frames.at(i);
            if (op=="label") { std::string label; in>>std::quoted(label); s->labels[label]=i; }
            else if (op=="action") in>>f.actions.emplace_back();
            else if (op=="play" || op=="stereo") {
                auto& e=f.sounds.emplace_back(); in>>e.id>>e.loops>>e.end>>e.volume;
                if (op=="stereo") in>>e.right;
            }
            else if (op=="stream") in>>f.stream;
            else if (op=="remove") { int d; in>>d; f.layers.erase(d+baseDepth); }
            else if (op=="place") {
                int d,id,move,mask,ratio,enter,load; std::string name;
                in>>d>>id>>move>>mask>>ratio>>enter>>load>>std::quoted(name);
                d+=baseDepth;
                auto& p=f.layers[d];
                if (!move) p={};
                if (id) { p.id=id; p.serial=++serial; p.depth=d; }
                if (mask) p.mask=mask+baseDepth;
                if (ratio>=0) p.ratio=ratio;
                if (enter) p.enter=enter;
                if (load) p.load=load;
                if (!name.empty()) p.name=name;
                transform(p);
            } else throw std::runtime_error("Unknown scene record: "+op);
        }
        if (!in) throw std::runtime_error("Truncated scene");
    }
    finish();
    if (symbols[0].count()!=6) throw std::runtime_error("Missing scene");
}

std::string V::str() const {
    if (kind==String) return text;
    if (obj) return obj->name;
    if (kind==Undefined) return {};
    char tmp[64]; auto result=std::to_chars(tmp,tmp+64,n);
    return std::string(tmp,result.ptr);
}
V::operator bool() const {
    if (obj) return !obj->removed;
    if (fn) return true;
    return num()!=0 && !std::isnan(num());
}
bool V::operator==(V const& r) const {
    auto empty=[](V const& v) { return v.kind==Undefined || (v.obj && v.obj->removed); };
    if (empty(*this) || empty(r)) return empty(*this) && empty(r);
    if (obj || r.obj) return obj==r.obj;
    if (fn || r.fn) return fn==r.fn;
    if (kind==String && r.kind==String) return text==r.text;
    return num()==r.num();
}
Color Color::operator*(Color const& v) const {
    Color result;
    for (int i=0;i<4;++i) {
        result.mult[i]=mult[i]*v.mult[i];
        result.add[i]=add[i]+mult[i]*v.add[i];
    }
    return result;
}

static Matrix world(Clip* c) { return c->parent ? world(c->parent)*c->m : c->m; }
static Box transformed(Box b, Matrix const& m) {
    auto ax=m.a*b.x, ar=m.a*b.r, cy=m.c*b.y, cb=m.c*b.b;
    auto bx=m.b*b.x, br=m.b*b.r, dy=m.d*b.y, db=m.d*b.b;
    return {m.x+std::min(ax,ar)+std::min(cy,cb),m.y+std::min(bx,br)+std::min(dy,db),
            m.x+std::max(ax,ar)+std::max(cy,cb),m.y+std::max(bx,br)+std::max(dy,db)};
}
static Box bounds(Clip* c) {
    Box b=symbols[c->id].bounds;
    for (auto [depth,child]:c->children) {
        auto t=transformed(bounds(child),child->m);
        if (t.r==t.x && t.b==t.y) continue;
        if (b.r==b.x && b.b==b.y) b=t;
        else b={std::min(b.x,t.x),std::min(b.y,t.y),std::max(b.r,t.r),std::max(b.b,t.b)};
    }
    return b;
}
void Clip::matrix(Matrix const& mat) {
    m=mat; sx=std::hypot(m.a,m.b); sy=std::hypot(m.c,m.d);
    rotation=std::atan2(m.b,m.a);
    if (m.a*m.d<m.b*m.c) sy=-sy;
}
V get(V const& receiver,std::string key) {
    Clip* c=receiver.obj;
    if (!c || c->removed) return {};
    key=lower(std::move(key));
    if (key=="_parent") return c->parent;
    if (key=="_x") return c->m.x;
    if (key=="_y") return c->m.y;
    if (key=="_xscale") return c->sx*100;
    if (key=="_yscale") return c->sy*100;
    if (key=="_rotation") return c->rotation*180/std::numbers::pi;
    if (key=="_currentframe") return c->frame;
    if (key=="_width" || key=="_height") {
        auto b=transformed(bounds(c),c->m);
        return key=="_width" ? b.r-b.x : b.b-b.y;
    }
    auto it=c->props.find(key);
    if (it!=c->props.end()) return it->second;
    return {};
}
void set(V const& receiver,std::string key,V value) {
    auto c=receiver.obj;
    if (!c || c->removed) return;
    key=lower(std::move(key));
    if (key=="_quality") { lowQuality=lower(value.str())=="low"; return; }
    if (key=="_x" || key=="_y" || key=="_xscale" || key=="_yscale" || key=="_rotation") {
        double x=value.num(); if (!std::isfinite(x)) return;
        c->changed=true;
        if (key=="_x") c->m.x=std::trunc(x*20)/20;
        else if (key=="_y") c->m.y=std::trunc(x*20)/20;
        else {
            if (key=="_xscale") c->sx=x/100;
            if (key=="_yscale") c->sy=x/100;
            if (key=="_rotation") c->rotation=std::remainder(x,360)*std::numbers::pi/180;
            double co=std::cos(c->rotation), si=std::sin(c->rotation);
            c->m.a=co*c->sx; c->m.b=si*c->sx; c->m.c=-si*c->sy; c->m.d=co*c->sy;
        }
    } else c->props.insert_or_assign(std::move(key),std::move(value));
}

// Commands can replace their own clip, or enqueue other frame actions. Finish
// the current script first. Keep detached instances valid until the queue drains.
struct Event { Clip* c; int id, generation; };
static std::deque<Event> pending;
static int updatePhase{};
std::unordered_map<Clip*,RenderState> previousStates;
static void drain() {
    while (!pending.empty()) {
        auto [c,id,gen]=pending.front(); pending.pop_front();
        if (c->removed || (gen && gen!=c->generation)) continue;
        if (id) action(id,c);
        else if (auto fn=get(c,"onenterframe").fn) fn(c,{});
    }
}
void Clip::remove() {
    if (removed) return;
    removed=true;
    if (hover==this) hover=nullptr;
    if (audio && (soundId || id==1257 || id==1392 || id==1396)) audio->stop(this);
    if (parent) {
        parent->children.erase(depth);
        auto it=parent->props.find(name);
        if (it!=parent->props.end() && it->second.obj==this) parent->props.erase(it);
    }
    while (!children.empty()) children.begin()->second->remove();
}
static Clip* create(Clip* parent,Placement const& p) {
    Clip* c=objects.emplace_back(std::make_unique<Clip>()).get();
    static_cast<Placement&>(*c)=p;
    c->parent=parent; c->matrix(p.m);
    if (parent) {
        auto it=parent->children.find(c->depth);
        if (it!=parent->children.end()) it->second->remove();
        parent->children[c->depth]=c;
        if (!p.name.empty()) set(parent,p.name,c);
    }
    if (p.id==1745) game=c;
    if (p.load) pending.push_back({c,p.load,0});
    if (!symbols[p.id].button.empty()) c->buttonState(0);
    if (symbols[p.id].count()>0) c->seek(1,true);
    return c;
}
void Clip::buttonState(int state) {
    while (!children.empty()) children.begin()->second->remove();
    for (auto p:symbols[id].button) if (p.states[state]) {
        p.depth=int(children.size())+baseDepth; create(this,p);
    }
}
bool Clip::atLabel(std::string const& label) const {
    if (removed || id<0) return false;
    auto const& labels=symbols[id].labels;
    auto it=labels.find(label);
    return it!=labels.end() && frame==it->second;
}
void Clip::seek(int number,bool play) {
    auto const& s=symbols[id];
    if (s.count()<=0 || number<=0 || removed) return;
    playing=play && s.count()>1;
    number=std::min(number,s.count());
    if (frame==number) return;
    auto const& f=s.frames[number];
    auto const& prev=s.frames[frame];
    if (audio && (id==1396 || id==1392 || id==1257) && number!=frame+1) audio->stop(this);
    frame=number; ++generation;
    for (auto const& [dep,p]:prev.layers) {
        auto next=f.layers.find(dep);
        if (next!=f.layers.end() && next->second.serial==p.serial) continue;
        auto it=children.find(dep);
        if (it!=children.end() && it->second->serial==p.serial) it->second->remove();
    }
    // Flash reconstructs a seek's destination from the highest occupied depth
    // down. This also determines ordering of the next enterFrame callbacks.
    for (auto itLayer=f.layers.rbegin();itLayer!=f.layers.rend();++itLayer) {
        auto const& [dep,p]=*itLayer;
        auto prevIt=prev.layers.find(dep);
        if (prevIt==prev.layers.end() || prevIt->second.serial!=p.serial) { create(this,p); continue; }
        auto it=children.find(dep);
        if (it==children.end() || it->second->serial!=p.serial) continue;
        Clip* child=it->second;
        if (!child->changed) { child->matrix(p.m); child->color=p.color; }
        child->ratio=p.ratio;
    }
    if (audio) {
        if (f.stream) audio->start(this,{f.stream});
        for (auto const& e:f.sounds) audio->start(nullptr,e);
    }
    for (int a:f.actions) pending.push_back({this,a,generation});
}

V call(V receiver,std::string_view method,Args args) {
    auto c=receiver.obj;
    V a=arg(args,0), b=arg(args,1);
    if (method=="abs") return std::abs(a.num());
    if (method=="cos") return std::cos(a.num());
    if (method=="sin") return std::sin(a.num());
    if (method=="atan2") return std::atan2(a.num(),b.num());
    if (method=="int") return std::trunc(a.num());
    if (method=="random") {
        int n=int(a.num()); return n>0 ? std::uniform_int_distribution<int>(0,n-1)(rng) : 0;
    }
    if (method=="isdown") return keys[int(a.num())&255];
    if (method=="getbytesloaded" || method=="getbytestotal") return 2754983;
    if (method=="object" || method=="color" || method=="sound") {
        auto o=objects.emplace_back(std::make_unique<Clip>()).get();
        o->id=-1; o->playing=false;
        if (a.obj) set(o,"target",a);
        return o;
    }
    if (!c || c->removed) return {};
    if (method=="stopallsounds") { if (audio) audio->stopAll(); }
    else if (method=="attachsound") c->soundId=links.at(lower(a.str()));
    else if (method=="setvolume" || method=="setpan") {
        if (method=="setvolume") c->volume=int(a.num()); else c->pan=int(a.num());
        if (audio) audio->adjust(c);
    } else if (method=="start") { if (audio && c->soundId) audio->start(c,{c->soundId,int(b.num())}); }
    else if (method=="stop") { c->playing=false; if (audio && c->soundId) audio->stop(c); }
    else if (method=="play") c->playing=true;
    else if (method=="nextframe") c->seek(c->frame+1,false);
    else if (method=="gotoandplay" || method=="gotoandstop") {
        int n=int(a.num());
        if (a.kind==V::String) {
            auto const& labels=symbols[c->id].labels; auto it=labels.find(lower(a.text));
            if (it!=labels.end()) n=it->second;
        }
        c->seek(n,method=="gotoandplay");
    } else if (method=="attachmovie") {
        Placement p; p.id=links.at(lower(a.str())); p.name=lower(b.str()); p.depth=int(arg(args,2).num());
        return create(c,p);
    } else if (method=="removemovieclip") {
        if (a.obj && a.obj->depth>=0) a.obj->remove();
    } else if (method=="swapdepths" && c->parent) {
        int d=int(a.num()); auto& siblings=c->parent->children;
        if (d!=c->depth) {
            auto it=siblings.find(d);
            if (it==siblings.end()) siblings.erase(c->depth);
            else { it->second->depth=c->depth; siblings[c->depth]=it->second; }
            c->depth=d; siblings[d]=c;
        }
    } else if (method=="localtoglobal") {
        auto m=world(c); double x=get(a,"x").num(),y=get(a,"y").num();
        set(a,"x",m.a*x+m.c*y+m.x); set(a,"y",m.b*x+m.d*y+m.y);
    } else if (method=="settransform") {
        if (auto target=get(c,"target").obj) {
            for (int i=0;i<4;++i) {
                std::string k(1,"rgba"[i]);
                target->color.mult[i]=float(get(a,k+"a").num()/100);
                target->color.add[i]=float(get(a,k+"b").num());
            }
            target->changed=true;
        }
    } else if (auto fn=get(c,std::string(method)).fn) {
        return fn(method=="f_healthbar" ? receiver : game,args);
    }
    return {};
}

static Clip* hitTest(Clip* c,Matrix m,double x,double y) {
    m=m*c->m;
    for (auto const& p:symbols[c->id].button) if (p.states[3]) {
        auto b=transformed(symbols[p.id].bounds,m*p.m);
        if (x>=b.x && x<b.r && y>=b.y && y<b.b) return c;
    }
    for (auto it=c->children.rbegin();it!=c->children.rend();++it)
        if (auto h=hitTest(it->second,m,x,y)) return h;
    return nullptr;
}
static void collectButtons(Clip* c,Matrix const& parent,std::vector<ButtonTarget>& out) {
    Matrix m=parent*c->m;
    bool found=false;
    ButtonTarget target;
    target.clip=c;
    target.pressAction=symbols[c->id].press;
    for (auto const& p:symbols[c->id].button) if (p.states[3]) {
        auto b=transformed(symbols[p.id].bounds,m*p.m);
        if (!found) {
            target.bounds=b;
            target.centerX=(b.x+b.r)*0.5;
            target.centerY=(b.y+b.b)*0.5;
            found=true;
        } else {
            target.bounds.x=std::min(target.bounds.x,b.x);
            target.bounds.y=std::min(target.bounds.y,b.y);
            target.bounds.r=std::max(target.bounds.r,b.r);
            target.bounds.b=std::max(target.bounds.b,b.b);
        }
    }
    if (found) out.push_back(target);
    for (auto it=c->children.rbegin();it!=c->children.rend();++it)
        collectButtons(it->second,m,out);
}
void buttons(std::vector<ButtonTarget>& out) {
    out.clear();
    if (root.obj) collectButtons(root.obj,{},out);
}
void pointer(double x,double y,bool down) {
    auto h=hitTest(root.obj,{},x,y);
    if (h!=hover) {
        if (hover) { hover->buttonState(0); action(symbols[hover->id].out,hover->parent); }
        hover=h;
        if (h) { h->buttonState(1); action(symbols[h->id].over,h->parent); }
    }
    if (h && down!=pressed) {
        h->buttonState(down?2:1);
        if (down) action(symbols[h->id].press,h->parent);
    }
    pressed=down; drain();
}

static void mark(Clip* c) {
    if (!c || c->marked) return;
    c->marked=true;
    for (auto [d,child]:c->children) mark(child);
    for (auto const& [k,v]:c->props) mark(v.obj);
}
void tick() {
    // AVM1 broadcasts in reverse creation order. A newly attached clip starts
    // at frame one and must not receive its first enterFrame on the same tick.
    for (size_t i=objects.size();i--;) {
        auto c=objects[i].get();
        if (c->removed || c->id<0) continue;
        if (c->enter || c->props.contains("onenterframe")) pending.push_back({c,c->enter,0});
        if (c->playing) c->seek(c->frame==symbols[c->id].count()?1:c->frame+1,true);
    }
    drain();
    if (game.obj && game.obj->removed) game={};
    mark(root.obj);
    std::erase_if(objects,[](auto const& o){
        if (o->marked) { o->marked=false; return false; }
        if (o->soundId && audio) audio->stop(o.get());
        return true;
    });
}
bool tick120() {
    // Keep the public simulation clock at 120 Hz while preserving the source
    // movie's 30 Hz callback and timeline cadence.
    updatePhase = (updatePhase + 1) % movieSteps;
    if (updatePhase == 0) {
        snapshot();
        tick();
        return true;
    }
    return false;
}
void snapshot() {
    previousStates.clear();
    for (auto const& object : objects) {
        if (!object->removed) previousStates.emplace(object.get(), RenderState{
            object->m, object->color, object->frame, object->generation, object->ratio});
    }
}
void init(std::filesystem::path const& assets, bool buildCpuMips) {
    loadScene(assets/"scene.txt"); loadArt(assets/"art.bin", buildCpuMips);
    root=create(nullptr,{}); drain();
}
}
