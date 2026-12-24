yspeed = Math.random() * 3 - 5;
xspeed += Math.random() * 2 - 1;
rot = Math.random() * 20 - 10;
die = 0;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._y += yspeed;
      this._x += xspeed;
      this._rotation += rot;
      xspeed *= 0.95;
      yspeed += _global.bitgrav;
      if(this._y > ground)
      {
         this._y = ground;
         yspeed = (- yspeed) * 0.3;
         rot *= 0.5;
         die++;
         if(die > 3)
         {
            fade = 1;
         }
      }
   }
   if(fade == 1)
   {
      this._alpha -= 6;
      if(this._alpha < 5)
      {
         unloadMovie(this);
      }
   }
   if(_root._currentframe != 5)
   {
      unloadMovie(this);
   }
};
