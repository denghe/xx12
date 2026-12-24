wait = 20;
num = 0;
this._alpha = 0;
this.onEnterFrame = function()
{
   num++;
   if(num > wait)
   {
      this.unloadMovie();
      _global.covered = false;
   }
};
