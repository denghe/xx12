firenum = 200;
fireint = _global.missilefireintORIG;
dmg = _global.missiledmgORIG;
rad = _global.missileradORIG;
burstinc = 3;
burstnum = _global.missileburstnumORIG;
this.twrnum = _global.twrmissilenum;
_global.twrmissilenum++;
this.sync = function()
{
   firenum = Math.round(200 - Math.abs(fireint - 200) / _global.twrmissilenum * twrnum);
};
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      firenum--;
      if(firenum < fireint)
      {
         j = 0;
         while(j < burstnum + 1)
         {
            if(firenum == fireint - burstinc * j)
            {
               _root.attachMovie("missile","missile" + _global.pnum + 10000,_global.pnum + 10000);
               _root["missile" + _global.pnum + 10000]._x = this._parent._x - 10;
               _root["missile" + _global.pnum + 10000]._y = this._parent._y - 25;
               _root["missile" + _global.pnum + 10000].rad = rad;
               _root["missile" + _global.pnum + 10000].dmg = dmg;
               _global.missilefindtarget("missile" + _global.pnum + 10000);
               _root.missilefire.start();
               _global.pnum = _global.pnum + 1;
               if(j > burstnum - 1)
               {
                  firenum = 200;
               }
            }
            j++;
         }
      }
   }
};
