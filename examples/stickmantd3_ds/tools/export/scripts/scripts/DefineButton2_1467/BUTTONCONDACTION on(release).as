on(release){
   _global.octopussy = false;
   _global.makeoctopussy();
   _global.sandboxgodmode = false;
   _global.fisty = false;
   _global.godmoney = false;
   _global.sandboxmoney = false;
   gotoAndStop(1);
   _root.select.start();
   if(_global.godwall == true)
   {
      _global.walllvl = 6;
   }
   else
   {
      _global.walllvl = 1;
   }
   _root.wall2.gotoAndStop(_global.walllvl);
}
