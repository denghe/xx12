on(release){
   _root.swordshit.unloadMovie();
   _global.gametype = 3;
   _global.gametypelabel = "sparta";
   _global.blitz = true;
   _global.score = 0;
   _global.blitztype = "sword";
   _global.setguys();
   _global.swordnum = 20;
   _global.spartannum = 0;
   _global.spartanskilled = 0;
   _global.blitzwait = 60;
   _root.select.start();
   _global.money = 120000;
   _root.gotoAndStop("buy");
}
