onClipEvent(enterFrame){
   if(_global.daygo == true)
   {
      if(this._parent._parent._x > 150 and _global.gametype != 2)
      {
         num++;
         if(num > numto)
         {
            this.gotoAndPlay(2);
            _global.dmghouse(_global.termgundmg);
            num = 0;
         }
      }
   }
}
