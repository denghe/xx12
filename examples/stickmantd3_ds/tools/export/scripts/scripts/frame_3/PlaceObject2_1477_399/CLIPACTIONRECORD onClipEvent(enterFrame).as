onClipEvent(enterFrame){
   if(this._alpha < 100)
   {
      this._alpha += (100 - this._alpha) * 0.1;
   }
}
