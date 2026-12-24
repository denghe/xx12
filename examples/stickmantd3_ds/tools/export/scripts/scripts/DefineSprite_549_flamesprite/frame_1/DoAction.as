scale = 100;
speed = 12;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._x += xspeed * speed;
      this._y += yspeed * speed;
      scale += 35;
      this._xscale = scale;
      this._yscale = scale;
      this._alpha -= 5;
      if(this._alpha < 5)
      {
         this.removeMovieClip();
      }
   }
   else if(_root._currentframe != 5)
   {
      this.removeMovieClip(this);
   }
};
