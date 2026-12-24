num = 0;
wait = 15;
amt = _global.fanamtORIG;
rad = _global.fanradORIG;
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      this.fan.play();
      num++;
      if(num > wait)
      {
         _global.fanhittest(this._parent._x,this._parent._y,amt,rad);
         num = 0;
      }
   }
   else
   {
      this.fan.stop();
   }
};
