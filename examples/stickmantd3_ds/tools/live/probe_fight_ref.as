function probe(){
    var f=gframe;
    if(f==20) _root.gotoAndStop(3);
    if(f==40){
        _global.gametype=1; _global.gametypelabel="campaign";
        _global.day=6; _global.money=1400; _global.health=100; _global.maxhealth=100; _global.walllvl=1;
        _global.setguys();
        _root.swordshit.unloadMovie();
        _root.gotoAndStop(4);
    }
    if(f==120) shot("live_fight_120");
    if(f==170) shot("live_fight_170");
    if(f==220) shot("live_fight_220");
    if(f==228) send("done",f);
}
