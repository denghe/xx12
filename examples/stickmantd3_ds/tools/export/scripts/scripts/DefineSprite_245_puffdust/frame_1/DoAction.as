scale = 10;
this._xscale = scale;
this._yscale = scale;
this.onEnterFrame = function()
{
   scale += 5;
   this._xscale = scale;
   this._yscale = scale;
   this._y -= 1;
   this._alpha -= 8;
   if(this._alpha < 1)
   {
      removeMovieClip(this);
   }
};
