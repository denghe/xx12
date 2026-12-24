this.onEnterFrame = function()
{
   if(_global.daygo == false)
   {
      stop();
   }
   else
   {
      play();
   }
   if(_root._currentframe != 5)
   {
      unloadMovie(this);
   }
};
