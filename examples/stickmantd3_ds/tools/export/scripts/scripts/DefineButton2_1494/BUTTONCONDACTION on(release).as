on(release){
   this._parent.easy.gotoAndStop(1);
   this._parent.normal.gotoAndStop(2);
   this._parent.hard.gotoAndStop(1);
   this._parent.whygod.gotoAndStop(1);
   _root.select.start();
   _global.diff = "normal";
   _global.diffdmg = 1.5;
   _global.diffmoney = 1;
}
