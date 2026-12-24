scaleORIG = this._xscale;
this.onEnterFrame = function()
{
   if(this.blink == true)
   {
      if(this._alpha > 90)
      {
         this._alpha = 50;
      }
      else
      {
         this._alpha = 100;
      }
   }
   else
   {
      this._alpha = 100;
   }
};
this.onMouseUp = function()
{
   blink = false;
};
stop();
