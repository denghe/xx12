dropped = false;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._x += Math.cos(this._rotation * 0.01745) * _global.bomberspeed;
      this._y += Math.sin(this._rotation * 0.01745) * _global.bomberspeed;
      this._rotation -= this.rot;
      if(this._rotation < -3 and dropped == false)
      {
         _root.attachMovie("bomb","bomb",_global.pnum);
         _root.bomb._x = this._x;
         _root.bomb._y = this._y;
         _global.pnum = _global.pnum + 1;
         dropped = true;
      }
      if(this._x > 900)
      {
         this.removeMovieClip();
      }
   }
};
