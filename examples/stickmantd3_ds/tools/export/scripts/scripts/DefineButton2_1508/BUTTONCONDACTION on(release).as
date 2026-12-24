on(release){
   this._parent.easy.gotoAndStop(1);
   this._parent.normal.gotoAndStop(1);
   this._parent.hard.gotoAndStop(1);
   this._parent.whygod.gotoAndStop(2);
   _root.select.start();
   _global.diff = "whygod";
   _global.diffdmg = 0.75;
   _global.diffmoney = 1;
}
