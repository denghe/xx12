on(release){
   if(_global.money >= _global.wallcost)
   {
      _root.buyshit.start();
      _global.walllvl++;
      dmg = _global.maxhealth - _global.health;
      _global.maxhealth = _global.walllvl * 100;
      _global.health = _global.maxhealth - dmg;
      _global.dmghouse(0);
      _root.wall.gotoAndStop(_global.walllvl);
      if(_global.walllvl == _global.wallmax)
      {
         _root.buyscreen.btnwall.max.gotoAndStop(2);
      }
      _global.givemoney(- _global.wallcost);
      if(_global.walllvl < _global.wallmax)
      {
         _global.wallcost *= 2.5;
         _root.buyscreen.wallcost = "$" + _global.wallcost;
      }
      _global.buttoncheck();
   }
   else
   {
      _root.beep.start();
   }
}
