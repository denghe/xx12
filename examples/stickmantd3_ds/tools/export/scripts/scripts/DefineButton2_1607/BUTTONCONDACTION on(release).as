on(release){
   if(_global.gunset == true)
   {
      if(_global.money >= _global[_global.selectedgun + "cost"])
      {
         _global["have" + _global.selectedgun] = true;
         _global.givemoney(- _global[_global.selectedgun + "cost"]);
         _root.buyscreen.infobox.cost = "";
         _root.buyscreen.infobox.info.gotoAndStop("blank");
         _root.buyscreen.infobox.upgrades.gotoAndStop(1);
         _root.buyscreen.infobox.buybutton.gotoAndStop(2);
         _global.buttoncheck();
         _root.gunbuy.start();
         if(_global.gunnoob == true)
         {
            _global.givehelp("gunnoob");
            _global.gunnoob = false;
         }
         _global.gun2 = _global.gun1;
         _global.ammo2 = _global[_global.gun2 + "maxammo"];
         _root.buyscreen.button14.gunicon.gotoAndStop(_root.buyscreen.button13.weapon);
         _root.buyscreen.button14.weapon = _root.buyscreen.button13.weapon;
         _root.buyscreen.button13.gunicon.gotoAndStop(_global.selectedgun);
         _root.buyscreen.button13.weapon = _global.selectedgun;
         _global.gun1 = _global.selectedgun;
         _global.gun = _global.gun1;
         _global.giveammo(_global[_global.gun + "maxammo"]);
         _global.upgradecheck(_global.gun,"gun");
      }
   }
   else if(_root.gunicon.follow == false and _global.money >= _global["twr" + this["tower" + i] + "cost"])
   {
      _root.gunicon.follow = true;
      _root.gunicon.hasgun = false;
      _root.gunicon._alpha = 0;
      _root.gunicon.origX = _root._xmouse;
      _root.gunicon.origY = _root._ymouse;
      _root.gunicon.gotoAndStop(_global.selectedgun);
      _root.gunicon.weapon = _global.selectedgun;
      _root.select.start();
      if(_global.towernoob == true)
      {
         _global.givehelp("towernoob");
         _global.towernoob = false;
      }
   }
}
