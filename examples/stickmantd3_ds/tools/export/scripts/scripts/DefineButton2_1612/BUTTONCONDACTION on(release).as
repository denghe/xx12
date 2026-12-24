on(release){
   if(_root.gunicon.follow == false)
   {
      trace(_global.selectedgun);
      _root.buyshit.start();
      _global.givemoney(Math.round(_root["twrslot" + _global.selectedtwr + "costs"] * 0.9));
      _root["twrslot" + _global.selectedtwr + "costs"] = 0;
      _root["twrslot" + _global.selectedtwr].gotoAndStop("blank");
      _global["twrslot" + _global.selectedtwr + "weapon"] = "blank";
      _global.clearinfo();
   }
}
