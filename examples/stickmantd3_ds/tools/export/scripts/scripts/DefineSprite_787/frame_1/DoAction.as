this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._y += (-100 - this._y) * 0.1;
      this._alpha -= 2;
      if(this._alpha < 2)
      {
         removeMovieClip(this._parent);
      }
   }
   if(_root._currentframe != 9)
   {
      removeMovieClip(this._parent);
   }
};
