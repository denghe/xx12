onClipEvent(enterFrame){
   this.gotoAndStop(_global.walllvl + 1);
   if(this._currentframe == _root.wall._currentframe)
   {
      this._parent.plus.gotoAndStop(2);
   }
}
