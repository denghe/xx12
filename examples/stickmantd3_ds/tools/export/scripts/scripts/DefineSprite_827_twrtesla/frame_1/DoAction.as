zapnum = 0;
zapto = 4;
inc = 20;
ran = 10;
yoff = -40;
tx1 = this._parent._x;
ty1 = this._parent._y + yoff;
twrnum = _global.twrteslanum;
_global.twrteslanum++;
rad = _global.teslaradORIG;
dmg = _global.tesladmgORIG;
Target = "blank";
_root.createEmptyMovieClip("draw" + this._parent._name,89478 + twrnum);
_root["draw" + this._parent._name]._x = this._parent._x;
_root["draw" + this._parent._name]._y = this._parent._y;
num = 100;
wait = _global.teslawaitORIG;
loadin = 1;
this.sync = function()
{
   num = 100 - Math.abs(wait - 100) / _global.twrteslanum * twrnum;
};
this.onEnterFrame = function()
{
   if(daygo == true)
   {
      num--;
      if(num < wait)
      {
         _global.teslahittest(this._parent._x,this._parent._y,this._parent._name);
         num = 100;
      }
      if(Target != "blank")
      {
         _root["draw" + this._parent._name].clear();
         _root["draw" + this._parent._name].lineStyle(1,16777215,random(100));
         tx2 = _root[Target]._x;
         ty2 = _root[Target]._y;
         i = 0;
         while(i < inc + 1)
         {
            this["p" + i + "x"] = (tx2 - tx1) * (i / inc) + (random(ran) - ran / 2);
            this["p" + i + "y"] = (ty2 - ty1) * (i / inc) + (random(ran) - ran / 2);
            i++;
         }
         i = 1;
         while(i < inc)
         {
            _root["draw" + this._parent._name].moveTo(this["p" + i + "x"],this["p" + i + "y"] + yoff);
            _root["draw" + this._parent._name].lineTo(this["p" + (i + 1) + "x"],this["p" + (i + 1) + "y"] + yoff);
            i++;
         }
         zapnum++;
         if(zapnum > zapto)
         {
            _root["draw" + this._parent._name].clear();
            Target = "blank";
            zapnum = 0;
         }
      }
   }
};
