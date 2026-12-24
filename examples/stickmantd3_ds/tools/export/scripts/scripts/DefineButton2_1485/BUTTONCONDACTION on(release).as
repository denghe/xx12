on(release){
   this._parent.easy.gotoAndStop(2);
   this._parent.normal.gotoAndStop(1);
   this._parent.hard.gotoAndStop(1);
   this._parent.whygod.gotoAndStop(1);
   _root.select.start();
   _global.diff = "easy";
   _global.diffdmg = 2;
   _global.diffmoney = 1.5;
}
