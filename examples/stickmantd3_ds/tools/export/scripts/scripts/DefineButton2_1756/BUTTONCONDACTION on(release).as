on(release){
   if(_global.money >= _global.repairmancost)
   {
      _global.givemoney(- _global.repairmancost);
      _global.addrepairman();
      _global.buttoncheck();
      _root.buyshit.start();
      _root.buyscreen.repairmancost = "$" + _global.repairmancost;
   }
   else
   {
      _root.beep.start();
   }
}
