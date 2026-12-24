onClipEvent(enterFrame){
   if(blink == true)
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
   if(follow == true)
   {
      this._x = _root._xmouse;
      this._y = _root._ymouse;
      if(Math.abs(_root._xmouse - origX) > 10 or Math.abs(_root._ymouse - origY) > 10)
      {
         if(blink == false)
         {
            this._alpha = 100;
         }
      }
   }
   else
   {
      this._x = -10000;
      this._y = 10000;
   }
}
