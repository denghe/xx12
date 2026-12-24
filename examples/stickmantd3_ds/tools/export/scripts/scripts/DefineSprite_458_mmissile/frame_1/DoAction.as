speed = 6;
angle = 0.3;
this._rotation = 20;
rotspeed = 0.035;
Tx = _root.house._x - 20 + random(60) - 30;
Ty = _root.house._y + random(60) - 30;
sinnum = Math.random() * 3.141592653589793 * 2;
sinspeed = Math.random() * 0.1 + 0.01;
sinmod = Math.random() * 0.35 + 0.05;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      x = Tx - this._x;
      y = Ty - this._y;
      if(y < 0)
      {
         arcSide = 0;
      }
      else
      {
         arcSide = 180;
      }
      Tangle = Math.atan(x / y) * -1 * 180 / 3.141592653589793 + arcSide;
      rotangle = Tangle;
      Tangle = Tangle / 180 * 3.141592653589793;
      if(Tangle < 0)
      {
         Tangle += 6.283185307179586;
      }
      angle += (Tangle - angle) * rotspeed;
      sinnum += sinspeed;
      angle2 = angle + Math.sin(sinnum) * sinmod;
      this._x += Math.sin(angle2) * speed;
      this._y -= Math.cos(angle2) * speed;
      x = this._x - lastx;
      y = this._y - lasty;
      if(y < 0)
      {
         arcSide = 0;
      }
      else
      {
         arcSide = 180;
      }
      this._rotation = Math.atan(x / y) * -1 * 180 / 3.141592653589793 + arcSide;
      lastx = this._x;
      lasty = this._y;
      if(this._y > Ty)
      {
         if(this._rotation > 30 or this._rotation < -10)
         {
            _global.mmissileboom(this._x,this._y);
            this.removeMovieClip();
         }
      }
   }
   else if(_global.pausing == 0)
   {
      this.removeMovieClip();
   }
};
