stop();
this.onEnterFrame = function()
{
   if(this._parent.onfire == false)
   {
      this._alpha -= 10;
      if(this._alpha < 10)
      {
         gotoAndStop(1);
      }
   }
};
