on(release){
   _root.swordshit.unloadMovie();
   _global.gametype = 1;
   _global.score = 1;
   _global.gametypelabel = "campaign";
   _global.money = 0;
   _global.day = 1;
   _global.blitz = false;
   _root.gotoAndStop("fade");
   _global.setguys();
}
