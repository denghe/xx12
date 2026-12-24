onClipEvent(enterFrame){
   if(_global.gunout == 1)
   {
      T = 40;
   }
   else
   {
      T = 63;
   }
   this._y += (T - this._y) * 0.6;
}
