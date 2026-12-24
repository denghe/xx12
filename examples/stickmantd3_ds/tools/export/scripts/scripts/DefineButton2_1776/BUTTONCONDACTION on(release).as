on(release){
   if(_global.money >= _global.houserepaircost and _global.health < _global.maxhealth)
   {
      _global.rephouse(- _global.houserepairamt);
      _global.givemoney(- _global.houserepaircost);
      _global.buttoncheck();
      _root.buyshit.start();
   }
   else
   {
      _root.beep.start();
   }
}
