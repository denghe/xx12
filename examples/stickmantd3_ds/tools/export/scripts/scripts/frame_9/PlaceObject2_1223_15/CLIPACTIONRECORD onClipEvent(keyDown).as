onClipEvent(keyDown){
   trace(Key.getCode());
   if(_global.dead == false)
   {
      if(Key.getCode() == 80 and _root._currentframe == 9)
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
      if(Key.getCode() == 88 and _global.fisty == true)
      {
         if(_global.daygo == true and _global.fisting == false)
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
      if(Key.getCode() == 68)
      {
         _global.day++;
         _root.infobox.daynum = "Day " + _global.day;
      }
      if(Key.getCode() == 71)
      {
         _root.gotoAndStop("graph");
      }
   }
}
