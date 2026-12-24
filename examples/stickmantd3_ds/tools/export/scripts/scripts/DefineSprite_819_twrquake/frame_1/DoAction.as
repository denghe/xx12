num = 0;
wait = _global.quakewaitORIG;
this.box.stop();
loadin = 1;
twrnum = _global.twrquakenum;
_global.twrquakenum++;
this.sync = function()
{
   startnum = (wait - 240) / _global.twrquakenum * twrnum;
   num = startnum;
   trace(num);
};
this.onEnterFrame = function()
{
   if(_global.daygo == true)
   {
      num++;
      if(num > 140 - wait or this.box._currentframe > 1)
      {
         this.box.play();
         num = 0;
      }
   }
   else
   {
      this.box.stop();
      num = startnum;
   }
   if(_root._currentframe == 4)
   {
      this.box.gotoAndStop(1);
   }
};
