this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this.laser.play();
   }
   else
   {
      this.laser.stop();
   }
   if(_root._currentframe != 5)
   {
      removeMovieClip(this);
   }
};
