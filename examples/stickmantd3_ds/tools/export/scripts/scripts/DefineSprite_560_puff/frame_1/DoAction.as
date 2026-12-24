xspeed = Math.random() - 0.5;
yspeed = Math.random() - 0.5;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._x += xspeed;
      this._y += yspeed;
      this._alpha -= 3;
   }
   if(this._alpha < 5 or _root._currentframe != 5)
   {
      removeMovieClip(this);
   }
};
