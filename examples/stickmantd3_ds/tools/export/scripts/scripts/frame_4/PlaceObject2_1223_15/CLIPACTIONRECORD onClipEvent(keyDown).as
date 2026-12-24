onClipEvent(keyDown){
   trace(Key.getCode());
   if(_global.daygo == true)
   {
      if(_global.reloading == false and _global["ammo" + _global.gunout] < _global[_global.gun + "maxammo"])
      {
         if(Key.isDown(32))
         {
            _global.reload();
         }
      }
      if(Key.getCode() == 90 and _global.gun2 != "blank")
      {
         _global.gunswitch();
      }
   }
   if(_global.dead == false)
   {
      if(Key.getCode() == 80 and _root._currentframe == 5)
      {
         if(_global.daygo == true)
         {
            _global.pausegame();
         }
         else
         {
            _global.unpausegame();
         }
      }
      if(Key.getCode() == 77)
      {
         if(global_sound.getVolume() < 50)
         {
            global_sound.setVolume(100);
            _root.volumebtn.gotoAndStop(1);
         }
         else
         {
            global_sound.setVolume(0);
            _root.volumebtn.gotoAndStop(2);
         }
      }
   }
   if(Key.getCode() == 88 and _global.fisting == false and _global.daygo == true)
   {
      if(_global.godfisty == true or _global.fisty == true)
      {
         if(_root._ymouse > 250)
         {
            Y = _root._ymouse;
         }
         else
         {
            Y = 250;
         }
         _root.attachMovie("fisty","fisty",_global.pnum + 10000);
         _root.fisty._x = _root._xmouse;
         _root.fisty._y = Y;
         _global.pnum++;
         _global.fisting = true;
      }
   }
}
