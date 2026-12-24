onClipEvent(load){
   speed = 0;
   inc = 0.08;
   speedmax = 1.3;
   mstop = 250;
   mstart = 10;
   mnum = 0;
   mmax1 = 60;
   mmax2 = 70;
   mmax3 = 80;
   gunwait = 50;
   Pgrav = 0.07;
   Pground = 80;
   Pxspeed = 3;
   Pyspeed = 2;
   Pdecel = 0.98;
   gunnum = 0;
   wallbuff = 400;
   this.firemissile = function()
   {
      _root.attachMovie("mmissile","mmissile" + _global.pnum + 10000,_global.pnum + 10000);
      _root["mmissile" + _global.pnum + 10000]._x = this._parent._x - 13;
      _root["mmissile" + _global.pnum + 10000]._y = this._parent._y - 65;
      _root["mmissile" + _global.pnum + 10000].rad = _global.mechmissilerad;
      _root["mmissile" + _global.pnum + 10000].dmg = _global.mechmissiledmg;
      _global.pnum = _global.pnum + 1;
      _root.missilefire.start();
   };
}
