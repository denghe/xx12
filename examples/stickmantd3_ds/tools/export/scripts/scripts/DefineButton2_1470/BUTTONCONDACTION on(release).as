on(release){
   this.startatbtn.setFocus();
   _global.gametype = 6;
   _global.sandboxing = true;
   if(this.startatbtn.selected == true)
   {
      _global.startat = true;
      _global.gametype = 1;
      _global.day = this.daynum.value - 1;
   }
   _global.money = this.moneynum.value;
   if(_global.sandboxmoney == true)
   {
      _global.money = 999999;
   }
   _root.wall.unloadMovie();
   _root.swordshit.unloadMovie();
   _global.walllvl = this.wallbtn.value;
   _global.maxhealth = 100 * _global.walllvl;
   _global.health = _global.maxhealth;
   _global.setguys();
   _global.swordnum = 0;
   _global.gunnernum = 0;
   _global.spartannum = 0;
   _global.spartanskilled = 0;
   if(_global.blitz == true)
   {
      _global.blitzwait = (100 - this.blitzspeed.value) * 2;
      _global[_global.blitztype + "num"] = 1;
   }
   if(_global.infiniteday == true)
   {
      _global.swordnum = this.swords.value;
      _global.gunnernum = this.gunners.value;
      _global.jeepnum = this.jeeps.value;
      _global.termnum = this.terms.value;
      _global.jetnum = this.jets.value;
      _global.apachenum = this.apaches.value;
      _global.tanknum = this.tanks.value;
      _global.mechnum = this.mechs.value;
   }
   _root.gotoAndStop("buy");
}
