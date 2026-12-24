this._alpha = 100;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this._alpha -= 5;
   }
   if(this._alpha < 5 or _global.daygo == false)
   {
      unloadMovie(this);
   }
};
