xspeed = 13;
yspeed = 0;
grav = 0.3;
this._rotation = -90;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._x += xspeed;
      this._y += yspeed;
      yspeed += grav;
      this._rotation += 1;
      if(this._y > 260)
      {
         _global.fatassmissileboom(this._x,this._y);
         this.removeMovieClip();
      }
   }
};
