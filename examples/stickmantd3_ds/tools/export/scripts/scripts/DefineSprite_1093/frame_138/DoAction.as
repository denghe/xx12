this.onEnterFrame = function()
{
   this._alpha -= 3;
   if(this._alpha < 3)
   {
      this._parent.play();
   }
};
stop();
