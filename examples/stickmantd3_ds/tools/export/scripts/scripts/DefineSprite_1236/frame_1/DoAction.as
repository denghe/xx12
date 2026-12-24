tnum = 0;
twait = 0;
firenum = 0;
firewait = _global.laserfirewaitORIG;
fadenum = 0;
fadespeed = 0.8;
Target = 0;
Targeti = 0;
Targettype = 0;
dmg = _global.laserdmgORIG;
twrnum = _global.twrlasernum;
_global.twrlasernum++;
_root.createEmptyMovieClip("draw" + this._parent._name,89448 + twrnum);
this.drawlaser = function(bright)
{
   _root["draw" + this._parent._name].clear();
   _root["draw" + this._parent._name].lineStyle(1,16711680,bright);
   _root["draw" + this._parent._name].moveTo(this._parent._x + this._x,this._parent._y + this._y);
   _root["draw" + this._parent._name].lineTo(_root[this.Target]._x,_root[this.Target]._y);
};
this.drawlaserboom = function()
{
   _root["draw" + this._parent._name].clear();
   _root["draw" + this._parent._name].lineStyle(7,16711680,fadenum);
   _root["draw" + this._parent._name].moveTo(this._parent._x + this._x,this._parent._y + this._y);
   _root["draw" + this._parent._name].lineTo(_root[this.Target]._x,_root[this.Target]._y);
   _root["draw" + this._parent._name].lineStyle(2,16777215,fadenum);
   _root["draw" + this._parent._name].moveTo(this._parent._x + this._x,this._parent._y + this._y);
   _root["draw" + this._parent._name].lineTo(_root[this.Target]._x,_root[this.Target]._y);
};
this.sync = function()
{
   firenum = (200 - firewait) / _global.twrlasernum * twrnum;
   trace(firenum);
};
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      _root["draw" + this._parent._name].clear();
      firenum++;
      if(firenum == 200 - firewait)
      {
      }
      if(firenum > 200 - firewait)
      {
         tnum++;
         if(tnum > twait)
         {
            _global.laserfindtarget(this._parent._name);
            tnum = 0;
            firenum = 0;
            if(gotTarget == true)
            {
               fadenum = 100;
               _root["draw" + this._parent._name].clear();
               _global.laserfire(Targeti,dmg,Targettype);
            }
         }
      }
      if(fadenum > fadespeed)
      {
         fadenum *= fadespeed;
         this.drawlaserboom();
      }
   }
};
