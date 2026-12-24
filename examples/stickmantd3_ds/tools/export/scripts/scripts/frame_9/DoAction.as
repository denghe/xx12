_root.birds.stop();
birds.start();
birds.onSoundComplete = function()
{
   birds.start();
};
_global.givemoney(0);
_global.guydepthnum = 2000;
_global.jeepmaxhealth = 5;
_root.money._x = 640;
_global.ztimer = 0;
_global.zseconds = 60;
_global.zminutes = 0;
_root.spartatext.removeMovieClip();
_root.attachMovie("spartatext","spartatext",5000);
_root.spartatext._x = 20;
_root.spartatext._y = 30;
_root.spartatext.num = "0:00";
_global.jeepnum = 10;
type = "jeep";
i = 0;
while(i < _global[type + "num"])
{
   _root.attachMovie(type,type + i,_global.guydepthnum);
   _global.guydepthnum++;
   _global[type + "reset"](type + i);
   _root[type + i].badguy = false;
   i++;
}
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      if(_global.zseconds < 1)
      {
         _global.youwin();
         _global.score = _global.money;
         _global.scoretype = "";
      }
      else
      {
         _global.ztimer = _global.ztimer + 1;
         if(_global.ztimer > 31)
         {
            _global.ztimer = 0;
            _global.zseconds = _global.zseconds - 1;
            if(_global.zseconds > 9)
            {
               _root.spartatext.num = "0:" + _global.zseconds;
            }
            else
            {
               _root.spartatext.num = "0:0" + _global.zseconds;
            }
         }
      }
      i = 0;
      while(i < _global.jeepnum)
      {
         j = "jeep" + i;
         if(_root[j].action == "walk")
         {
            if(_root[j].dir == 0)
            {
               if(_root[j]._x > _root[j].Tx)
               {
                  _global.jeepreset(j);
               }
               if(_root[j]._x > -250 and _root[j].sounded == false)
               {
                  _root[j].sounded = true;
                  _root.jeepgo.start();
               }
            }
            else
            {
               if(_root[j]._x < _root[j].Tx)
               {
                  _global.jeepreset(j);
               }
               if(_root[j]._x < 700 and _root[j].sounded == false)
               {
                  _root[j].sounded = true;
                  _root.jeepgo.start();
               }
            }
            _root[j]._x += _root[j].speed;
         }
         i++;
      }
      if(_global.pnum > 1000)
      {
         _global.pnum = 0;
      }
      if(_global.shakin == true and _global.effects == true)
      {
         _root._x = random(shake) - shake / 2;
         _root._y = random(shake) - shake / 2;
         _global.shake -= 0.5;
         if(_global.shake < 1)
         {
            _root._x = 0;
            _root._y = 0;
            _global.shake = 0;
            _global.shakin = false;
         }
      }
      else
      {
         _root._x = 0;
         _root._y = 0;
      }
   }
};
_root.onMouseDown = function()
{
   if(_global.daygo == true and _global.fisting == false)
   {
      if(_root._ymouse > 250)
      {
         Y = _root._ymouse;
      }
      else
      {
         Y = 250;
      }
      _root.attachMovie("fisty","fisty",_global.pnum + 10000);
      _root.fisty._x = _root._xmouse;
      _root.fisty._y = Y;
      _global.pnum = _global.pnum + 1;
      _global.fisting = true;
   }
};
