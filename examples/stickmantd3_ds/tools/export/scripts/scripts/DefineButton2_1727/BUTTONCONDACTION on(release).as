on(release){
   if(_global.money >= _global.gunmancost)
   {
      _global.givemoney(- _global.gunmancost);
      _global.addgunman();
      _root.buyshit.start();
      _root.buyscreen.gunmancost = "$" + _global.gunmancost;
      _global.buttoncheck();
   }
   else
   {
      _root.beep.start();
   }
}
