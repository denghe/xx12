#include "movie.h"
#include "xx_opus.h"
#include <fstream>
#include <iostream>

using namespace hit;
static std::filesystem::path output;
static void require(bool ok,std::string message) {
    if (!ok) throw std::runtime_error(message);
}
static void click(int x,int y,int id) {
    pointer(x,y,false);
    require(hover && hover->id==id,"Missing button "+std::to_string(id));
    pointer(x,y,true); pointer(-1,-1,false);
}
static void capture(std::string name) {
    if (output.empty()) return;
    render();
    std::ofstream out(output/(name+".rgba"),std::ios::binary);
    out.write(reinterpret_cast<char const*>(pixels),sizeof pixels);
    require(out.good(),"Cannot write "+name);
}
static void knockDown(V kid) {
    set(kid,"health",0);
    call(kid,"gotoandstop",{"hitground1"});
}

// Only the first 1,000 ticks are input-only. The later probes deliberately
// trigger life-cycle transitions without relying on a particular random walk.
static void replay() {
    std::ofstream log;
    if (!output.empty()) log.open(output/"state.txt");
    for (int f=1;f<=2890;++f) {
        keys[39]=f>600 && f<=696;
        keys[40]=f>604 && f<=608;
        keys[65]=f>694 && f<=780 && (f-1)%9<4;
        keys[83]=f>780 && f<=855 && (f-1)%10<4;
        switch (f) {
        case 20: click(176,177,1059); break;
        case 210: click(620,20,1071); break;
        case 310: click(135,360,1221); break;
        case 1010: knockDown(get(game,"kid1")); break;
        case 1130: {
            auto d=get(game,"dude1");
            set(d,"health",0);
            call(game,"f_checkdead",{d});
            break;
        }
        case 1790: call(get(root,"ending_fader"),"gotoandplay",{2}); break;
        }
        tick();
        // The projector probe resumes a stopped timeline with play(), not
        // gotoAndPlay(n): its next frame advances on the following tick.
        if (f==1370) click(120,405,2042);
        if (f==2740) click(450,60,1983);
        switch (f) {
        case 10: case 45: case 100: case 200: case 300: case 370: case 450:
        case 580: case 640: case 690: case 700: case 715: case 730: case 750: case 775:
        case 800: case 820: case 860: case 920: case 990: case 1110: case 1190:
        case 1350: case 1770: case 1900: case 2300: case 2730: case 2880: break;
        default: continue;
        }
        auto d=get(game,"dude1"),k=get(game,"kid1");
        auto name="f"+std::to_string(f);
        std::string line=name+" "+std::to_string(root.obj->frame);
        for (auto v:{get(game,"_x"),get(game,"_y"),get(game,"checkpoint"),get(game,"kills_goal"),
                     get(d,"x"),get(d,"y"),get(d,"_currentframe"),get(d,"health"),get(k,"x"),get(k,"y"),
                     get(k,"health"),get(k,"_currentframe"),get(game,"combo_count"),get(d,"rage"),
                     get(d,"_xscale"),get(get(d,"body"),"_currentframe"),get(k,"speed_x"),get(k,"speed_y")})
            line+=","+(v.kind==V::Undefined ? "undefined" : v.str());
        std::cout<<line<<std::endl;
        if (log.is_open()) log<<line<<'\n';
        capture(name);
        auto check=[&](V v,double n) {
            require(v.kind==V::Number && std::abs(v.num()-n)<.00001,name+" expected "+std::to_string(n)+", got "+v.str());
        };
        if (f==10) check(root.obj->children.begin()->second->frame,140);
        if (f==300) check(root.obj->children.begin()->second->frame,810);
        if (f==370) check(get(game,"_x"),2343.1);
        if (f==580) { check(get(d,"x"),-1152.6); check(get(k,"health"),60); }
        if (f==640) { check(get(game,"_x"),1056.65); check(get(d,"y"),255); }
        if (f==700) { check(get(k,"health"),55); check(get(d,"rage"),96); }
        if (f==715) { check(get(k,"health"),45); check(get(game,"combo_count"),3); }
        if (f==730) { check(get(k,"health"),37); check(get(d,"rage"),366); }
        if (f==750) { check(get(k,"health"),32); check(get(game,"combo_count"),5); check(get(d,"rage"),446); }
        if (f==820) check(get(d,"_currentframe"),8);
        if (f==1110) check(get(game,"checkpoint"),1);
        if (f==1350) check(get(get(root,"over"),"_currentframe"),105);
        if (f==1770) check(get(d,"health"),100);
        if (f==2730) check(get(get(root,"end"),"_currentframe"),845);
        if (f==2880) check(root.obj->frame,3);
    }
}
// Exercise the original wave callbacks, scrolling triggers and boss intros.
// Force hitground instead of pretending that this is a human playthrough.
static void waves() {
    std::ofstream log;
    if (!output.empty()) log.open(output/"waves.txt");
    auto advance=[](int n) { while (n-->0) tick(); };
    advance(300);
    auto d=get(game,"dude1");
    require(bool(d),"No player after restart");
    keys[81]=true; tick(); keys[81]=false; tick();
    require(lowQuality,"Q did not change quality");
    keys[81]=true; tick(); keys[81]=false; tick();
    require(!lowQuality,"Q did not restore quality");
    constexpr int goals[]={1,4,3,4,4,4,3,2,6,4,3}; // Adobe probe, tools/waves.as
    for (int cp=0;cp<=10;++cp) {
        require(get(game,"checkpoint")==cp,"Missing checkpoint "+std::to_string(cp));
        for (int i=0;i<350;++i) {
            call(game,"f_scroll",{8,false});
            if (get(game,"checkpoint_x")==get(get(game,"limit_bottomright"),"x")) break;
        }
        call(game,"f_setxy",{d,V(220)-get(game,"_x"),get(d,"y")});
        if (cp==1) {
            auto horse=get(game,"object5");
            for (int i=0;i<3;++i) call(horse,"punch_function",{horse});
        }
        advance(100);
        require(get(game,"kills_goal")==goals[cp],"Wrong goal at "+std::to_string(cp));
        capture("wave"+std::to_string(cp));
        std::cout<<"wave "<<cp<<" goal="<<get(game,"kills_goal").str()<<" kids=";
        std::vector<V> kids;
        for (int i=1;i<=get(game,"total_kids").num();++i) {
            auto kid=get(game,"kid"+std::to_string(i));
            if (!kid) continue;
            std::cout<<kid.obj->id<<':'<<kid.obj->frame<<',';
            kids.push_back(kid);
        }
        std::cout<<std::endl;
        if (log.is_open()) log<<'f'<<cp<<" 3,"<<cp<<','<<get(game,"kills_goal").str()<<','<<get(game,"_x").str()<<','<<kids.size()<<'\n';
        for (auto kid:kids) knockDown(kid);
        advance(90);
    }
    advance(130);
    require(root.obj->frame==5,"No ending after boss death");
    capture("wave11");
    if (log.is_open()) log<<"f11 5\n";
}
int main(int argc,char** argv) try {
    std::filesystem::path assets=argc>1?argv[1]:"assets";
    {
        xx::List<float> samples;
        int decoded=0;
        for (auto const& item:std::filesystem::directory_iterator(assets/"audio")) {
            if (item.path().extension()!=".opus") continue;
            require(xx::LoadOpusFilePath(samples,item.path())>0 && samples.len,"Audio: "+item.path().string());
            ++decoded;
        }
        require(decoded==77,"Missing sound assets");
        std::cout<<decoded<<" sounds decoded\n";
    }
    init(assets); seed(1);
    if (argc>2) { output=argv[2]; std::filesystem::create_directories(output); }
    replay();
    waves();
    return 0;
} catch(std::exception const& e) { std::cerr<<e.what()<<'\n'; return 1; }
