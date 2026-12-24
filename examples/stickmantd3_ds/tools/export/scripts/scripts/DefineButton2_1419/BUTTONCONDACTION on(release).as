on(release){
   _root.swordshit.unloadMovie();
   _global.gametype = 2;
   _global.gametypelabel = "flag";
   _global.money = 70000;
   _global.blitz = true;
   _global.blitztype = "gunner";
   _global.setguys();
   _global.swordnum = 20;
   _global.termnum = 1;
   _global.blitzwait = 60;
   _global.dayover();
   _root.gotoAndStop("fade");
   _root.gotoAndStop("buy");
}
