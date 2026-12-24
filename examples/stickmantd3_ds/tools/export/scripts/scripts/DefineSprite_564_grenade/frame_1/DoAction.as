this._x = 680;
this._y = 230;
xspeed = (680 - _root._xmouse) / 28;
yspeed = (230 - _root._ymouse) / 40 + 12;
ground = _root._ymouse;
if(ground < 230)
{
   ground = 230;
}
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      if(this._y > ground)
      {
         _global.missileboom(this._x,this._y,_global.grendmg,_global.grenrad);
         _root.grenboom.start();
         removeMovieClip(this);
      }
      else
      {
         this._x -= xspeed;
         this._y -= yspeed;
         yspeed -= 1;
      }
      x = lastx - this._x;
      y = lasty - this._y;
      if(y < 0)
      {
         arcSide = 0;
      }
      else
      {
         arcSide = 180;
      }
      this._rotation = Math.atan(x / y) * -1 * 180 / 3.141592653589793 + arcSide + 180;
      lastx = this._x;
      lasty = this._y;
   }
   if(_root._currentframe == 4)
   {
      removeMovieClip(this);
   }
};
