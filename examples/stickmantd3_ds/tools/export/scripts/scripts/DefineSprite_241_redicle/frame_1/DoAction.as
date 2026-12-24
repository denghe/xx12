Mouse.hide();
this.sized = 0;
stop();
this.onEnterFrame = function()
{
   if(this.sized > 0)
   {
      this.sized *= 0.92;
      this.sized -= 3;
      if(sized < 0)
      {
         sized = 0;
      }
   }
   this.crosshair._xscale = this.sized + 100;
   this.crosshair._yscale = this.sized + 100;
   if(_root._currentframe == 3)
   {
      if(_root._xmouse > 160 and _root._xmouse < 485 and _root._ymouse > 25 and _root._ymouse < 370)
      {
         this._alpha = 0;
         _root.Mouse.show();
      }
      else
      {
         this._alpha = 100;
         this._x = _root._xmouse;
         this._y = _root._ymouse;
      }
   }
   else if(_global.pausing == 0)
   {
      this._alpha = 100;
      this._x = _root._xmouse;
      this._y = _root._ymouse;
   }
   if(_root._currentframe == 6)
   {
      removeMovieClip(this);
      unloadMovie(this);
   }
};
