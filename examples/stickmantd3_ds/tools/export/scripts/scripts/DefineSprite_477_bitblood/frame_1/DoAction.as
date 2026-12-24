f = 0;
this._alpha = random(50) + 50;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      f++;
      if(f > _global.bloodfade)
      {
         this._alpha -= 6;
         if(this._alpha < 7)
         {
            unloadMovie(this);
         }
      }
   }
   if(_root._currentframe == 6)
   {
      unloadMovie(this);
   }
};
