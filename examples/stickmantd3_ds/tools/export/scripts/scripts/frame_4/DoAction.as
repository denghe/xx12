this.fade.daytext = "DAY " + _global.day;
counta = 0;
wait = 70;
_global.ammo = _global[_global.gun + "maxammo"];
_global.giveammo(_global[_global.gun + "maxammo"]);
_root.birds.stop();
if(_global.godwall == true)
{
   _global.walllvl = 6;
}
_root.infobox.daynum = "Day " + _global.day;
_root.infobox.gunmen = _global.gunmen;
_root.infobox.repairmen = _global.repairmen;
_root.healthbar.bar._xscale = _global.health / _global.maxhealth * 100;
_root.healthbar.numbers.numbers = Math.round(_global.health) + "/" + _global.maxhealth;
_global.sunpos = _global.sunstart;
_root.bkg.sun._x = Math.sin(sunpos) * 300;
_root.bkg.sun._y = 100 + Math.cos(sunpos) * 300;
_root.bkg.sun._alpha = 100;
_root.wall.gotoAndStop(_global.walllvl);
_global.skypos();
_global.findshield();
_root.Mtimer = 0;
var snare = new Sound();
snare.attachSound("snare");
snare.start();
_global.givemoney(0);
_global.dmgtaken = 0;
_global.totalmoney = 0;
_global.repairamt = 0;
_global.gunmendmgamt = 0;
if(_global.gametype == 2)
{
   _root.infobox.daynum = "Flag";
   this.fade.daytext = "DEFEND!";
   _root.ground.gotoAndStop(2);
}
if(_global.gametype == 3)
{
   _root.infobox.daynum = "Sparta";
   this.fade.daytext = "KILL 300";
}
if(_global.gametype == 4)
{
   _root.infobox.daynum = "Zombies";
   this.fade.daytext = "LAST FOR 3:00";
   _root.zombiescene.gotoAndStop(2);
   i = 0;
   while(i < _global.twrslots)
   {
      _root["twrslot" + i].gotoAndStop("zombie");
      i++;
   }
   _root.money._alpha = 0;
}
if(_global.gametype == 5)
{
   _root.infobox.daynum = "Music";
   this.fade.daytext = "ENTERTAIN!";
   _root.ground.gotoAndStop("music");
   _root.ammobar._alpha = 0;
   _root.money._alpha = 0;
   _global.musicshots = 0;
   _global.musichits = 0;
}
if(_global.gametype == 6 and _global.startat == false)
{
   _root.infobox.daynum = "Sandbox";
   this.fade.daytext = "SANDBOX";
}
if(_global.gametype == 7)
{
   _root.infobox.daynum = "JeepPunch";
   this.fade.daytext = "GET \'EM FISTY";
   _root.ammobar._alpha = 0;
   _root.money._x = 9999;
   _root.infobox._x = 9999;
   _root.healthbar._alpha = 0;
   _root.house._alpha = 0;
   i = 0;
   while(i < _global.twrslots + 1)
   {
      _root["twrslot" + i]._x = 9999;
      i++;
   }
   _root.wall._x = 9999;
}
_root.ammobar.bar._xscale = _global.ammo / _global[_global.gun + "maxammo"] * 100;
_root.ammobar.numbers.numbers = _global.ammo + "/" + _global[_global.gun + "maxammo"];
_root.money.numbers = "$" + _global.money;
_global.gunmanint = _global.gunmanbaseint;
i = 1;
while(i < _global.gunmen)
{
   _global.gunmanint *= _global.gunmaninc;
   i++;
}
_global.repairmanint = _global.repairmanbaseint;
i = 1;
while(i < _global.repairmen)
{
   _global.repairmanint = _global.repairmanint * _global.repairmaninc + _global.repairmanbuff;
   i++;
}
this.onEnterFrame = function()
{
   counta++;
   if(counta > wait)
   {
      _root.gotoAndStop("fight");
   }
};
_root.attachMovie("redicle","redicle",98997654);
if(_global.gun == "chainsaw")
{
   _root.redicle.gotoAndStop(2);
}
stop();
