on(release){
   _global.gametype = 5;
   _global.gametypelabel = "entertainer";
   _global.hardness = 3;
   _global.money = 0;
   _global.blitz = false;
   _root.swordshit.unloadMovie();
   _global.setguys();
   _global.swordnum = 0;
   _global.gun1 = "pistol";
   _global.gun = _global.gun1;
   _global.sworddmg = 1;
   _global.swordmaxhealth = 1;
   _global.walllvl = 1;
   _global.maxhealth = _global.walllvl * 100;
   _global.health = _global.maxhealth;
   _global.ztarget = 120;
   _global.pistolreload = _global.pistolreloadMAX;
   _global.ammo1 = _global[_global.gun1 + "maxammo"];
   _global.ammo2 = _global[_global.gun2 + "maxammo"];
   _global.ammo = _global.ammo1;
   _global.blitzwait = 40;
   _root.gotoAndStop("fade");
}
